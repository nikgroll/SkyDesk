# SkyDesk — CrowPanel firmware V0.1

Native C++ firmware for Elecrow CrowPanel 5.0 DIS07050H (ESP32-S3, 800×480 RGB, N4R8 per manufacturer). Independent prototype beside the existing TheFlightWall firmware; does not replace original files. No API credentials, no paid calls. Hardware revision, PlatformIO build and live network behavior are not yet verified.

## Setup
- Open this folder in PlatformIO. Run `pio run -e crowpanel_5` to compile; `pio run -e crowpanel_5 -t upload` to flash once board revision and USB port are verified. Back up factory firmware first.
- First boot displays the actual setup or connection state, then opens a password-protected WiFiManager setup access point when required. Password is shown on display. Connect phone to SkyDesk-Setup and open 192.168.4.1. Enter Wi-Fi credentials and coordinates in latitude,longitude format. Do not enter credentials on a public website.
- The repository's `docs/location.html` is an HTTPS-hostable phone helper: it uses the browser location permission and provides coordinates for pasting into local setup. It does not transmit location by itself. Automatic phone-to-device transfer is not implemented yet; direct geolocation in the ESP32 HTTP captive portal is not supported by Safari.
- Preferences stores the coordinates; WiFiManager/ESP32 retains Wi-Fi settings. No phone needed after initial setup. For relocation or Wi-Fi changes use USB serial 115200 and send setup followed by newline. Touch and on-device settings are not implemented yet; V3 requires expander touch reset per vendor.
- Live refresh 30 s; default radius 100 km (horizontal distance); exclude ground and stale positions. Route lookup cached for current callsign (15 min success, 5 min otherwise). Missing routes are shown as missing, not guessed. Flight route is database lookup, not a confirmed live flight plan. TLS uses selected public roots generated at build from certifi and NTP, no insecure bypass. If API certificate chains change, review scripts/trust.py.
- No demo or fabricated flight data in the runtime. No aircraft pictures or airline logos yet. No browser WASM simulator of the actual LVGL C++ is built yet.

## Sources
- Board: https://github.com/Elecrow-RD/CrowPanel-5.0-HMI-ESP32-Display-800x480 (RGB pin definitions; confirm revision before flashing).
- Original architecture: https://github.com/AxisNimble/TheFlightWall_OSS (separated data and display adapters; original code not copied into this prototype).
- Live positions: https://adsb.lol/ (ADSB.lol contributors; https://github.com/adsblol/api).
- Route data: https://www.adsbdb.com/ (ADSBDB public API; usage subject to provider terms and availability).

## Tests
`g++ -std=c++11 -Iinclude tests/core_test.cpp -o /tmp/skytest && /tmp/skytest` tests pure C++ geographic distance, filtering and callsign sanitization. No toolchain or hardware testing yet.

## Browser preview V0.3
Use the existing Vercel deployment. No password or environment variables required. The endpoint only fetches the nearest recent airborne aircraft and its associated route from two fixed public providers; no API keys are forwarded. The 180-second browser polling, per-instance 120-second IP cooldown, 480-call rolling daily window and bounded route cache reduce abuse but are not distributed access control or guaranteed global quota enforcement. The preview URL is public. Device coordinates are sent to Vercel and ADSB.lol when the user explicitly starts location-based tracking. Native firmware remains independent of Vercel. GitHub Pages cannot serve this API. Deployment and live connection still need verification.

## Display V0.4
Shared visual layout: dark navy panels, accent strip, large airport codes, dedicated flight metrics, expanded names for common ICAO aircraft types (unknown codes remain unchanged). The web preview reproduces the 800×480 layout using scalable CSS; the native LVGL UI uses pixel coordinates. No changes to the working API endpoint or polling. Actual native rendering and font coverage require a firmware build and hardware test. No airline-logo or aircraft-photo sources have been integrated yet.

