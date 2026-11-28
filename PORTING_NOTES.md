# XP11 port notes

Upstream revision reviewed: `40e6c8a8fa0d5668e464eae4d5b2a307611b4aac` from [domvid2005/WXPlane](https://github.com/domvid2005/WXPlane).

## XP12 to XP11 boundary

The original plugin builds around X-Plane 12's `XPLMWeather.h` API. That API stores weather at multiple locations, accepts batches, and exposes XP12-specific region behavior. XP11 targets XPLM303, so the port routes calls through `src/weather_api.h`: XP12 builds retain the SDK header; XP11 builds use the compatibility structure and route set/get/erase operations into `src/xp11_weather.cpp`.

The XP11 backend retains weather records in plugin memory, chooses the closest report whose radius and maximum altitude cover the aircraft, and writes the global writable weather datarefs. XP11's installed `Resources/plugins/DataRefs.txt` confirms the legacy 3-layer wind/cloud arrays and units used here: wind speed in knots, wind altitude in meters, cloud altitudes in meters, rain ratio, pressure in inHg and temperature/dewpoint in Celsius. WXPlane's weather API wind speeds are meters per second, and the backend converts those to knots.

The nearest-record behavior is intentionally a compatibility approximation. It does not reproduce XP12's multi-record spatial blending or update transitions. XP11 has only three global wind and cloud layers; the backend selects the nearest three available wind levels and maps cloud coverage to XP11's clear/cirrus/scattered/broken/overcast choices. XP12 weather record max range is honored when supplied, with a 30 nautical mile fallback radius and a 10 km fallback vertical limit.

On disable, the backend restores the original values captured at enable, including the real-weather and download toggles. If a selected record omits a usable field, the original value for that field/layer is restored rather than carrying stale data from the previous report.

## Target validation still needed

The Linux plugin compiles against SDK 4.3 headers with XPLM303. GitHub Actions builds the Windows x64 artifact for Proton. Both steps verify compilation and packaging only. Load/unload, dataref effects, weather restoration, network calls, and plugin logs still need observation in XP11.55r2 under Proton.
