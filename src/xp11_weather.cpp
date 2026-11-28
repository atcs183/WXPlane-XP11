// C++17, X-Plane 11 plugin, XPLM303, CachyOS/Proton-compatible global weather backend.
#include "xp11_weather.h"

#include "XPLMDataAccess.h"
#include "XPLMNavigation.h"
#include "XPLMPlugin.h"
#include "XPLMUtilities.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace {

struct Record {
    double latitude = 0.0;
    double longitude = 0.0;
    double groundAltitudeM = 0.0;
    std::string airportId;
    XPLMWeatherInfo_t info{};
};

struct FloatValue {
    XPLMDataRef ref = nullptr;
    float original = 0.0f;
    float last = 0.0f;
    bool saved = false;
    bool hasLast = false;
};

struct IntValue {
    XPLMDataRef ref = nullptr;
    int original = 0;
    int last = 0;
    bool saved = false;
    bool hasLast = false;
};

struct WeatherRefs {
    std::array<FloatValue, 3> windAltitude{};
    std::array<FloatValue, 3> windDirection{};
    std::array<FloatValue, 3> windSpeed{};
    std::array<FloatValue, 3> shearDirection{};
    std::array<FloatValue, 3> shearSpeed{};
    std::array<FloatValue, 3> turbulence{};
    std::array<IntValue, 3> cloudType{};
    std::array<FloatValue, 3> cloudBase{};
    std::array<FloatValue, 3> cloudTop{};
    FloatValue visibility;
    FloatValue rain;
    FloatValue thunderstorm;
    FloatValue pressure;
    FloatValue temperature;
    FloatValue dewpoint;
    FloatValue thermalRate;
    IntValue realWeather;
    IntValue downloadRealWeather;
    XPLMDataRef aircraftLatitude = nullptr;
    XPLMDataRef aircraftLongitude = nullptr;
    XPLMDataRef aircraftAltitude = nullptr;
};

WeatherRefs g_refs;
std::vector<Record> g_records;
std::vector<Record> g_pending;
std::vector<Record> g_pendingErase;
bool g_batch = false;
bool g_active = false;

float findFloat(const char* path, FloatValue& value) {
    value.ref = XPLMFindDataRef(path);
    if (value.ref && XPLMCanWriteDataRef(value.ref)) {
        value.original = XPLMGetDataf(value.ref);
        value.last = value.original;
        value.saved = true;
        value.hasLast = true;
    }
    return value.saved ? value.original : 0.0f;
}

int findInt(const char* path, IntValue& value) {
    value.ref = XPLMFindDataRef(path);
    if (value.ref && XPLMCanWriteDataRef(value.ref)) {
        value.original = XPLMGetDatai(value.ref);
        value.last = value.original;
        value.saved = true;
        value.hasLast = true;
    }
    return value.saved ? value.original : 0;
}

void set(FloatValue& value, float next) {
    if (!value.ref || !XPLMCanWriteDataRef(value.ref) || !std::isfinite(next)) return;
    if (value.hasLast && std::fabs(value.last - next) < 0.005f) return;
    XPLMSetDataf(value.ref, next);
    value.last = next;
    value.hasLast = true;
}

void set(IntValue& value, int next) {
    if (!value.ref || !XPLMCanWriteDataRef(value.ref) || (value.hasLast && value.last == next)) return;
    XPLMSetDatai(value.ref, next);
    value.last = next;
    value.hasLast = true;
}

void restore(FloatValue& value) {
    if (value.saved) set(value, value.original);
}

void restore(IntValue& value) {
    if (value.saved) set(value, value.original);
}

double distanceNm(double lat1, double lon1, double lat2, double lon2) {
    constexpr double radians = 0.017453292519943295;
    const double p1 = lat1 * radians;
    const double p2 = lat2 * radians;
    const double dp = (lat2 - lat1) * radians;
    const double dl = (lon2 - lon1) * radians;
    const double a = std::sin(dp * 0.5) * std::sin(dp * 0.5) + std::cos(p1) * std::cos(p2) * std::sin(dl * 0.5) * std::sin(dl * 0.5);
    return 3440.065 * 2.0 * std::atan2(std::sqrt(a), std::sqrt(std::max(0.0, 1.0 - a)));
}

bool sameKey(const Record& a, const Record& b) {
    if (!a.airportId.empty() || !b.airportId.empty()) return !a.airportId.empty() && a.airportId == b.airportId;
    return std::fabs(a.latitude - b.latitude) < 0.00001 && std::fabs(a.longitude - b.longitude) < 0.00001;
}

