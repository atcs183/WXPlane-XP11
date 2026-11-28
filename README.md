# WXPlane XP11 for CachyOS + Proton

This branch adapts WXPlane for X-Plane 11.50+ (XPLM303) and includes a Windows x64 plugin build for the Steam Proton version of X-Plane 11. The WXPlane author gave Jack permission to rebuild the add-on for X-Plane 11. Upstream source history and third-party license notices are retained.

## XP11 behavior and limits

X-Plane 11 does not provide XP12's per-location weather API. The XP11 backend keeps the reports in WXPlane and applies the nearest usable report to XP11's writable global weather datarefs as the aircraft moves. It captures the original weather values and restores them when WXPlane is disabled.

XP11 supports only three global wind and cloud layers. The backend maps reports into those layers and simplifies cloud coverage. It cannot provide XP12's spatial weather regions, full multi-layer profiles, or XP12's region blending and fade behavior. Treat report selection and the weather result as an approximation. Actual in-simulator operation through Proton has not yet been confirmed.

## Build for your Windows XP11 install

The **Build X-Plane 11 plugin** GitHub Actions workflow builds `win_x64/WXPlane.xpl`, the plugin format needed by Windows XP11 under Proton. Its artifact is named `WXPlane-XP11-Proton-win_x64`.

Create `X-Plane 11/Resources/plugins/WXPlane/`, then extract the artifact inside that folder. The resulting layout must be `Resources/plugins/WXPlane/win_x64/WXPlane.xpl`. Remove `Resources/plugins/WXPlane` to uninstall. Do not use the Linux `lin_x64` build with the Windows XP11 executable.

To build locally, use CMake, an X-Plane SDK 4.3 folder and the dependencies noted in `.github/workflows/build-xp11.yml`. Configure with `-DWX_XPLANE_TARGET=11`; the XP11 target compiles against XPLM303 and does not include the XPLMWeather header.

## Source

This port is based on [domvid2005/WXPlane](https://github.com/domvid2005/WXPlane). Third-party notices are in [LICENSES.txt](LICENSES.txt). The permission from the WXPlane author applies to rebuilding the add-on for XP11; no separate project license is asserted here.
