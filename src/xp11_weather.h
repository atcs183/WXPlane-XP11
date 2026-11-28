// C++17, X-Plane 11 plugin, XPLM303, CachyOS/Proton-compatible weather API boundary.
#pragma once

#include "XPLMDefs.h"

#define XPLM_NUM_WIND_LAYERS 13
#define XPLM_NUM_CLOUD_LAYERS 3
#define XPLM_NUM_TEMPERATURE_LAYERS 13
#define XPLM_WIND_UNDEFINED_LAYER -1

typedef struct {
    float alt_msl;
    float speed;
    float direction;
    float gust_speed;
    float shear;
    float turbulence;
} XPLMWeatherInfoWinds_t;

typedef struct {
    float cloud_type;
    float coverage;
    float alt_top;
    float alt_base;
} XPLMWeatherInfoClouds_t;

typedef struct {
    int structSize;
    float temperature_alt;
    float dewpoint_alt;
    float pressure_alt;
    float precip_rate_alt;
    float wind_dir_alt;
    float wind_spd_alt;
    float turbulence_alt;
    float wave_height;
    float wave_length;
    int wave_dir;
    float wave_speed;
    float visibility;
    float precip_rate;
    float thermal_climb;
    float pressure_sl;
    XPLMWeatherInfoWinds_t wind_layers[XPLM_NUM_WIND_LAYERS];
    XPLMWeatherInfoClouds_t cloud_layers[XPLM_NUM_CLOUD_LAYERS];
    float temp_layers[XPLM_NUM_TEMPERATURE_LAYERS];
    float dewp_layers[XPLM_NUM_TEMPERATURE_LAYERS];
    float troposphere_alt;
    float troposphere_temp;
    float age;
    float radius_nm;
    float max_altitude_msl_ft;
} XPLMWeatherInfo_t;

void wx11BeginWeatherUpdate(void);
void wx11EndWeatherUpdate(int isIncremental, int updateImmediately);
void wx11SetWeatherAtLocation(double latitude, double longitude, double groundAltitudeM, XPLMWeatherInfo_t* info);
void wx11SetWeatherAtAirport(const char* airportId, XPLMWeatherInfo_t* info);
int wx11GetWeatherAtLocation(double latitude, double longitude, double altitudeM, XPLMWeatherInfo_t* outInfo);
void wx11EraseWeatherAtLocation(double latitude, double longitude);
void wx11EraseWeatherAtAirport(const char* airportId);

namespace wx11 {
bool start();
void update();
void stop();
}

#define XPLMBeginWeatherUpdate wx11BeginWeatherUpdate
#define XPLMEndWeatherUpdate wx11EndWeatherUpdate
#define XPLMSetWeatherAtLocation wx11SetWeatherAtLocation
#define XPLMSetWeatherAtAirport wx11SetWeatherAtAirport
#define XPLMGetWeatherAtLocation wx11GetWeatherAtLocation
#define XPLMEraseWeatherAtLocation wx11EraseWeatherAtLocation
#define XPLMEraseWeatherAtAirport wx11EraseWeatherAtAirport