void eraseKey(const Record& key) {
    g_records.erase(std::remove_if(g_records.begin(), g_records.end(), [&](const Record& current) { return sameKey(current, key); }), g_records.end());
}

void upsert(const Record& record) {
    eraseKey(record);
    g_records.push_back(record);
}

const Record* nearest(double latitude, double longitude, double altitudeM) {
    const Record* best = nullptr;
    double bestDistance = std::numeric_limits<double>::max();
    for (const Record& record : g_records) {
        const double d = distanceNm(latitude, longitude, record.latitude, record.longitude);
        const double radius = record.info.radius_nm > 0.0f ? record.info.radius_nm : 30.0;
        const double maxAltitudeM = record.info.max_altitude_msl_ft > 0.0f ? record.info.max_altitude_msl_ft * 0.3048 : 10000.0;
        if (d > radius || altitudeM > maxAltitudeM || d >= bestDistance) continue;
        best = &record;
        bestDistance = d;
    }
    return best;
}

int xp11CloudType(const XPLMWeatherInfoClouds_t& cloud) {
    if (cloud.coverage <= 0.05f || cloud.alt_top <= cloud.alt_base) return 0;
    if (cloud.cloud_type < 0.5f) return 1;  // high cirrus
    if (cloud.coverage < 0.25f) return 0;
    if (cloud.coverage < 0.50f) return 2;  // scattered
    if (cloud.coverage < 0.80f) return 3;  // broken
    return 4;                              // overcast
}

void restoreOutput() {
    for (int i = 0; i < 3; ++i) {
        restore(g_refs.windAltitude[i]);
        restore(g_refs.windDirection[i]);
        restore(g_refs.windSpeed[i]);
        restore(g_refs.shearDirection[i]);
        restore(g_refs.shearSpeed[i]);
        restore(g_refs.turbulence[i]);
        restore(g_refs.cloudType[i]);
        restore(g_refs.cloudBase[i]);
        restore(g_refs.cloudTop[i]);
    }
    restore(g_refs.visibility);
    restore(g_refs.rain);
    restore(g_refs.thunderstorm);
    restore(g_refs.pressure);
    restore(g_refs.temperature);
    restore(g_refs.dewpoint);
    restore(g_refs.thermalRate);
}

void apply(const Record* record) {
    if (!record) {
        restoreOutput();
        return;
    }
    const XPLMWeatherInfo_t& info = record->info;
    constexpr std::array<float, 3> targetAltitudeM{0.0f, 3000.0f, 9000.0f};
    for (size_t i = 0; i < targetAltitudeM.size(); ++i) {
        const XPLMWeatherInfoWinds_t* source = nullptr;
        float bestDistance = std::numeric_limits<float>::max();
        for (const auto& wind : info.wind_layers) {
            if (wind.speed < 0.0f) continue;
            const float d = std::fabs(wind.alt_msl - targetAltitudeM[i]);
            if (d < bestDistance) { source = &wind; bestDistance = d; }
        }
        if (source) {
            set(g_refs.windAltitude[i], source->alt_msl);
            set(g_refs.windDirection[i], std::fmod(source->direction + 360.0f, 360.0f));
            set(g_refs.windSpeed[i], source->speed * 1.94384449f);  // XP11's legacy datarefs use knots.
            set(g_refs.shearDirection[i], std::fmod(source->direction + 360.0f, 360.0f));
            set(g_refs.shearSpeed[i], std::max(0.0f, source->gust_speed - source->speed) * 1.94384449f);
            set(g_refs.turbulence[i], std::max(0.0f, std::min(10.0f, source->turbulence * 10.0f)));
        } else {
            restore(g_refs.windAltitude[i]);
            restore(g_refs.windDirection[i]);
            restore(g_refs.windSpeed[i]);
            restore(g_refs.shearDirection[i]);
            restore(g_refs.shearSpeed[i]);
            restore(g_refs.turbulence[i]);
        }
    }
    size_t cloudIndex = 0;
    for (const auto& cloud : info.cloud_layers) {
        if (cloudIndex >= 3) break;
        const size_t i = cloudIndex++;
        if (xp11CloudType(cloud) == 0) {
            set(g_refs.cloudType[i], 0);
            set(g_refs.cloudBase[i], 0.0f);
            set(g_refs.cloudTop[i], 0.0f);
        } else {
            set(g_refs.cloudType[i], xp11CloudType(cloud));
            set(g_refs.cloudBase[i], cloud.alt_base);
            set(g_refs.cloudTop[i], cloud.alt_top);
        }
    }
    while (cloudIndex < 3) {
        set(g_refs.cloudType[cloudIndex], 0);
        set(g_refs.cloudBase[cloudIndex], 0.0f);
        set(g_refs.cloudTop[cloudIndex], 0.0f);
        ++cloudIndex;
    }
    if (info.visibility > 0.0f) set(g_refs.visibility, info.visibility);
    else restore(g_refs.visibility);
    set(g_refs.rain, std::max(0.0f, std::min(1.0f, info.precip_rate)));
    set(g_refs.thunderstorm, info.precip_rate >= 0.65f ? std::min(1.0f, info.precip_rate) : 0.0f);
    if (info.pressure_alt > 0.0f) set(g_refs.pressure, info.pressure_alt / 3386.389f);
    else if (info.pressure_sl > 0.0f) set(g_refs.pressure, info.pressure_sl / 3386.389f);
    else restore(g_refs.pressure);
    if (info.temperature_alt > -273.15f) {
        set(g_refs.temperature, info.temperature_alt + static_cast<float>(record->groundAltitudeM * 0.0065));
    } else restore(g_refs.temperature);
    if (info.dewpoint_alt > -273.15f) {
        set(g_refs.dewpoint, info.dewpoint_alt + static_cast<float>(record->groundAltitudeM * 0.0065));
    } else restore(g_refs.dewpoint);
    if (info.thermal_climb >= 0.0f) set(g_refs.thermalRate, info.thermal_climb);
    else restore(g_refs.thermalRate);
}

