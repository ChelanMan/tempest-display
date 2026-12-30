// Weather data model and the plain-language wording built from it.
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum { SKY_SUN, SKY_PARTLY, SKY_CLOUD, SKY_RAIN, SKY_SNOW, SKY_STORM, SKY_FOG, SKY_WIND } sky_t;

typedef struct { int wday; sky_t sky; int pop, hi, lo; } wx_day_t; // wday 0 = Sunday, pop = chance of rain/snow %

typedef struct {
    bool has_time, has_now, has_fc, has_night, has_pressure, has_sunset;
    int stale_min;                        // 0 = live, else minutes since the last reading
    int fc_stale_h;                       // 0 = fresh, else hours since the last forecast
    int wday, mon, mday, hour, min;       // local time, mon 1..12
    float temp, feels, hi, lo;            // F
    float wind, gust; int wind_dir;       // mph, degrees the wind comes FROM
    float pressure; int trend;            // inHg at sea level; -1 falling, 0 steady, 1 rising
    float uv, rain;                       // index; inches today
    int strike_min; float strike_mi;      // minutes since last strike, -1 = none on record
    wx_day_t day[5];                      // starting tomorrow
    int night_cloud; float night_wind;    // % and mph after dark
    float moon;                           // 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter
    int set_hour, set_min;                // sunset
} wx_t;

void wx_date(const wx_t *w, char *b, size_t n);
void wx_clock(int h, int m, char *b, size_t n);
const char *wx_compass(int deg);
const char *wx_trend(const wx_t *w);
const char *wx_uv(float uv);
void wx_ago(int min, char *num, size_t n, const char **suffix);
const char *wx_sky(const wx_day_t *d, char *b, size_t n);
const char *wx_wday3(int wday);
void wx_headline(const wx_t *w, char *b, size_t n);
void wx_tonight(const wx_t *w, const char **title, const char **sub);
const char *wx_moon(float phase);
void wx_age(int min, char *b, size_t n);  // "12 min", "3 hours", "2 days"