## V0.5 — wider search
Search the nearest eligible airborne aircraft within 50 km, using one ADSB.lol request per polling cycle (27 nautical miles, then filter to exactly 50 km horizontal distance). No increase in polling frequency. Browser and firmware use the same search radius; no-flight state still appears if no eligible aircraft is found. Native build and hardware verification are pending.

## V0.6
The preview returns a labelled cached response when the same IP requests a nearby location (within 2 km) within 180 seconds; cached results carry their original retrieval timestamp and are never labelled LIVE. The in-memory cache is best-effort per server instance, and limits remain. A 28 NM upstream search covers the entire 50 km circle. Browser and firmware reject database airport pairs if origin/destination coordinates are missing or if the sum of distances from aircraft to the airports exceeds max(1.35 times direct leg, direct leg + 150 km). This is only a geographic heuristic, not a confirmed flight plan. Airline metadata is retained. Build and live verification pending.

## V0.7 — clean preview and controls
Browser settings are hidden behind a gear button. First use has one live-start action; after successful location permission, a local preference (not coordinates) enables automatic location requests on reopening. Manual mode clears the auto-location preference. (The demo option was removed in V0.8.) The normal display contains no external controls or explanatory text. Actual touch-controlled native settings remain pending until board revision and touch driver are confirmed; existing firmware setup portal still works as before. Search radius is shown but not adjustable yet. Airline/route data is unchanged; actual operator and marketing brand are not independently verified.

## V0.8 — live only
Removed demo controls, mock flight data from initial HTML, and the native demo function and serial demo command. The only runtime states are actual setup, connecting, live/cached observations, no aircraft, wait and error. The browser remains a separate preview; native hardware compilation and live deployment verification are pending.

## V0.9 — browser media
Optional airline logo based on the IATA code only when ADSBDB's airline ICAO matches the actual callsign prefix. PNGs are requested directly from the documented Airlines Logo Collection CDN (https://github.com/spydogenesis/airlines-logo); marks belong to their owners. Aircraft thumbnail lookup uses Planespotters by registration, or exact Mode-S hex when registration is absent/invalid. Only HTTPS thumbnail URLs on plnspttrs.net and linked original photo pages on planespotters.net with photographer credit are accepted. Images are never proxied, stored, or committed; the browser loads the exact thumbnail and links to the original. Historical imagery may not represent the current livery. Missing or failed images are hidden and never replaced with an unrelated plane. Photo lookup is optional, has a 3.5-second timeout and runs alongside route lookup. Core ADSB polling and native firmware are unchanged. Native image rendering and rights-compatible attribution/linking on the touch device require separate implementation and testing. Provider image availability and Vercel deployment not yet verified.

## V0.10 — wider coverage and diagnostics
The preview and firmware select the nearest recent eligible aircraft within 100 km, with one 54 NM upstream request per cycle. The preview settings expose counts received, valid positions, fresh airborne records, candidates inside 50 and 100 km, timestamp, cache status, and browser location accuracy (without exposing exact coordinates in the UI). Existing three-minute polling and request limits remain unchanged. No alternate provider is introduced; coverage can still differ from FR24. The native UI and browser deployment remain unverified. Historical screenshots cannot be reconstructed from current API results.

## V0.11 — dual positions providers
Primary: adsb.fi public v3 geographic endpoint (https://adsb.fi/, https://github.com/adsbfi/opendata), personal non-commercial use only, documented 1 request/sec limit. ADSB.lol is fallback if primary fails or returns no eligible plane; fallback throttled to one request per 180 seconds per native device / server instance, with the existing 480-call per-instance daily cap for browser fallback. Browser primary cooldown 15 sec per IP, 1.1 sec per instance; recent responses reused for 25 sec. These are best-effort limits, not distributed quotas. Normal polling every 30 sec, measured after completion in browser. Source is displayed in UI, diagnostics include fallback status. Native uses independent HTTPS; TLS compatibility for adsb.fi not tested. No paid API keys. The Vercel URL remains publicly reachable but is intended only for the owner's private use; do not distribute it. Live API, deployment and full native build still need verification.
