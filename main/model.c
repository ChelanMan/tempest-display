#include "model.h"
#include "cJSON.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#define FRESH_HUB 180          // seconds; after this the internet reading takes over
#define NEW -1
#define DAY 86400

static model_saved_t S;
static bool S_dirty;

/* ---------- small helpers ---------- */
static bool num(const cJSON *o, const char *k, double *v)
{
    const cJSON *i = cJSON_GetObjectItemCaseSensitive(o, k);
    if (!cJSON_IsNumber(i)) return false;
    *v = i->valuedouble;
    return true;
}
static double numor(const cJSON *o, const char *k, double d) { num(o, k, &d); return d; }
static const char *str(const cJSON *o, const char *k)
{
    const cJSON *i = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(i) ? i->valuestring : "";
}
static bool at(const cJSON *a, int i, double *v)
{
    const cJSON *e = cJSON_GetArrayItem(a, i);
    if (!cJSON_IsNumber(e)) return false;
    *v = e->valuedouble;
    return true;
}
static void copy(char *d, size_t n, const char *s) { strncpy(d, s, n - 1); d[n - 1] = 0; }

/* ---------- time and sky ---------- */
static int64_t days_from_civil(int y, int m, int d) // days since 1970-01-01
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static struct tm utc(int64_t t) { time_t x = t; struct tm r; gmtime_r(&x, &r); return r; }
static int nth_sunday(int y, int m, int n)
{
    int w = (days_from_civil(y, m, 1) + 4) % 7; // weekday of the 1st, 0 = Sunday
    return 1 + (7 - w) % 7 + 7 * (n - 1);
}
int model_tz(const char *tz, int32_t fallback, int64_t t)
{
    static const struct { const char *n; int h; bool dst; } Z[] = {
        {"America/New_York", -5, 1}, {"America/Detroit", -5, 1}, {"America/Chicago", -6, 1}, {"America/Denver", -7, 1}, {"America/Boise", -7, 1},
        {"America/Phoenix", -7, 0}, {"America/Los_Angeles", -8, 1}, {"America/Anchorage", -9, 1}, {"Pacific/Honolulu", -10, 0}};
    for (unsigned i = 0; i < sizeof Z / sizeof *Z; i++) {
        if (strcmp(tz, Z[i].n)) continue;
        int std = Z[i].h * 3600;
        if (!Z[i].dst) return std;
        int y = utc(t + std).tm_year + 1900;
        int64_t on = days_from_civil(y, 3, nth_sunday(y, 3, 2)) * DAY + 2 * 3600 - std;       // 2 am standard time
        int64_t off = days_from_civil(y, 11, nth_sunday(y, 11, 1)) * DAY + 1 * 3600 - std;    // 2 am daylight time
        return t >= on && t < off ? std + 3600 : std;
    }
    return fallback;
}
static double sun(double lat, double lon, int y, int m, int d, int sign) // NOAA's equations, good to about a minute
{
    const double R = M_PI / 180;
    double day0 = days_from_civil(y, m, d), t = day0 * DAY + 43200 - lon * 240; // local solar noon
    for (int k = 0; k < 3; k++) {
        double T = (t / DAY + 2440587.5 - 2451545) / 36525;
        double L = fmod(280.46646 + T * (36000.76983 + T * 0.0003032), 360), M = 357.52911 + T * (35999.05029 - 0.0001537 * T);
        double e = 0.016708634 - T * 0.000042037;
        double C = sin(M * R) * (1.914602 - T * 0.004817) + sin(2 * M * R) * 0.019993 + sin(3 * M * R) * 0.000289;
        double om = 125.04 - 1934.136 * T, lam = L + C - 0.00569 - 0.00478 * sin(om * R);
        double eps = 23 + (26 + (21.448 - T * 46.815) / 60) / 60 + 0.00256 * cos(om * R);
        double dec = asin(sin(eps * R) * sin(lam * R)), yy = tan(eps * R / 2) * tan(eps * R / 2);
        double eq = 4 / R * (yy * sin(2 * L * R) - 2 * e * sin(M * R) + 4 * e * yy * sin(M * R) * cos(2 * L * R) - yy * yy / 2 * sin(4 * L * R) - 1.25 * e * e * sin(2 * M * R));
        double h = (cos(90.833 * R) - sin(lat * R) * sin(dec)) / (cos(lat * R) * cos(dec));
        if (h < -1 || h > 1) return 0;
        t = day0 * DAY + 43200 - lon * 240 - eq * 60 + sign * acos(h) / R * 240;
    }
    return t;
}
double model_sunset(double la, double lo, int y, int m, int d) { return sun(la, lo, y, m, d, 1); }
double model_sunrise(double la, double lo, int y, int m, int d) { return sun(la, lo, y, m, d, -1); }
static float moon_phase(int64_t t) // 0 new, 0.5 full; includes the largest correction for the moon's uneven speed
{
    double d = t / 86400.0 + 2440587.5 - 2451545.0, R = M_PI / 180;
    double ms = (357.529 + 0.98560028 * d) * R, mm = (134.963 + 13.064993 * d) * R, el = 297.850 + 12.190749 * d;
    el += 6.289 * sin(mm) - 2.1 * sin(ms) + 1.274 * sin(2 * el * R - mm) + 0.658 * sin(2 * el * R) + 0.214 * sin(2 * mm) - 0.11 * sin(el * R);
    el = fmod(el, 360);
    return (el < 0 ? el + 360 : el) / 360;
}

