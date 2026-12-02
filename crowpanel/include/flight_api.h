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
inline double bearingTo(Location a,Location b){const double r=3.141592653589793/180.0,dl=(b.lon-a.lon)*r;return std::fmod(std::atan2(std::sin(dl)*std::cos(b.lat*r),std::cos(a.lat*r)*std::sin(b.lat*r)-std::sin(a.lat*r)*std::cos(b.lat*r)*std::cos(dl))/r+360.0,360.0);}
inline bool routePlausible(const Aircraft& a,Location o,Location d){Location pos=a.pos;double leg=distanceKm(o,d),left=distanceKm(pos,o),right=distanceKm(pos,d);if(!(std::isfinite(leg)&&leg>0&&std::isfinite(left)&&std::isfinite(right)&&left+right<=std::max(leg*1.35,leg+150.0)&&std::isfinite(a.track)&&a.track>=0&&a.track<360))return false;return right<=80||std::abs(std::fmod(a.track-bearingTo(pos,d)+540.0,360.0)-180.0)<=65;}
inline int postRouteSet(const Aircraft& a,JsonDocument& out){
 if(time(nullptr)<1700000000)return -10;
 WiFiClientSecure client;client.setCACert(ROOTS);HTTPClient http;http.setConnectTimeout(4000);http.setTimeout(4000);http.useHTTP10(true);
 if(!http.begin(client,"https://adsb.im/api/0/routeset"))return -11;
 http.addHeader("Content-Type","application/json");JsonDocument req;req["planes"][0]["callsign"]=a.callsign.c_str();req["planes"][0]["lat"]=a.pos.lat;req["planes"][0]["lng"]=a.pos.lon;
 String payload;serializeJson(req,payload);int status=http.POST(payload);if(status==200&&deserializeJson(out,http.getStream()))status=-12;http.end();return status;
}
inline Airport routeSetAirport(JsonVariantConst a){Airport p;p.code=str(a["iata"]);if(p.code.empty())p.code=str(a["icao"]);p.city=str(a["location"]);p.name=str(a["name"]);return p;}
inline Location routeSetPosition(JsonVariantConst a){Location p;p.lat=number(a["lat"]);p.lon=number(a["lon"]);return p;}
class FlightApi {
  std::string cachedCall; Airport origin,destination;Location originPos,destinationPos;std::string airline,numberCode,airlineIcao,airlineIata;bool found=false;unsigned long cacheAt=0,lastBackup=0;bool backupTried=false;unsigned long routeSetAt=0;bool routeSetTried=false,routeSetFound=false;std::string routeSetKey;Airport rsOrigin,rsDestination;Location rsO,rsD;
public:
  // 1 = flight; 0 = no eligible flight; negative = fetch/parse error.
  int fetch(Location center,double radiusKm,Flight& flight,const std::string& targetType="",const std::string& targetValue="",const std::string& lockedHex=""){
    const bool tracking=!targetType.empty();
    flight=Flight{};JsonDocument doc,filter;
    for(auto k:{"hex","flight","lat","lon","alt_baro","gs","track","true_heading","mag_heading","seen_pos","seen","t","r"})filter["ac"][0][k]=true;
    String suffix=tracking?String("/")+targetType.c_str()+"/"+targetValue.c_str():"/lat/"+String(center.lat,5)+"/lon/"+String(center.lon,5)+"/dist/"+String((int)ceil(radiusKm/1.852));
    if(tracking){if(targetType!="hex"&&targetType!="registration"&&targetType!="callsign")return -14;for(unsigned char c:targetValue)if(!std::isalnum(c)&&c!='-')return -14;if(targetValue.empty()||targetValue.size()>15)return -14;}
    auto lookup=[&](const char *base,const char *source)->int {
      doc.clear();flight=Flight{};flight.source=source;
      String request=String(base)+suffix;if(tracking&&String(source)=="adsb.fi")request=String("https://opendata.adsb.fi/api/v2")+suffix;if(tracking&&targetType=="registration"&&String(source)=="ADSB.lol")request=String(base)+"/reg/"+targetValue.c_str();int code=jsonGet(request,doc,&filter);if(code!=200)return code>0?-code:code;
      if(!doc["ac"].is<JsonArray>())return -13;
    double best=1e9;std::string matchedHex;
    for(JsonObjectConst row:doc["ac"].as<JsonArrayConst>()){
      Aircraft a;a.pos.lat=number(row["lat"]);a.pos.lon=number(row["lon"]);a.hex=str(row["hex"]);a.callsign=cleanCallsign(str(row["flight"]));a.type=str(row["t"]);a.registration=str(row["r"]);a.altitude=number(row["alt_baro"]);a.ground=str(row["alt_baro"])=="ground";a.speed=number(row["gs"]);a.track=number(row["track"]);a.trueHeading=number(row["true_heading"]);a.magHeading=number(row["mag_heading"]);a.seenPos=number(row["seen_pos"]);a.seen=number(row["seen"]);
      if(tracking){auto upper=[](std::string v){for(char &c:v)c=static_cast<char>(std::toupper((unsigned char)c));return v;};std::string key=targetType=="hex"?upper(a.hex):targetType=="registration"?upper(a.registration):a.callsign;
        if(key!=targetValue||(!lockedHex.empty()&&upper(a.hex)!=lockedHex)||!a.pos.valid()||!std::isfinite(a.seenPos)||a.seenPos<0||a.seenPos>60||(std::isfinite(a.seen)&&(a.seen<0||a.seen>60)))continue;
        if(!matchedHex.empty()&&matchedHex!=upper(a.hex))return -15;matchedHex=upper(a.hex);if(a.seenPos<best){best=a.seenPos;flight.aircraft=a;flight.distance=distanceKm(center,a.pos);}
      }else{if(!eligible(a,center,radiusKm))continue;double d=distanceKm(center,a.pos);if(d<best){best=d;flight.aircraft=a;flight.distance=d;}}
    }

      return best==1e9?0:1;
    };
    int result=lookup("https://opendata.adsb.fi/api/v3","adsb.fi");
    if(result<=0&&result!=-15&&(!backupTried||millis()-lastBackup>=180000UL)){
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
    flight.routeFound=found&&routePlausible(flight.aircraft,originPos,destinationPos);if(flight.routeFound){flight.origin=origin;flight.destination=destination;flight.routeSource="ADSBDB";flight.routeOrigin=originPos;flight.routeDestination=destinationPos;}
    std::string key=flight.aircraft.hex+"|"+cs;unsigned long n=millis();bool goodCache=routeSetFound&&key==routeSetKey&&n-routeSetAt<180000UL&&routePlausible(flight.aircraft,rsO,rsD);
    if(!goodCache&&(!routeSetTried||n-routeSetAt>=30000UL)&&(key!=routeSetKey||n-routeSetAt>=120000UL)){routeSetTried=true;routeSetAt=n;routeSetKey=key;routeSetFound=false;JsonDocument rs;if(postRouteSet(flight.aircraft,rs)==200){for(JsonVariantConst row:rs.as<JsonArrayConst>()){if(cleanCallsign(str(row["callsign"]))!=cs)continue;JsonVariantConst p=row["plausible"];if(!(p.as<bool>()))continue;JsonArrayConst airports=row["_airports"].as<JsonArrayConst>();if(airports.size()!=2)continue;rsOrigin=routeSetAirport(airports[0]);rsDestination=routeSetAirport(airports[1]);rsO=routeSetPosition(airports[0]);rsD=routeSetPosition(airports[1]);routeSetFound=!rsOrigin.code.empty()&&!rsDestination.code.empty()&&routePlausible(flight.aircraft,rsO,rsD);break;}}}
    if(routeSetFound&&key==routeSetKey&&millis()-routeSetAt<180000UL&&routePlausible(flight.aircraft,rsO,rsD)){flight.routeFound=true;flight.origin=rsOrigin;flight.destination=rsDestination;flight.routeSource="ADSB.im";flight.routeOrigin=rsO;flight.routeDestination=rsD;}std::string prefix=cs.size()>=3?cs.substr(0,3):"";bool match=!prefix.empty()&&prefix==airlineIcao;
    if(prefix=="CSW"){flight.airline="Chair Airlines";flight.operatorName="Chair Airlines AG";}
    else if(match){flight.airline=airline;}
    return 1;
  }
};
}