Record makeLocation(double latitude, double longitude, double groundAltitudeM, XPLMWeatherInfo_t* info) {
    Record record;
    record.latitude = latitude;
    record.longitude = longitude;
    record.groundAltitudeM = groundAltitudeM;
    if (info) record.info = *info;
    return record;
}

void addOrStage(const Record& record) {
    if (g_batch) g_pending.push_back(record);
    else {
        upsert(record);
        wx11::update();
    }
}

void eraseOrStage(const Record& record) {
    if (g_batch) g_pendingErase.push_back(record);
    else {
        eraseKey(record);
        wx11::update();
    }
}

}  // namespace

namespace wx11 {

bool start() {
    if (g_active) return true;
    for (int i = 0; i < 3; ++i) {
        char path[96];
        std::snprintf(path, sizeof path, "sim/weather/wind_altitude_msl_m[%d]", i);
        findFloat(path, g_refs.windAltitude[i]);
        std::snprintf(path, sizeof path, "sim/weather/wind_direction_degt[%d]", i);
        findFloat(path, g_refs.windDirection[i]);
        std::snprintf(path, sizeof path, "sim/weather/wind_speed_kt[%d]", i);
        findFloat(path, g_refs.windSpeed[i]);
        std::snprintf(path, sizeof path, "sim/weather/shear_direction_degt[%d]", i);
        findFloat(path, g_refs.shearDirection[i]);
        std::snprintf(path, sizeof path, "sim/weather/shear_speed_kt[%d]", i);
        findFloat(path, g_refs.shearSpeed[i]);
        std::snprintf(path, sizeof path, "sim/weather/turbulence[%d]", i);
        findFloat(path, g_refs.turbulence[i]);
        std::snprintf(path, sizeof path, "sim/weather/cloud_type[%d]", i);
        findInt(path, g_refs.cloudType[i]);
        std::snprintf(path, sizeof path, "sim/weather/cloud_base_msl_m[%d]", i);
        findFloat(path, g_refs.cloudBase[i]);
        std::snprintf(path, sizeof path, "sim/weather/cloud_tops_msl_m[%d]", i);
        findFloat(path, g_refs.cloudTop[i]);
    }
    findFloat("sim/weather/visibility_reported_m", g_refs.visibility);
    findFloat("sim/weather/rain_percent", g_refs.rain);
    findFloat("sim/weather/thunderstorm_percent", g_refs.thunderstorm);
    findFloat("sim/weather/barometer_sealevel_inhg", g_refs.pressure);
    findFloat("sim/weather/temperature_sealevel_c", g_refs.temperature);
    findFloat("sim/weather/dewpoi_sealevel_c", g_refs.dewpoint);
    findFloat("sim/weather/thermal_rate_ms", g_refs.thermalRate);
    findInt("sim/weather/use_real_weather_bool", g_refs.realWeather);
    findInt("sim/weather/download_real_weather", g_refs.downloadRealWeather);
    g_refs.aircraftLatitude = XPLMFindDataRef("sim/flightmodel/position/latitude");
    g_refs.aircraftLongitude = XPLMFindDataRef("sim/flightmodel/position/longitude");
    g_refs.aircraftAltitude = XPLMFindDataRef("sim/flightmodel/position/elevation");
    const bool coreRefs = g_refs.aircraftLatitude && g_refs.aircraftLongitude && g_refs.visibility.ref && g_refs.temperature.ref;
    if (!coreRefs) {
        XPLMDebugString("[WXPlane XP11] Required XP11 weather datarefs are missing; global weather output is disabled.\n");
        return false;
    }
    set(g_refs.realWeather, 0);
    set(g_refs.downloadRealWeather, 0);
    g_records.clear();
    g_active = true;
    XPLMDebugString("[WXPlane XP11] XP11 global weather mode active (three wind/cloud layers; nearest-record output).\n");
    return true;
}

void update() {
    if (!g_active || !g_refs.aircraftLatitude || !g_refs.aircraftLongitude) return;
    const double latitude = XPLMGetDatad(g_refs.aircraftLatitude);
    const double longitude = XPLMGetDatad(g_refs.aircraftLongitude);
    const double altitude = g_refs.aircraftAltitude ? XPLMGetDatad(g_refs.aircraftAltitude) : 0.0;
    if (!std::isfinite(latitude) || !std::isfinite(longitude) || !std::isfinite(altitude) || std::fabs(latitude) > 90.0 || std::fabs(longitude) > 180.0) return;
    apply(nearest(latitude, longitude, altitude));
}

void stop() {
    if (!g_active) return;
    g_records.clear();
    restore(g_refs.realWeather);
    restore(g_refs.downloadRealWeather);
    for (int i = 0; i < 3; ++i) {
        restore(g_refs.windAltitude[i]);
        restore(g_refs.windDirection[i]);
        restore(g_refs.windSpeed[i]);
        restore(g_refs.shearDirection[i]);
        restore(g_refs.shearSpeed[i]);
        restore(g_refs.turbulence[i]);
        restore(g_refs.cloudType[i]);
        restore(g_refs.cloudBase[i]);
        restore(g_refs.cloudTop[i]);
    }
    restore(g_refs.visibility);
    restore(g_refs.rain);
    restore(g_refs.thunderstorm);
    restore(g_refs.pressure);
    restore(g_refs.temperature);
    restore(g_refs.dewpoint);
    restore(g_refs.thermalRate);
    g_active = false;
}

}  // namespace wx11