/* ---------- readings ---------- */
typedef struct {
    int64_t t;
    float temp, feels, wind, gust, pressure, uv; // F, mph, inHg at sea level
    int dir;
    bool has_p;
} now_t;

static now_t hub, cloud;          // straight from the hub; from the internet
static int64_t rapid_t;
static float rapid_mph; static int rapid_dir;
static float gusts[10];           // one per minute, so gusts don't flick up and down
static int gust_i;
static int64_t gust_t;
static float station_mb;
static float hist[19]; static int hist_n; static int64_t hist_t; // station pressure every 10 min for 3 hours
static float rain_cloud, rain_since; static int64_t rain_day = NEW;
static float seen_hi, seen_lo; static int64_t seen_day = NEW;

static struct { int64_t start; int day, mon; sky_t sky; int pop, hi, lo; } daily[10];
static int ndaily;
static int64_t fc_t;
static int fc_trend;

static struct { int64_t t; float cloud, wind; } hours[72];
static int nhours;
static int64_t sky_t_;

static int offset(int64_t now) { return model_tz(S.tz, S.tz_off, now); }
static int64_t local_day(int64_t t) { int64_t l = t + offset(t); return (l >= 0 ? l : l - DAY + 1) / DAY; }

static float feels_like(float t, float rh, float mph) // the US weather service's wind chill and heat index
{
    if (t <= 50 && mph > 3) {
        float v = powf(mph, 0.16f);
        return fminf(t, 35.74f + 0.6215f * t - 35.75f * v + 0.4275f * t * v);
    }
    if (t < 80) return t;
    float s = 0.5f * (t + 61 + (t - 68) * 1.2f + rh * 0.094f);
    if ((s + t) / 2 < 80) return s;
    float h = -42.379f + 2.04901523f * t + 10.14333127f * rh - 0.22475541f * t * rh - 6.83783e-3f * t * t - 5.481717e-2f * rh * rh
            + 1.22874e-3f * t * t * rh + 8.5282e-4f * t * rh * rh - 1.99e-6f * t * t * rh * rh;
    if (rh < 13 && t <= 112) h -= (13 - rh) / 4 * sqrtf((17 - fabsf(t - 95)) / 17);
    if (rh > 85 && t <= 87) h += (rh - 85) / 10 * (87 - t) / 5;
    return h;
}
static void seen(int64_t t, float temp)
{
    int64_t d = local_day(t);
    if (d != seen_day) { seen_day = d; seen_hi = seen_lo = temp; }
    seen_hi = fmaxf(seen_hi, temp);
    seen_lo = fminf(seen_lo, temp);
}
static float sea_level(float mb) // inHg; the ratio comes from Tempest's own figures, the height is the fallback
{
    if (S.slp_ratio > 0.5f) return mb * S.slp_ratio * 0.0295300f;
    if (S.elev > -500 && S.elev != 0) {
        const float g = 9.80665f, Rd = 287.05f, L = 0.0065f, T0 = 288.15f, P0 = 1013.25f, k = Rd * L / g;
        return mb * powf(1 + powf(P0 / mb, k) * L * S.elev / T0, 1 / k) * 0.0295300f;
    }
    return 0;
}

