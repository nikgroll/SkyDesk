# SkyDesk — CrowPanel firmware V0.1

Native C++ firmware for Elecrow CrowPanel 5.0 DIS07050H (ESP32-S3, 800×480 RGB, N4R8 per manufacturer). Independent prototype beside the existing TheFlightWall firmware; does not replace original files. No API credentials, no paid calls. Hardware revision, PlatformIO build and live network behavior are not yet verified.

## Setup
- Open this folder in PlatformIO. Run `pio run -e crowpanel_5` to compile; `pio run -e crowpanel_5 -t upload` to flash once board revision and USB port are verified. Back up factory firmware first.
- First boot displays a demo briefly, then opens a password-protected WiFiManager setup access point. Password is shown on display. Connect phone to SkyDesk-Setup and open 192.168.4.1. Enter Wi-Fi credentials and coordinates in latitude,longitude format. Do not enter credentials on a public website.
- The repository's `docs/location.html` is an HTTPS-hostable phone helper: it uses the browser location permission and provides coordinates for pasting into local setup. It does not transmit location by itself. Automatic phone-to-device transfer is not implemented yet; direct geolocation in the ESP32 HTTP captive portal is not supported by Safari.
- Preferences stores the coordinates; WiFiManager/ESP32 retains Wi-Fi settings. No phone needed after initial setup. For relocation or Wi-Fi changes use USB serial 115200 and send setup followed by newline. Touch and on-device settings are not implemented yet; V3 requires expander touch reset per vendor.
- Live refresh 180 s; default radius 10 km (horizontal distance); exclude ground and stale positions. Route lookup cached for current callsign (15 min success, 5 min otherwise). Missing routes are shown as missing, not guessed. Flight route is database lookup, not a confirmed live flight plan. TLS uses selected public roots generated at build from certifi and NTP, no insecure bypass. If API certificate chains change, review scripts/trust.py.
- Demo is explicitly marked. No aircraft pictures or airline logos yet. No browser WASM simulator of the actual LVGL C++ is built yet.

## Sources
- Board: https://github.com/Elecrow-RD/CrowPanel-5.0-HMI-ESP32-Display-800x480 (RGB pin definitions; confirm revision before flashing).
- Original architecture: https://github.com/AxisNimble/TheFlightWall_OSS (separated data and display adapters; original code not copied into this prototype).
- Live positions: https://adsb.lol/ (ADSB.lol contributors; https://github.com/adsblol/api).
- Route data: https://www.adsbdb.com/ (ADSBDB public API; usage subject to provider terms and availability).

## Tests
`g++ -std=c++11 -Iinclude tests/core_test.cpp -o /tmp/skytest && /tmp/skytest` tests pure C++ geographic distance, filtering and callsign sanitization. No toolchain or hardware testing yet.

## Browser preview V0.2
GitHub Pages is static and ADSB.lol does not allow browser cross-origin reads. Import this repository into Vercel (Other framework, root directory repository root, output directory docs via vercel.json). Set SKYDESK_PREVIEW_TOKEN to a private password of at least 16 characters in Vercel Environment Variables before deployment, never in GitHub. Enter the same code in the browser preview. Optional ADSB_LOL_API_KEY can be configured server-side if needed. No public unrestricted proxy. The ESP32 firmware makes its own direct HTTPS requests and does not rely on Vercel. Anonymous ADSB.lol quota is currently 500 calls per IP/day; 180-second polling is up to 480/day per continuously active client, subject to shared-IP and other usage. Preview requests and firmware can consume the same quota if their egress IP overlaps; API availability is not guaranteed. Vercel deployment and live integration not yet tested.
