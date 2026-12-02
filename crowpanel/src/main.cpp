#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <time.h>
#include "panel.h"
#include "flight_api.h"
using namespace sky;
CrowPanel lcd; FlightApi api; Preferences prefs; Location center;
static lv_disp_draw_buf_t drawBuffer; static lv_disp_drv_t driver;
static lv_obj_t *statusLabel,*airline,*ident,*operatorLabel,*from,*to,*fromCity,*toCity,*fromName,*toName,*alt,*speed,*dist,*track,*foot;
static const uint32_t BG=0x0b1521, FG=0xe8eef5, MUTED=0x93a9bf, ACCENT=0x5ed8bd;
static unsigned long nextFetch=0,lastTick=0;
static void flush(lv_disp_drv_t *drv,const lv_area_t *a,lv_color_t *pixels){lcd.startWrite();lcd.pushImage(a->x1,a->y1,a->x2-a->x1+1,a->y2-a->y1+1,reinterpret_cast<lgfx::rgb565_t*>(pixels));lcd.endWrite();lv_disp_flush_ready(drv);}
static lv_obj_t *label(int x,int y,int w,const lv_font_t *font,uint32_t color,const char *initial,lv_text_align_t alignment=LV_TEXT_ALIGN_LEFT){auto *l=lv_label_create(lv_scr_act());lv_obj_set_pos(l,x,y);lv_obj_set_width(l,w);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_obj_set_style_text_font(l,font,0);lv_obj_set_style_text_align(l,alignment,0);lv_label_set_text(l,initial);return l;}
static void rect(int x,int y,int w,int h,uint32_t color,int radius=0){auto *o=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(o);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_radius(o,radius,0);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);}
static void makeUi(){lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(BG),0);lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
 rect(0,0,800,4,ACCENT);rect(24,56,752,100,0x152333,10);rect(24,168,752,168,0x152333,10);
 const int cards[]={24,214,404,598};for(int x:cards)rect(x,348,178,88,0x152333,10);
 label(24,16,520,&lv_font_montserrat_20,FG,"SKYDESK / AIR TRAFFIC");statusLabel=label(576,16,200,&lv_font_montserrat_20,ACCENT,"STARTING",LV_TEXT_ALIGN_RIGHT);
 airline=label(40,68,720,&lv_font_montserrat_28,FG,"SkyDesk");ident=label(40,111,720,&lv_font_montserrat_20,MUTED,"CrowPanel 5.0 / V0.13");operatorLabel=label(40,105,720,&lv_font_montserrat_14,MUTED,"");lv_obj_add_flag(operatorLabel,LV_OBJ_FLAG_HIDDEN);
 label(40,181,272,&lv_font_montserrat_14,MUTED,"DEPARTURE");label(488,181,272,&lv_font_montserrat_14,MUTED,"ARRIVAL",LV_TEXT_ALIGN_RIGHT);
 from=label(40,204,288,&lv_font_montserrat_48,FG,"--");to=label(472,204,288,&lv_font_montserrat_48,FG,"--",LV_TEXT_ALIGN_RIGHT);
 rect(344,240,112,2,0x456578);rect(384,220,40,40,0x152333);label(384,220,40,&lv_font_montserrat_28,ACCENT,">",LV_TEXT_ALIGN_CENTER);
 fromCity=label(40,264,296,&lv_font_montserrat_28,FG,"--");toCity=label(464,264,296,&lv_font_montserrat_28,FG,"--",LV_TEXT_ALIGN_RIGHT);
 fromName=label(40,300,312,&lv_font_montserrat_14,MUTED,"--");toName=label(448,300,312,&lv_font_montserrat_14,MUTED,"--",LV_TEXT_ALIGN_RIGHT);
 const int xs[]={40,230,420,614};const char *names[]={"ALTITUDE","SPEED","DISTANCE","TRACK"};
 lv_obj_t **values[]={&alt,&speed,&dist,&track};for(int i=0;i<4;i++){label(xs[i],361,160,&lv_font_montserrat_14,MUTED,names[i]);*values[i]=label(xs[i],389,160,&lv_font_montserrat_28,FG,"--");}
 foot=label(24,450,752,&lv_font_montserrat_14,MUTED,"ADSB.lol + ADSBDB / routes not guaranteed live");}