/* ---------- lightning ---------- */
static bool al_open;
static float al_last_mi, al_near = 999;
static int64_t al_last;            // last strike close enough to matter
static void strike(int64_t t, float mi, int64_t now)
{
    if (t > now + 120 || t <= S.strike_at) return; // already counted, or a bad clock
    S.strike_at = t;
    S.strike_mi = mi;
    S_dirty = true;
    if (mi > MODEL_ALERT_MI || now - t > 600) return;
    bool new_storm = !al_last || t - al_last >= MODEL_QUIET_S;
    if (new_storm) al_near = 999;
    al_last = t;
    al_last_mi = mi;
    if (al_open || new_storm || mi <= al_near - 5) { al_open = true; al_near = fminf(al_near, mi); }
}
alert_t model_alert(int64_t now, float *mi, int *min_ago)
{
    *mi = al_last_mi;
    *min_ago = (int)((now - al_last) / 60);
    if (!al_open) return ALERT_NONE;
    if (now - al_last >= MODEL_QUIET_S) { al_open = false; return ALERT_CLOSE; }
    return ALERT_OPEN;
}
void model_alert_ok(void) { al_open = false; }

/* ---------- the hub's broadcasts ---------- */
int64_t model_udp_time(const char *json, int len)
{
    cJSON *j = cJSON_ParseWithLength(json, len);
    double t = 0;
    if (j && !num(j, "timestamp", &t)) {
        const cJSON *a = cJSON_GetObjectItem(j, "ob");
        if (!a) a = cJSON_GetArrayItem(cJSON_GetObjectItem(j, "obs"), 0);
        if (a) at(a, 0, &t);
    }
    cJSON_Delete(j);
    return t > 1.7e9 && t < 4e9 ? (int64_t)t : 0;
}
bool model_udp(const char *json, int len, int64_t now)
{
    cJSON *j = cJSON_ParseWithLength(json, len);
    if (!j) return false;
    const char *type = str(j, "type"), *sn = str(j, "serial_number");
    bool ok = false;
    double v[18];
    if (!strncmp(sn, "ST-", 3) && (!S.serial[0] || !strcmp(sn, S.serial))) {
        if (!strcmp(type, "rapid_wind")) {
            const cJSON *o = cJSON_GetObjectItem(j, "ob");
            if (at(o, 0, &v[0]) && at(o, 1, &v[1]) && fabs(now - v[0]) < 60) {
                rapid_t = now;
                rapid_mph = v[1] * 2.23694;
                if (at(o, 2, &v[2]) && rapid_mph >= 0.5f) rapid_dir = (int)v[2]; // no direction in still air
                ok = true;
            }
        } else if (!strcmp(type, "evt_strike")) {
            const cJSON *o = cJSON_GetObjectItem(j, "evt");
            if (at(o, 0, &v[0]) && at(o, 1, &v[1])) { strike(v[0], v[1] * 0.621371, now); ok = true; }
        } else if (!strcmp(type, "obs_st")) {
            const cJSON *o = cJSON_GetArrayItem(cJSON_GetObjectItem(j, "obs"), 0);
            bool has[18];
            for (int i = 0; i < 18; i++) has[i] = at(o, i, &v[i]);
            if (has[0] && has[7] && fabs(now - v[0]) < 900 && v[0] > hub.t) {
                hub.t = v[0];
                hub.temp = v[7] * 1.8 + 32;
                if (has[2]) hub.wind = v[2] * 2.23694;
                if (has[4] && hub.wind >= 0.5f) hub.dir = v[4];
                if (has[3]) {
                    if (hub.t - gust_t > 600) memset(gusts, 0, sizeof gusts);
                    gust_t = hub.t;
                    gusts[gust_i++ % 10] = v[3] * 2.23694;
                    hub.gust = 0;
                    for (int i = 0; i < 10; i++) hub.gust = fmaxf(hub.gust, gusts[i]);
                }
                hub.feels = feels_like(hub.temp, has[8] ? v[8] : 50, hub.wind);
                if (has[10]) hub.uv = v[10];
                if (has[6] && v[6] > 500) {
                    station_mb = v[6];
                    hub.pressure = sea_level(station_mb);
                    hub.has_p = hub.pressure > 0;
                    if (hub.t - hist_t >= 600) {
                        if (hub.t - hist_t > 1800) hist_n = 0; // a gap: start over
                        if (hist_n == 19) memmove(hist, hist + 1, 18 * sizeof *hist), hist_n--;
                        hist[hist_n++] = station_mb;
                        hist_t = hub.t;
                    }
                }
                int64_t d = local_day(hub.t);
                if (d != rain_day) { rain_day = d; rain_cloud = rain_since = 0; }
                if (has[12]) rain_since += v[12] / 25.4;
                seen(hub.t, hub.temp);
                // Each strike is announced once and never repeated. This report counts them, so it catches one that got lost.
                if (has[14] && has[15] && v[15] >= 1 && v[14] >= 0) {
                    double span = has[17] && v[17] >= 1 ? v[17] * 60 : 60;
                    if (S.strike_at <= v[0] - span) strike(v[0], v[14] * 0.621371, now);
                }
                ok = true;
            }
        }
    }
    cJSON_Delete(j);
    return ok;
}

