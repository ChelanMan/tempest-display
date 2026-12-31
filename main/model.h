// Everything the display knows about the weather. Pure logic: no hardware, no network, tested on a computer.
#pragma once
#include "wx.h"
#include <stdbool.h>
#include <stdint.h>

#define MODEL_ALERT_MI 20    // lightning alert distance
#define MODEL_QUIET_S 1800   // an alert closes, and a new storm begins, after this long without a strike

typedef struct {             // kept across restarts
    float lat, lon, slp_ratio, elev; // slp_ratio: sea-level pressure / station pressure
    int32_t tz_off;          // seconds east of UTC, from the forecast service
    char tz[40];
    int32_t station;
    char serial[20];         // the station's own sensor, so a neighbour's or second station is ignored
    int64_t strike_at;
    float strike_mi;
} model_saved_t;

void model_init(const model_saved_t *saved);     // NULL for a new display
bool model_saved(model_saved_t *out);            // true if it changed since the last call
const model_saved_t *model_peek(void);
bool model_udp(const char *json, int len, int64_t now);              // one broadcast from the hub; true if understood
int64_t model_udp_time(const char *json, int len);                   // the hub's clock, 0 if none
int  model_stations(const char *json, int32_t wanted);               // station ID, or 0 if none found
typedef struct { int32_t id; char name[32]; } model_station_t;
int  model_station_list(const char *json, model_station_t *out, int max); // the account's working stations
bool model_forecast(const char *json, int64_t now);
bool model_sky(const char *json, int64_t now);
void model_view(wx_t *w, int64_t now);
int  model_live_age(int64_t now);                // seconds since the last reading straight from the hub, -1 if never
int  model_fc_age(int64_t now);

typedef enum { ALERT_NONE, ALERT_OPEN, ALERT_CLOSE } alert_t;
alert_t model_alert(int64_t now, float *mi, int *min_ago);           // what the alert screen should do now
void model_alert_ok(void);                                           // OK was tapped

int  model_tz(const char *tz, int32_t fallback, int64_t t);          // UTC offset in seconds, with US daylight saving
int  model_local_min(int64_t now, int *day);     // minutes since local midnight, -1 if the time or zone isn't known yet
float model_night(int64_t now);                  // 0 in daylight, 1 at night, between them for 30 minutes at each end; -1 unknown
double model_sunset(double lat, double lon, int y, int m, int d);    // UTC epoch, 0 if the sun doesn't set
double model_sunrise(double lat, double lon, int y, int m, int d);
