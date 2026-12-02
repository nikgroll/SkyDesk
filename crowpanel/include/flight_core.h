#pragma once
#include <cmath>
#include <string>
#include <cctype>
#include <algorithm>
namespace sky {
struct Location { double lat=NAN, lon=NAN; bool valid() const { return std::isfinite(lat)&&std::isfinite(lon)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180; } };
inline double distanceKm(Location a, Location b) {
  if (!a.valid()||!b.valid()) return NAN;
  const double r=3.141592653589793/180.0;
  double h=std::pow(std::sin((b.lat-a.lat)*r/2),2)+std::cos(a.lat*r)*std::cos(b.lat*r)*std::pow(std::sin((b.lon-a.lon)*r/2),2);
  return 12742.0*std::asin(std::sqrt(std::max(0.0,std::min(1.0,h))));
}
struct Aircraft { Location pos; std::string hex, callsign, type, registration; double altitude=NAN,speed=NAN,track=NAN,trueHeading=NAN,magHeading=NAN,seenPos=NAN,seen=NAN; bool ground=false; };
inline bool eligible(const Aircraft &a,Location center,double radius) { double d=distanceKm(center,a.pos); return !a.ground&&std::isfinite(d)&&d<=radius&&std::isfinite(a.seenPos)&&a.seenPos>=0&&a.seenPos<=60&&(!std::isfinite(a.seen)|| (a.seen>=0&&a.seen<=60)); }
inline std::string cleanCallsign(const std::string& raw){std::string s;for(unsigned char c:raw){if(std::isspace(c))continue;if(!std::isalnum(c))return {};s+=static_cast<char>(std::toupper(c));}return s.size()<=12?s:std::string{};}
struct Airport { std::string code,city,name; };
struct Flight { Aircraft aircraft; Airport origin,destination; std::string airline,flightNumber,source,operatorName,routeSource; double distance=NAN; Location routeOrigin,routeDestination; bool routeFound=false; };
}