/* ---------- internet ---------- */
int model_stations(const char *json, int32_t wanted)
{
    cJSON *j = cJSON_Parse(json);
    int id = 0;
    const cJSON *s, *d;
    cJSON_ArrayForEach(s, cJSON_GetObjectItem(j, "stations")) {
        int sid = (int)numor(s, "station_id", 0);
        if (!sid || (wanted && sid != wanted)) continue;
        const char *serial = "";
        double agl = 0;
        cJSON_ArrayForEach(d, cJSON_GetObjectItem(s, "devices"))
            if (!strcmp(str(d, "device_type"), "ST") && *str(d, "serial_number")) { // a replaced device stays listed without one
                serial = str(d, "serial_number");
                agl = numor(cJSON_GetObjectItem(d, "device_meta"), "agl", 0);
            }
        if (!*serial && !wanted) continue;
        id = sid;
        if (S.station != sid) { // another station: its own height, history and readings
            model_saved_t none = {0};
            model_init(&none);
        }
        S.station = sid;
        copy(S.serial, sizeof S.serial, serial);
        S.lat = numor(s, "latitude", 0);
        S.lon = numor(s, "longitude", 0);
        S.elev = numor(cJSON_GetObjectItem(s, "station_meta"), "elevation", 0) + agl;
        copy(S.tz, sizeof S.tz, str(s, "timezone"));
        S.tz_off = numor(s, "timezone_offset_minutes", 0) * 60;
        S_dirty = true;
        break;
    }
    cJSON_Delete(j);
    return id;
}
int model_station_list(const char *json, model_station_t *out, int max)
{
    cJSON *j = cJSON_Parse(json);
    int n = 0;
    const cJSON *s, *d;
    cJSON_ArrayForEach(s, cJSON_GetObjectItem(j, "stations")) {
        bool works = false;
        cJSON_ArrayForEach(d, cJSON_GetObjectItem(s, "devices")) works |= !strcmp(str(d, "device_type"), "ST") && *str(d, "serial_number");
        int id = (int)numor(s, "station_id", 0);
        if (!works || !id || n >= max) continue;
        memset(&out[n], 0, sizeof out[n]);
        out[n].id = id;
        const char *name = *str(s, "name") ? str(s, "name") : str(s, "public_name"); // what the owner calls it, if anything
        if (*name) copy(out[n].name, sizeof out[n].name, name);
        else snprintf(out[n].name, sizeof out[n].name, "Station %d", id);
        n++;
    }
    cJSON_Delete(j);
    return n;
}
static sky_t sky_of(const char *i)
{
    if (strstr(i, "thunder")) return SKY_STORM;
    if (strstr(i, "snow") || strstr(i, "sleet")) return SKY_SNOW;
    if (strstr(i, "rain")) return SKY_RAIN;
    if (strstr(i, "fog")) return SKY_FOG;
    if (strstr(i, "wind")) return SKY_WIND;
    if (strstr(i, "partly")) return SKY_PARTLY;
    if (strstr(i, "clear")) return SKY_SUN;
    return SKY_CLOUD;
}
bool model_forecast(const char *json, int64_t now)
{
    cJSON *j = cJSON_Parse(json);
    const cJSON *cc = cJSON_GetObjectItem(j, "current_conditions"), *d;
    const cJSON *days = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "forecast"), "daily");
    double v, w = 0;
    if (!cJSON_IsArray(days) || !cJSON_GetArraySize(days)) { cJSON_Delete(j); return false; }

    if (*str(j, "timezone")) {
        int32_t off = numor(j, "timezone_offset_minutes", S.tz_off / 60) * 60;
        if (strcmp(S.tz, str(j, "timezone")) || off != S.tz_off) { copy(S.tz, sizeof S.tz, str(j, "timezone")); S.tz_off = off; S_dirty = true; }
    }
    ndaily = 0;
    cJSON_ArrayForEach(d, days) {
        if (ndaily == 10) break;
        if (!num(d, "air_temp_high", &v) || !num(d, "air_temp_low", &w)) continue;
        int64_t st = numor(d, "day_start_local", 0);
        struct tm t = utc(st + offset(st));
        daily[ndaily].start = st;
        daily[ndaily].day = numor(d, "day_num", t.tm_mday);
        daily[ndaily].mon = numor(d, "month_num", t.tm_mon + 1);
        daily[ndaily].hi = lround(v);
        daily[ndaily].lo = lround(w);
        daily[ndaily].sky = sky_of(str(d, "icon"));
        daily[ndaily].pop = numor(d, "precip_probability", 0);
        ndaily++;
    }
    const char *tr = str(cc, "pressure_trend");
    fc_trend = strstr(tr, "ris") ? 1 : strstr(tr, "fall") ? -1 : 0;

    if (num(cc, "air_temperature", &v)) {
        cloud.t = numor(cc, "time", now);
        cloud.temp = v;
        cloud.feels = numor(cc, "feels_like", v);
        cloud.wind = numor(cc, "wind_avg", 0);
        cloud.gust = numor(cc, "wind_gust", 0);
        cloud.dir = numor(cc, "wind_direction", 0);
        cloud.uv = numor(cc, "uv", 0);
        cloud.has_p = num(cc, "sea_level_pressure", &w);
        if (cloud.has_p) cloud.pressure = w;
        if (now - cloud.t < 3600) seen(cloud.t, cloud.temp);
        if (cloud.has_p && num(cc, "station_pressure", &v) && v > 10) {
            float r = w / v;
            if (r > 0.9f && r < 1.6f && fabsf(r - S.slp_ratio) > 0.0005f) { S.slp_ratio = r; S_dirty = true; }
        }
        if (num(cc, "precip_accum_local_day", &v) && local_day(cloud.t) == local_day(now)) {
            rain_day = local_day(now);
            rain_cloud = v;
            rain_since = 0;
        }
    }
    if (num(cc, "lightning_strike_last_epoch", &v) && num(cc, "lightning_strike_last_distance", &w)) strike(v, w, now);
    fc_t = now;
    cJSON_Delete(j);
    return true;
}
bool model_sky(const char *json, int64_t now)
{
    cJSON *j = cJSON_Parse(json);
    const cJSON *h = cJSON_GetObjectItem(j, "hourly");
    const cJSON *t = cJSON_GetObjectItem(h, "time"), *c = cJSON_GetObjectItem(h, "cloud_cover"), *w = cJSON_GetObjectItem(h, "wind_speed_10m");
    int n = 0;
    double a, b, d;
    for (int i = 0; i < cJSON_GetArraySize(t) && n < 72; i++)
        if (at(t, i, &a) && at(c, i, &b) && at(w, i, &d)) { hours[n].t = a; hours[n].cloud = b; hours[n++].wind = d; }
    if (n) { nhours = n; sky_t_ = now; }
    cJSON_Delete(j);
    return n > 0;
}