static std::string aircraftName(const std::string &code){static const struct {const char *code,*name;} types[]={{"A318","Airbus A318"},{"A319","Airbus A319"},{"A320","Airbus A320"},{"A321","Airbus A321"},{"A19N","Airbus A319neo"},{"A20N","Airbus A320neo"},{"A21N","Airbus A321neo"},{"A332","Airbus A330-200"},{"A333","Airbus A330-300"},{"A339","Airbus A330-900"},{"A359","Airbus A350-900"},{"A35K","Airbus A350-1000"},{"A388","Airbus A380-800"},{"B733","Boeing 737-300"},{"B737","Boeing 737-700"},{"B738","Boeing 737-800"},{"B739","Boeing 737-900"},{"B38M","Boeing 737 MAX 8"},{"B39M","Boeing 737 MAX 9"},{"B744","Boeing 747-400"},{"B748","Boeing 747-8"},{"B752","Boeing 757-200"},{"B763","Boeing 767-300"},{"B772","Boeing 777-200"},{"B77L","Boeing 777-200LR"},{"B773","Boeing 777-300"},{"B77W","Boeing 777-300ER"},{"B788","Boeing 787-8"},{"B789","Boeing 787-9"},{"B78X","Boeing 787-10"},{"BCS1","Airbus A220-100"},{"BCS3","Airbus A220-300"},{"E170","Embraer E170"},{"E175","Embraer E175"},{"E190","Embraer E190"},{"E195","Embraer E195"},{"E290","Embraer E190-E2"},{"E295","Embraer E195-E2"},{"AT72","ATR 72"},{"DH8D","Dash 8 Q400"},{"CRJ9","Bombardier CRJ900"}};for(const auto &type:types)if(code==type.code)return type.name;return code;}
static void tick(){unsigned long n=millis();lv_tick_inc(n-lastTick);lastTick=n;lv_timer_handler();}
static void text(lv_obj_t *obj,const std::string& value){lv_label_set_text(obj,value.empty()?"--":value.c_str());}
static std::string metric(double n,const char *unit,int decimals=0){if(!std::isfinite(n))return "--";char s[48];snprintf(s,sizeof(s),"%.*f",decimals,n);std::string value=s;auto dot=value.find('.');size_t end=dot==std::string::npos?value.size():dot;size_t first=value[0]=='-'?1:0;while(end>first+3){end-=3;value.insert(end,",");}return value+(std::string(unit)=="°"?"":" ")+unit;}
static void render(const Flight& f,const char *state,const char *note){lv_label_set_text(statusLabel,state);text(airline,f.airline.empty()?f.aircraft.callsign:f.airline);std::string info=f.flightNumber.empty()?f.aircraft.callsign:f.flightNumber;if(!f.aircraft.type.empty())info+="  /  "+aircraftName(f.aircraft.type);if(!f.aircraft.registration.empty())info+="  /  "+f.aircraft.registration;text(ident,info);if(!f.operatorName.empty()&&f.operatorName!=f.airline){text(operatorLabel,"Operator: "+f.operatorName);lv_obj_clear_flag(operatorLabel,LV_OBJ_FLAG_HIDDEN);lv_obj_set_y(ident,128);lv_obj_set_style_text_font(ident,&lv_font_montserrat_14,0);}else{lv_obj_add_flag(operatorLabel,LV_OBJ_FLAG_HIDDEN);lv_obj_set_y(ident,111);lv_obj_set_style_text_font(ident,&lv_font_montserrat_20,0);}text(from,f.origin.code);text(to,f.destination.code);text(fromCity,f.origin.city);text(toCity,f.destination.city);text(fromName,f.origin.name);text(toName,f.destination.name);text(alt,metric(f.aircraft.altitude,"ft"));text(speed,metric(f.aircraft.speed,"kt"));text(dist,metric(f.distance,"km",1));text(track,metric(f.aircraft.track,"°"));lv_label_set_text(foot,note);tick();}
static Location parseLocation(const char *s){Location p;char *e=nullptr;double lat=strtod(s,&e);if(e==s||*e!=',')return p;const char *q=e+1;double lon=strtod(q,&e);if(e==q)return p;while(*e&&isspace((unsigned char)*e))++e;if(*e)return p;p.lat=lat;p.lon=lon;return p;}
static void setupPortal(bool force){
 char coords[64]="";if(center.valid())snprintf(coords,sizeof(coords),"%.6f,%.6f",center.lat,center.lon);
 WiFiManager wm;WiFiManagerParameter location("coords","Location: latitude,longitude",coords,63);wm.addParameter(&location);wm.setConfigPortalTimeout(240);wm.setConnectTimeout(20);
 char password[13];snprintf(password,sizeof(password),"%08lx",(unsigned long)esp_random());
 wm.setAPCallback([&](WiFiManager*){Flight f;f.airline="Connect iPhone to SkyDesk-Setup";f.aircraft.callsign=std::string("Password: ")+password;render(f,"SETUP","Open 192.168.4.1 in Safari / enter Wi-Fi and coordinates");});
 bool ok=force?wm.startConfigPortal("SkyDesk-Setup",password):wm.autoConnect("SkyDesk-Setup",password);
 Location p=parseLocation(location.getValue());if(p.valid()){center=p;prefs.putDouble("lat",p.lat);prefs.putDouble("lon",p.lon);}if(!ok)Serial.println("Setup timed out or Wi-Fi failed");
 if(WiFi.status()==WL_CONNECTED)configTime(0,0,"pool.ntp.org","time.nist.gov");
}
void setup(){Serial.begin(115200);prefs.begin("skydesk",false);center.lat=prefs.getDouble("lat",NAN);center.lon=prefs.getDouble("lon",NAN);
 lcd.init();pinMode(2,OUTPUT);digitalWrite(2,HIGH);lcd.setRotation(0);lv_init();
 auto *buf=(lv_color_t*)heap_caps_malloc(800*24*sizeof(lv_color_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);if(!buf){Serial.println("LVGL buffer allocation failed");return;}lv_disp_draw_buf_init(&drawBuffer,buf,nullptr,800*24);lv_disp_drv_init(&driver);driver.hor_res=800;driver.ver_res=480;driver.flush_cb=flush;driver.draw_buf=&drawBuffer;lv_disp_drv_register(&driver);lastTick=millis();makeUi();Flight boot;boot.airline="Connecting to Wi-Fi";render(boot,"STARTING","Waiting for network and location");setupPortal(!center.valid());nextFetch=millis();}
void loop(){if(!statusLabel){delay(1000);return;}tick();if(Serial.available()){String cmd=Serial.readStringUntil('\n');cmd.trim();if(cmd=="setup")setupPortal(true);}
 if((int32_t)(millis()-nextFetch)>=0){nextFetch=millis()+30000;if(!center.valid()){Flight f;f.airline="Location required";render(f,"SETUP","Enter coordinates in setup portal / serial command: setup");}else if(WiFi.status()!=WL_CONNECTED){Flight f;f.airline="Wi-Fi disconnected";render(f,"OFFLINE","Reconnecting / serial command: setup");WiFi.reconnect();}else if(time(nullptr)<1700000000){Flight f;f.airline="Synchronising clock";render(f,"WAIT","Clock required for secure HTTPS connections");configTime(0,0,"pool.ntp.org","time.nist.gov");nextFetch=millis()+10000;}else{lv_label_set_text(statusLabel,"UPDATING");tick();Flight f;int result=api.fetch(center,100.0,f);if(result==1)render(f,"LIVE",(f.source+(f.routeFound?" + "+f.routeSource+" / estimated route":" / route unverified")).c_str());else if(result==0){f.airline="No aircraft nearby";render(f,"NO FLIGHT",(f.source+" / no recent aircraft within 100 km").c_str());}else{f.airline="Data temporarily unavailable";render(f,"OFFLINE",("API error "+std::to_string(result)+" / retry in 30 sec").c_str());}}}delay(5);}