void wx11BeginWeatherUpdate() {
    g_batch = true;
    g_pending.clear();
    g_pendingErase.clear();
}

void wx11EndWeatherUpdate(int isIncremental, int) {
    if (!isIncremental) g_records.clear();
    for (const Record& record : g_pendingErase) eraseKey(record);
    for (const Record& record : g_pending) upsert(record);
    g_pending.clear();
    g_pendingErase.clear();
    g_batch = false;
    wx11::update();
}

void wx11SetWeatherAtLocation(double latitude, double longitude, double groundAltitudeM, XPLMWeatherInfo_t* info) {
    if (!info || !std::isfinite(latitude) || !std::isfinite(longitude) || std::fabs(latitude) > 90.0 || std::fabs(longitude) > 180.0) return;
    addOrStage(makeLocation(latitude, longitude, groundAltitudeM, info));
}

void wx11SetWeatherAtAirport(const char* airportId, XPLMWeatherInfo_t* info) {
    if (!airportId || !*airportId || !info) return;
    float latitude = 0.0f, longitude = 0.0f;
    const XPLMNavRef airport = XPLMFindNavAid(nullptr, airportId, &latitude, &longitude, nullptr, xplm_Nav_Airport);
    if (!airport) return;
    float airportAltitudeM = 0.0f;
    XPLMGetNavAidInfo(airport, nullptr, nullptr, nullptr, &airportAltitudeM, nullptr, nullptr, nullptr, nullptr, nullptr);
    Record record = makeLocation(latitude, longitude, airportAltitudeM, info);
    record.airportId = airportId;
    addOrStage(record);
}

int wx11GetWeatherAtLocation(double latitude, double longitude, double altitudeM, XPLMWeatherInfo_t* outInfo) {
    if (!outInfo) return 0;
    const Record* record = nearest(latitude, longitude, altitudeM);
    if (!record) return 0;
    *outInfo = record->info;
    return 1;
}

void wx11EraseWeatherAtLocation(double latitude, double longitude) {
    eraseOrStage(makeLocation(latitude, longitude, 0.0, nullptr));
}

void wx11EraseWeatherAtAirport(const char* airportId) {
    if (!airportId || !*airportId) return;
    Record record;
    record.airportId = airportId;
    eraseOrStage(record);
}
