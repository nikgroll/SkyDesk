#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
// Elecrow DIS07050H 5.0-inch RGB pin assignment; see manufacturer README.
class CrowPanel : public lgfx::LGFX_Device {
  lgfx::Bus_RGB bus; lgfx::Panel_RGB panel;
public:
  CrowPanel(){
    auto c=bus.config(); c.panel=&panel;
    c.pin_d0=8; c.pin_d1=3; c.pin_d2=46; c.pin_d3=9; c.pin_d4=1;
    c.pin_d5=5; c.pin_d6=6; c.pin_d7=7; c.pin_d8=15; c.pin_d9=16; c.pin_d10=4;
    c.pin_d11=45; c.pin_d12=48; c.pin_d13=47; c.pin_d14=21; c.pin_d15=14;
    c.pin_henable=40; c.pin_vsync=41; c.pin_hsync=39; c.pin_pclk=0; c.freq_write=15000000;
    c.hsync_polarity=0; c.hsync_front_porch=8; c.hsync_pulse_width=4; c.hsync_back_porch=43;
    c.vsync_polarity=0; c.vsync_front_porch=8; c.vsync_pulse_width=4; c.vsync_back_porch=12;
    c.pclk_active_neg=1; c.de_idle_high=0; c.pclk_idle_high=0; bus.config(c);
    auto p=panel.config(); p.memory_width=p.panel_width=800; p.memory_height=p.panel_height=480; p.offset_x=p.offset_y=0; panel.config(p);
    panel.setBus(&bus);setPanel(&panel);
  }
};
