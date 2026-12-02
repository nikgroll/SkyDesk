#include "flight_core.h"
#include <cassert>
#include <iostream>
using namespace sky;
int main(){Location a; a.lat=48.2;a.lon=16.37;Location b=a;assert(distanceKm(a,b)==0);b.lat+=1;assert(std::abs(distanceKm(a,b)-111.195)<0.02);Location bad;assert(!bad.valid());assert(std::isnan(distanceKm(a,bad)));Aircraft x;x.pos=a;x.seenPos=1;x.seen=1;assert(eligible(x,a,10));x.ground=true;assert(!eligible(x,a,10));x.ground=false;x.seenPos=61;assert(!eligible(x,a,10));x.seenPos=NAN;assert(!eligible(x,a,10));x.seenPos=1;x.pos=b;assert(!eligible(x,a,10));assert(cleanCallsign(" aua455  ")=="AUA455");assert(cleanCallsign("A/UA").empty());std::cout<<"Core tests passed\n";}
