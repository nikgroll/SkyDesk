#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "flight_core.h"
#include "trust.h"
namespace sky {
inline double number(JsonVariantConst v){return v.is<double>()?v.as<double>():NAN;}
inline std::string str(JsonVariantConst v){return v.is<const char*>()?v.as<const char*>():"";}
inline int jsonGet(const String& url,JsonDocument &out, const JsonDocument* filter=nullptr){
  if(time(nullptr)<1700000000) return -10;
  WiFiClientSecure client; client.setCACert(ROOTS); HTTPClient http;
  http.setConnectTimeout(8000);http.setTimeout(8000);http.useHTTP10(true);
  if(!http.begin(client,url))return -11;
  int status=http.GET();
  if(status==200){DeserializationError err=filter?deserializeJson(out,http.getStream(),DeserializationOption::Filter(*filter)):deserializeJson(out,http.getStream());if(err)status=-12;}
  http.end();return status;
}
inline Airport airport(JsonVariantConst a){Airport p; p.code=str(a["iata_code"]);if(p.code.empty())p.code=str(a["icao_code"]);p.city=str(a["municipality"]);p.name=str(a["name"]);return p;}
inline Location airportPosition(JsonVariantConst a){Location p;p.lat=number(a["latitude"]);p.lon=number(a["longitude"]);return p;}
inline bool routePlausible(Location pos,Location o,Location d){double leg=distanceKm(o,d),left=distanceKm(pos,o),right=distanceKm(pos,d);return std::isfinite(leg)&&leg>0&&std::isfinite(left)&&std::isfinite(right)&&left+right<=std::max(leg*1.35,leg+150.0);}
class FlightApi {
  std::string cachedCall; Airport origin,destination;Location originPos,destinationPos;std::string airline,numberCode,airlineIcao,airlineIata;bool found=false;unsigned long cacheAt=0,lastBackup=0;bool backupTried=false;
public:
  // 1 = flight; 0 = no eligible flight; negative = fetch/parse error.
  int fetch(Location center,double radiusKm,Flight& flight){
    flight=Flight{};JsonDocument doc,filter;
    for(auto k:{"hex","flight","lat","lon","alt_baro","gs","track","seen_pos","seen","t","r"})filter["ac"][0][k]=true;
    String suffix="/lat/"+String(center.lat,5)+"/lon/"+String(center.lon,5)+"/dist/"+String((int)ceil(radiusKm/1.852));
    auto lookup=[&](const char *base,const char *source)->int {
      doc.clear();flight=Flight{};flight.source=source;
      int code=jsonGet(String(base)+suffix,doc,&filter);if(code!=200)return code>0?-code:code;
      if(!doc["ac"].is<JsonArray>())return -13;
    double best=1e9;
    for(JsonObjectConst row:doc["ac"].as<JsonArrayConst>()){
      Aircraft a;a.pos.lat=number(row["lat"]);a.pos.lon=number(row["lon"]);a.hex=str(row["hex"]);a.callsign=cleanCallsign(str(row["flight"]));a.type=str(row["t"]);a.registration=str(row["r"]);a.altitude=number(row["alt_baro"]);a.ground=str(row["alt_baro"])=="ground";a.speed=number(row["gs"]);a.track=number(row["track"]);a.seenPos=number(row["seen_pos"]);a.seen=number(row["seen"]);
      if(!eligible(a,center,radiusKm))continue;double d=distanceKm(center,a.pos);if(d<best){best=d;flight.aircraft=a;flight.distance=d;}
    }

      return best==1e9?0:1;
    };
    int result=lookup("https://opendata.adsb.fi/api/v3","adsb.fi");
    if(result<=0&&(!backupTried||millis()-lastBackup>=180000UL)){
      Flight primary=flight;int primaryResult=result;
      backupTried=true;lastBackup=millis();
      int backup=lookup("https://api.adsb.lol/v2","ADSB.lol");
      if(backup>0||(primaryResult<0&&backup==0))result=backup;
      else{flight=primary;result=primaryResult;}
    }
    if(result<=0)return result;
    auto cs=flight.aircraft.callsign;if(cs.empty())return 1;
    if(cs!=cachedCall||millis()-cacheAt>(found?900000UL:300000UL)){
      cachedCall=cs;cacheAt=millis();found=false;origin=Airport{};destination=Airport{};originPos=Location{};destinationPos=Location{};airline.clear();numberCode.clear();airlineIcao.clear();airlineIata.clear();
      JsonDocument route;int rc=jsonGet(String("https://api.adsbdb.com/v0/callsign/")+cs.c_str(),route);
      if(rc==200){JsonVariantConst r=route["response"]["flightroute"];if(!r.isNull()){origin=airport(r["origin"]);destination=airport(r["destination"]);originPos=airportPosition(r["origin"]);destinationPos=airportPosition(r["destination"]);airline=str(r["airline"]["name"]);airlineIcao=str(r["airline"]["icao"]);airlineIata=str(r["airline"]["iata"]);numberCode=cleanCallsign(str(r["callsign_iata"]));found=!origin.code.empty()&&!destination.code.empty();}}
    }
    flight.routeFound=found&&routePlausible(flight.aircraft.pos,originPos,destinationPos);if(flight.routeFound){flight.origin=origin;flight.destination=destination;}std::string prefix=cs.size()>=3?cs.substr(0,3):"";bool match=!prefix.empty()&&prefix==airlineIcao;
    if(prefix=="CSW"){flight.airline="Chair Airlines";flight.operatorName="Chair Airlines AG";if(match&&numberCode.size()>2&&numberCode.compare(0,2,"CS")==0)flight.flightNumber=numberCode;}
    else if(match){flight.airline=airline;if(airlineIata.size()==2&&numberCode.size()>2&&numberCode.compare(0,2,airlineIata)==0)flight.flightNumber=numberCode;}
    return 1;
  }
};
}