/* ---------- what the screens show ---------- */
void model_view(wx_t *w, int64_t now)
{
    memset(w, 0, sizeof *w);
    w->strike_min = -1;
    if (now < 1700000000) return; // no clock yet
    int off = offset(now);
    struct tm t = utc(now + off);
    int64_t today = local_day(now);
    int y = t.tm_year + 1900, mo = t.tm_mon + 1;
    w->has_time = S.tz[0] || S.tz_off;
    w->wday = t.tm_wday; w->mon = mo; w->mday = t.tm_mday; w->hour = t.tm_hour; w->min = t.tm_min;

    const now_t *n = &hub;
    if (!hub.t || (now - hub.t > FRESH_HUB && cloud.t > hub.t)) n = &cloud;
    if (n->t) {
        w->has_now = true;
        int age = (int)((now - n->t) / 60);
        w->stale_min = age >= (n == &cloud ? 15 : 5) ? age : 0;
        w->temp = n->temp; w->feels = n->feels; w->wind = n->wind; w->gust = n->gust; w->wind_dir = n->dir; w->uv = n->uv;
        if (n == &hub && now - rapid_t < 20) { w->wind = rapid_mph; w->wind_dir = rapid_dir; }
        w->gust = fmaxf(w->gust, w->wind);
        w->has_pressure = n->has_p;
        w->pressure = n->pressure;
        if (n == &hub && !n->has_p && cloud.has_p) { w->has_pressure = true; w->pressure = cloud.pressure; }
    }
    if (fc_t && now - fc_t < 7200) w->trend = fc_trend;
    else if (hist_n >= 10) { // no internet: 1 millibar over the last hours, the usual definition of a trend
        float d = hist[hist_n - 1] - hist[0];
        w->trend = d >= 1 ? 1 : d <= -1 ? -1 : 0;
    }
    if (rain_day == today) w->rain = rain_cloud + rain_since;
    if (S.strike_at && now >= S.strike_at - 120) { w->strike_min = now > S.strike_at ? (now - S.strike_at) / 60 : 0; w->strike_mi = S.strike_mi; }

    int k = -1;
    for (int i = 0; i < ndaily; i++) if (daily[i].day == t.tm_mday && daily[i].mon == mo) k = i;
    if (seen_day == today) { w->hi = seen_hi; w->lo = seen_lo; } else { w->hi = w->lo = w->temp; }
    if (k >= 0) { w->hi = fmaxf(w->hi, daily[k].hi); w->lo = fminf(w->lo, daily[k].lo); }
    w->has_fc = k >= 0 && ndaily - k > 5;
    if (w->has_fc)
        for (int i = 0; i < 5; i++)
            w->day[i] = (wx_day_t){(t.tm_wday + 1 + i) % 7, daily[k + 1 + i].sky, daily[k + 1 + i].pop, daily[k + 1 + i].hi, daily[k + 1 + i].lo};
    int fh = fc_t ? (int)((now - fc_t) / 3600) : 0;
    w->fc_stale_h = fh >= 3 ? fh : 0;

    w->moon = roundf(moon_phase(now) * 200) / 200;
    if (S.lat || S.lon) {
        double set = model_sunset(S.lat, S.lon, y, mo, t.tm_mday), rise = model_sunrise(S.lat, S.lon, y, mo, t.tm_mday);
        if (set) {
            struct tm q = utc((int64_t)set + off + 30);
            w->has_sunset = true;
            w->set_hour = q.tm_hour; w->set_min = q.tm_min;
            // "tonight" is the dark hours still ahead: before dawn that is what's left of last night
            double a = now < rise ? now - 1800 : fmax(now - 1800, set + 3600), b = now < rise ? rise : fmax(set + 6 * 3600, now + 1800), c = 0, v = 0;
            int m = 0;
            for (int i = 0; i < nhours; i++) if (hours[i].t >= a && hours[i].t <= b) { c += hours[i].cloud; v += hours[i].wind; m++; }
            w->has_night = m > 0 && now - sky_t_ < DAY;
            if (w->has_night) { w->night_cloud = lround(c / m); w->night_wind = roundf(v / m); }
        }
    }
}
int model_local_min(int64_t now, int *day)
{
    if (now < 1700000000 || !(S.tz[0] || S.tz_off)) return -1;
    struct tm t = utc(now + offset(now));
    if (day) *day = t.tm_mday;
    return t.tm_hour * 60 + t.tm_min;
}
float model_night(int64_t now)
{
    if (now < 1700000000 || (!S.lat && !S.lon)) return -1;
    struct tm t = utc(now + offset(now));
    double set = model_sunset(S.lat, S.lon, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday), rise = model_sunrise(S.lat, S.lon, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    if (!set || !rise) return 0;
    if (now < rise) return fmin(1, (rise - now) / 1800);
    if (now > set) return fmin(1, (now - set) / 1800);
    return 0;
}
int model_live_age(int64_t now) { int64_t t = rapid_t > hub.t ? rapid_t : hub.t; return t ? (int)(now - t) : -1; }
int model_fc_age(int64_t now) { return fc_t ? (int)(now - fc_t) : -1; }

void model_init(const model_saved_t *s)
{
    memset(&hub, 0, sizeof hub); memset(&cloud, 0, sizeof cloud); memset(gusts, 0, sizeof gusts);
    rapid_t = gust_t = hist_t = fc_t = sky_t_ = al_last = 0;
    gust_i = hist_n = ndaily = nhours = fc_trend = 0;
    rain_day = seen_day = NEW; rain_cloud = rain_since = station_mb = 0;
    al_open = S_dirty = false; al_near = 999;
    if (s) S = *s; else memset(&S, 0, sizeof S);
    S.tz[sizeof S.tz - 1] = S.serial[sizeof S.serial - 1] = 0;
}
bool model_saved(model_saved_t *o) { *o = S; bool d = S_dirty; S_dirty = false; return d; }
const model_saved_t *model_peek(void) { return &S; }
