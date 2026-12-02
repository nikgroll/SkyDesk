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
static lv_obj_t *statusLabel,*airline,*ident,*from,*to,*fromCity,*toCity,*fromName,*toName,*alt,*speed,*dist,*track,*foot;
static const uint32_t BG=0x101b28, FG=0xeaf1f8, MUTED=0x9eb2c7, ACCENT=0x77dbc0;
static unsigned long nextFetch=0,lastTick=0;
static void flush(lv_disp_drv_t *drv,const lv_area_t *a,lv_color_t *pixels){lcd.startWrite();lcd.pushImage(a->x1,a->y1,a->x2-a->x1+1,a->y2-a->y1+1,reinterpret_cast<lgfx::rgb565_t*>(pixels));lcd.endWrite();lv_disp_flush_ready(drv);}
static lv_obj_t *label(int x,int y,int w,const lv_font_t *font,uint32_t color,const char *initial,lv_text_align_t alignment=LV_TEXT_ALIGN_LEFT){auto *l=lv_label_create(lv_scr_act());lv_obj_set_pos(l,x,y);lv_obj_set_width(l,w);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_obj_set_style_text_font(l,font,0);lv_obj_set_style_text_align(l,alignment,0);lv_label_set_text(l,initial);return l;}
static void line(int y){auto *o=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(o);lv_obj_set_pos(o,30,y);lv_obj_set_size(o,740,1);lv_obj_set_style_bg_color(o,lv_color_hex(0x304155),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);}
static void makeUi(){lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(BG),0);lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
 label(30,18,530,&lv_font_montserrat_20,MUTED,"SKYDESK / NEAREST AIRCRAFT");statusLabel=label(570,18,200,&lv_font_montserrat_20,ACCENT,"STARTING",LV_TEXT_ALIGN_RIGHT);
 airline=label(30,63,740,&lv_font_montserrat_28,FG,"SkyDesk");ident=label(30,103,740,&lv_font_montserrat_20,MUTED,"CrowPanel 5.0 / V0.1");line(144);
 label(30,163,280,&lv_font_montserrat_20,MUTED,"DEPARTURE");label(490,163,280,&lv_font_montserrat_20,MUTED,"ARRIVAL",LV_TEXT_ALIGN_RIGHT);
 from=label(30,194,280,&lv_font_montserrat_48,FG,"--");to=label(490,194,280,&lv_font_montserrat_48,FG,"--",LV_TEXT_ALIGN_RIGHT);label(320,215,160,&lv_font_montserrat_28,ACCENT,"------ >",LV_TEXT_ALIGN_CENTER);
 fromCity=label(30,258,310,&lv_font_montserrat_28,FG,"--");toCity=label(460,258,310,&lv_font_montserrat_28,FG,"--",LV_TEXT_ALIGN_RIGHT);
 fromName=label(30,297,355,&lv_font_montserrat_20,MUTED,"--");toName=label(415,297,355,&lv_font_montserrat_20,MUTED,"--",LV_TEXT_ALIGN_RIGHT);line(337);
 label(30,354,180,&lv_font_montserrat_20,MUTED,"ALTITUDE");label(220,354,180,&lv_font_montserrat_20,MUTED,"SPEED");label(410,354,180,&lv_font_montserrat_20,MUTED,"DISTANCE");label(600,354,170,&lv_font_montserrat_20,MUTED,"TRACK");
 alt=label(30,386,180,&lv_font_montserrat_28,FG,"--");speed=label(220,386,180,&lv_font_montserrat_28,FG,"--");dist=label(410,386,180,&lv_font_montserrat_28,FG,"--");track=label(600,386,170,&lv_font_montserrat_28,FG,"--");foot=label(30,446,740,&lv_font_montserrat_14,MUTED,"ADSB.lol + ADSBDB / routes not guaranteed live");}
static void tick(){unsigned long n=millis();lv_tick_inc(n-lastTick);lastTick=n;lv_timer_handler();}
static void text(lv_obj_t *obj,const std::string& value){lv_label_set_text(obj,value.empty()?"--":value.c_str());}
static std::string metric(double n,const char *unit,int decimals=0){if(!std::isfinite(n))return "--";char s[48];snprintf(s,sizeof(s),"%.*f %s",decimals,n,unit);return s;}
static void render(const Flight& f,const char *state,const char *note){lv_label_set_text(statusLabel,state);text(airline,f.airline.empty()?f.aircraft.callsign:f.airline);std::string info=f.flightNumber.empty()?f.aircraft.callsign:f.flightNumber;if(!f.aircraft.type.empty())info+="  /  "+f.aircraft.type;if(!f.aircraft.registration.empty())info+="  /  "+f.aircraft.registration;text(ident,info);text(from,f.origin.code);text(to,f.destination.code);text(fromCity,f.origin.city);text(toCity,f.destination.city);text(fromName,f.origin.name);text(toName,f.destination.name);text(alt,metric(f.aircraft.altitude,"ft"));text(speed,metric(f.aircraft.speed,"kt"));text(dist,metric(f.distance,"km",1));text(track,metric(f.aircraft.track,"deg"));lv_label_set_text(foot,note);tick();}
static void demo(){Flight f;f.airline="Austrian Airlines";f.flightNumber="OS455";f.aircraft.type="A320";f.origin={"VIE","Vienna","Vienna International Airport"};f.destination={"LHR","London","Heathrow Airport"};f.aircraft.altitude=34000;f.aircraft.speed=450;f.distance=8.4;f.aircraft.track=285;render(f,"DEMO","Illustrative data only / no live connection");}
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
 auto *buf=(lv_color_t*)heap_caps_malloc(800*24*sizeof(lv_color_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);if(!buf){Serial.println("LVGL buffer allocation failed");return;}lv_disp_draw_buf_init(&drawBuffer,buf,nullptr,800*24);lv_disp_drv_init(&driver);driver.hor_res=800;driver.ver_res=480;driver.flush_cb=flush;driver.draw_buf=&drawBuffer;lv_disp_drv_register(&driver);lastTick=millis();makeUi();demo();delay(800);setupPortal(!center.valid());nextFetch=millis();}
void loop(){if(!statusLabel){delay(1000);return;}tick();if(Serial.available()){String cmd=Serial.readStringUntil('\n');cmd.trim();if(cmd=="setup")setupPortal(true);if(cmd=="demo"){demo();nextFetch=millis()+180000;}}
 if((int32_t)(millis()-nextFetch)>=0){nextFetch=millis()+180000;if(!center.valid()){Flight f;f.airline="Location required";render(f,"SETUP","Enter coordinates in setup portal / serial command: setup");}else if(WiFi.status()!=WL_CONNECTED){Flight f;f.airline="Wi-Fi disconnected";render(f,"OFFLINE","Reconnecting / serial command: setup");WiFi.reconnect();}else if(time(nullptr)<1700000000){Flight f;f.airline="Synchronising clock";render(f,"WAIT","Clock required for secure HTTPS connections");configTime(0,0,"pool.ntp.org","time.nist.gov");nextFetch=millis()+10000;}else{lv_label_set_text(statusLabel,"UPDATING");tick();Flight f;int result=api.fetch(center,10.0,f);if(result==1)render(f,"LIVE",f.routeFound?"ADSB.lol + ADSBDB / route database, not confirmed live":"ADSB.lol / route unavailable in ADSBDB");else if(result==0){f.airline="No aircraft nearby";render(f,"NO FLIGHT","No recent airborne aircraft within 10 km");}else{f.airline="Data temporarily unavailable";render(f,"OFFLINE",("API error "+std::to_string(result)+" / retry in 180 sec").c_str());}}}delay(5);}
