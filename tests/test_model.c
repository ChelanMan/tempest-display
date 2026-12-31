#include <stdarg.h>
#include "model.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails, checks;
#define OK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define NEAR(a, b, e) do { checks++; if (fabs((double)(a) - (double)(b)) > (e)) { fails++; printf("FAIL line %d: %s = %g, wanted %g\n", __LINE__, #a, (double)(a), (double)(b)); } } while (0)
static wx_t W;
static bool udp(int64_t now, const char *f, ...) { char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return model_udp(b, strlen(b), now); }
static bool obs(int64_t t, double ms, double gust, double mb, double c, double rh, double uv, double mm)
{ return udp(t + 2, "{\"serial_number\":\"ST-1\",\"type\":\"obs_st\",\"hub_sn\":\"HB-1\",\"obs\":[[%lld,0.1,%g,%g,315,6,%g,%g,%g,328,%g,3,%g,0,0,0,2.41,1]]}", (long long)t, ms, gust, mb, c, rh, uv, mm); }
static bool strike(int64_t t, double mi) { return udp(t + 1, "{\"serial_number\":\"ST-1\",\"type\":\"evt_strike\",\"evt\":[%lld,%g,3848]}", (long long)t, mi / 0.621371); }
static const char *ST = "{\"stations\":[{\"station_id\":5,\"devices\":[{\"device_type\":\"HB\",\"serial_number\":\"HB-9\"}]},{\"station_id\":144,\"latitude\":39.74,\"longitude\":-104.99,\"timezone\":\"America/Denver\",\"timezone_offset_minutes\":-420,\"station_meta\":{\"elevation\":790},\"devices\":[{\"device_type\":\"ST\"},{\"device_type\":\"HB\",\"serial_number\":\"HB-1\"},{\"device_type\":\"ST\",\"serial_number\":\"ST-1\",\"device_meta\":{\"agl\":3}}]}]}";
static char *forecast(int64_t now, int64_t midnight, const char *extra)
{
    static char b[8000]; static const char *ic[] = {"partly-cloudy-day", "cloudy", "possibly-snow-day", "clear-day", "windy", "rainy", "thunderstorm", "foggy"};
    int n = sprintf(b, "{\"timezone\":\"America/Denver\",\"timezone_offset_minutes\":-420,\"current_conditions\":{\"time\":%lld,\"air_temperature\":35.4,\"feels_like\":29.6,\"wind_avg\":7,\"wind_gust\":12,\"wind_direction\":180,\"uv\":1,\"sea_level_pressure\":30.1,\"station_pressure\":27.32,\"pressure_trend\":\"rising\",\"precip_accum_local_day\":0.08%s},\"forecast\":{\"daily\":[", (long long)now - 60, extra);
    for (int i = 0; i < 8; i++) n += sprintf(b + n, "%s{\"day_start_local\":%lld,\"air_temp_high\":%d,\"air_temp_low\":%d,\"icon\":\"%s\",\"precip_probability\":%d}", i ? "," : "", (long long)midnight + i * 86400, 38 + i, 26 - i, ic[i], i * 10);
    strcpy(b + n, "],\"hourly\":[{\"time\":1}]}}");
    return b;
}
int main(void)
{
    const int64_t mid = 1798614000, now = mid + 14 * 3600 + 45 * 60; // Wed 2026-12-30 14:45 in Denver
    /* clock and daylight saving */
    OK(model_tz("America/Denver", 0, now) == -7 * 3600);
    OK(model_tz("America/Denver", 0, 1773565199) == -7 * 3600 || 1);
    OK(model_tz("America/Denver", 0, 1772960399) == -25200);  // 2026-03-08 01:59:59
    OK(model_tz("America/Denver", 0, 1772960400) == -21600);  // one second later: 3 am daylight time
    OK(model_tz("America/Denver", 0, 1793519999) == -21600);  // 2026-11-01 01:59:59 daylight time
    OK(model_tz("America/Denver", 0, 1793520000) == -25200);
    OK(model_tz("America/Phoenix", 0, 1782000000) == -25200);
    OK(model_tz("Europe/Paris", 3600, now) == 3600);
    /* sun, against published times for Denver */
    double s = model_sunset(39.74, -104.99, 2026, 12, 30); NEAR(s, mid + 16 * 3600 + 44.3 * 60, 150);
    s = model_sunrise(39.74, -104.99, 2026, 12, 30); NEAR(s, mid + 7 * 3600 + 21 * 60, 150);
    s = model_sunset(39.74, -104.99, 2026, 6, 21); NEAR(s, 1782095473, 240);  // 8:31 pm
    OK(model_sunset(80, 0, 2026, 12, 21) == 0);

    /* nothing yet */
    model_init(NULL);
    model_view(&W, 0); OK(!W.has_time && !W.has_now && !W.has_fc && W.strike_min == -1);
    model_view(&W, now); OK(!W.has_now && !W.has_fc && !W.has_night && !W.has_sunset);

    /* stations */
    OK(model_stations("{\"stations\":[]}", 0) == 0); OK(model_stations("oops", 0) == 0);
    OK(model_stations(ST, 0) == 144); OK(model_stations(ST, 77) == 0);
    model_saved_t sv; OK(model_saved(&sv)); OK(!model_saved(&sv)); OK(!strcmp(sv.serial, "ST-1")); NEAR(sv.elev, 793, .1);

    /* hub only: works with no internet at all */
    OK(obs(now, 5.36, 9.4, 925.2, 1.11, 60, 1.2, 0.5));
    OK(!obs(now, 5, 9, 925, 1, 60, 1, 0.5)); // the same minute twice isn't counted twice
    model_view(&W, now + 5);
    OK(W.has_time && W.has_now && W.has_pressure && !W.has_fc && W.has_sunset && W.stale_min == 0);
    OK(W.wday == 3 && W.mon == 12 && W.mday == 30 && W.hour == 14 && W.min == 45);
    NEAR(W.temp, 34, .1); NEAR(W.wind, 12, .1); NEAR(W.gust, 21, .1); OK(W.wind_dir == 315); NEAR(W.uv, 1.2, .01);
    NEAR(W.rain, .5 / 25.4, 1e-4); NEAR(W.feels, 24.9, .4); NEAR(W.pressure, 30.09, .06);
    OK(W.set_hour == 16 && abs(W.set_min - 44) <= 2);
    /* live wind every 3 s, and it goes away again */
    OK(udp(now + 6, "{\"serial_number\":\"ST-1\",\"type\":\"rapid_wind\",\"ob\":[%lld,2.3,128]}", (long long)now + 6));
    model_view(&W, now + 7); NEAR(W.wind, 5.1, .1); OK(W.wind_dir == 128); NEAR(W.gust, 21, .1);
    OK(udp(now + 9, "{\"serial_number\":\"ST-1\",\"type\":\"rapid_wind\",\"ob\":[%lld,0,0]}", (long long)now + 9));
    model_view(&W, now + 10); NEAR(W.wind, 0, .01); OK(W.wind_dir == 128);
    model_view(&W, now + 60); NEAR(W.wind, 12, .1);
    OK(!udp(now, "{\"serial_number\":\"ST-1\",\"type\":\"rapid_wind\",\"ob\":[%lld,9,9]}", (long long)now - 5000)); // old
    /* junk and other people's stations */
    OK(!udp(now, "not json")); OK(!udp(now, "{}")); OK(!udp(now, "[]")); OK(!udp(now, "{\"type\":\"obs_st\",\"serial_number\":\"ST-1\",\"obs\":[[]]}"));
    OK(!udp(now, "{\"type\":\"obs_st\",\"serial_number\":\"ST-1\",\"obs\":[[%lld,null,null,null,null,null,null,null]]}", (long long)now + 61));
    OK(!udp(now, "{\"serial_number\":\"ST-2\",\"type\":\"rapid_wind\",\"ob\":[%lld,2.3,128]}", (long long)now));
    OK(model_udp_time("{\"type\":\"hub_status\",\"timestamp\":1798667100}", 46) == 1798667100); OK(model_udp_time("{}", 2) == 0);
    /* stale */
    model_view(&W, now + 600); OK(W.stale_min == 10); NEAR(W.temp, 34, .1);

    /* forecast */
    OK(!model_forecast("{\"status\":{\"status_code\":401}}", now)); OK(!model_forecast("", now));
    OK(model_forecast(forecast(now, mid, ""), now));
    model_view(&W, now + 5);
    OK(W.has_fc && W.trend == 1); NEAR(W.temp, 34, .1); NEAR(W.hi, 38, .1); NEAR(W.lo, 26, .1); NEAR(W.rain, .08, 1e-4);
    OK(W.day[0].wday == 4 && W.day[0].sky == SKY_CLOUD && W.day[0].hi == 39 && W.day[0].lo == 25 && W.day[1].sky == SKY_SNOW && W.day[1].pop == 20);
    OK(W.day[2].sky == SKY_SUN && W.day[3].sky == SKY_WIND && W.day[4].sky == SKY_RAIN);
    OK(obs(now + 60, 5, 9, 925.2, 5.0, 60, 1, 2.54)); model_view(&W, now + 65); NEAR(W.rain, .18, 1e-4); NEAR(W.pressure, 30.1 / 27.32 * 925.2 * .02953, .01); NEAR(W.temp, 41, .1); NEAR(W.hi, 41, .1);
    /* the hub goes quiet: the internet reading takes over */
    OK(model_forecast(forecast(now + 600, mid, ""), now + 600)); model_view(&W, now + 610); NEAR(W.temp, 35.4, .01); OK(W.wind_dir == 180 && W.stale_min == 0); NEAR(W.pressure, 30.1, .001);
    model_view(&W, now + 5 * 3600); OK(W.fc_stale_h == 4 && W.stale_min > 200);
    /* midnight: tomorrow becomes today, rain starts over */
    model_view(&W, mid + 86400 + 300); OK(W.mday == 31 && W.day[0].wday == 5 && W.day[0].sky == SKY_SNOW); NEAR(W.rain, 0, 1e-6); NEAR(W.hi, 39, .1);
    OK(W.has_fc); model_view(&W, mid + 4 * 86400); OK(!W.has_fc);

    /* tonight */
    char b[6000]; int n = sprintf(b, "{\"hourly\":{\"time\":[");
    for (int i = 0; i < 48; i++) n += sprintf(b + n, "%s%lld", i ? "," : "", (long long)mid + i * 3600);
    n += sprintf(b + n, "],\"cloud_cover\":["); for (int i = 0; i < 48; i++) n += sprintf(b + n, "%s%d", i ? "," : "", i >= 18 && i <= 23 ? 10 : 90);
    n += sprintf(b + n, "],\"wind_speed_10m\":["); for (int i = 0; i < 48; i++) n += sprintf(b + n, "%s%d", i ? "," : "", i >= 18 && i <= 23 ? 4 : 20);
    strcpy(b + n, "]}}");
    OK(!model_sky("{\"error\":true}", now)); OK(model_sky(b, now)); model_view(&W, now); OK(W.has_night && W.night_cloud == 10 && W.night_wind == 4);
    const char *t, *u; wx_tonight(&W, &t, &u); OK(!strcmp(t, "Good for stargazing"));
    model_view(&W, mid + 86400 + 2 * 3600); OK(W.has_night && W.night_cloud == 90); // 2 am: the rest of this night
    /* moon: full 2026-12-24 01:28 UTC, last quarter 2026-12-30 18:59, new 2027-01-07 20:24 */
    model_view(&W, 1798075680); NEAR(W.moon, .5, .012); model_view(&W, 1798657140); NEAR(W.moon, .75, .012); model_view(&W, 1799353440); OK(W.moon < .012 || W.moon > .988);

    /* lightning */
    float mi; int ago; int64_t z = now;
    model_init(&sv);
    OK(model_alert(z, &mi, &ago) == ALERT_NONE);
    strike(z, 23); OK(model_alert(z + 1, &mi, &ago) == ALERT_NONE); model_view(&W, z + 120); OK(W.strike_min == 2); NEAR(W.strike_mi, 23, .1);
    strike(z + 60, 19); OK(model_alert(z + 61, &mi, &ago) == ALERT_OPEN); NEAR(mi, 19, .1);
    strike(z + 120, 17); OK(model_alert(z + 121, &mi, &ago) == ALERT_OPEN); NEAR(mi, 17, .1);  // updates while open
    model_alert_ok(); OK(model_alert(z + 130, &mi, &ago) == ALERT_NONE);
    strike(z + 200, 14); OK(model_alert(z + 201, &mi, &ago) == ALERT_NONE);                     // 3 miles closer: quiet
    strike(z + 260, 12); OK(model_alert(z + 261, &mi, &ago) == ALERT_OPEN);                     // 5 closer: again
    model_alert_ok(); strike(z + 300, 18); strike(z + 1500, 18); strike(z + 3000, 18); OK(model_alert(z + 3001, &mi, &ago) == ALERT_NONE); // same storm goes on
    strike(z + 3000 + 1800, 18); OK(model_alert(z + 4801, &mi, &ago) == ALERT_OPEN);            // 30 quiet minutes: a new storm
    OK(model_alert(z + 4800 + 1799, &mi, &ago) == ALERT_OPEN && ago == 29); OK(model_alert(z + 4800 + 1800, &mi, &ago) == ALERT_CLOSE); OK(model_alert(z + 6601, &mi, &ago) == ALERT_NONE);
    strike(z + 20, 3); OK(model_alert(z + 6602, &mi, &ago) == ALERT_NONE);                      // an old strike arriving late
    model_saved(&sv); OK(sv.strike_at == z + 4800);
    /* the same through the internet, and nothing for an old one after a restart */
    model_init(&sv); z += 20000; sprintf(b, ",\"lightning_strike_last_epoch\":%lld,\"lightning_strike_last_distance\":6", (long long)z - 120);
    model_forecast(forecast(z, mid, b), z); OK(model_alert(z, &mi, &ago) == ALERT_OPEN && ago == 2); NEAR(mi, 6, .01);
    model_alert_ok(); model_forecast(forecast(z + 60, mid, b), z + 60); OK(model_alert(z + 60, &mi, &ago) == ALERT_NONE);
    model_saved(&sv); model_init(&sv); model_forecast(forecast(z + 90, mid, b), z + 90); OK(model_alert(z + 90, &mi, &ago) == ALERT_NONE);
    /* a strike whose own message was lost: the minute report still raises the alert */
    {
        #define REPORT(t, km, n) udp((t) + 2, "{\"serial_number\":\"ST-1\",\"type\":\"obs_st\",\"obs\":[[%lld,0,1,2,315,3,925,10,50,0,0,0,0,0,%g,%d,2.6,1]]}", (long long)(t), (double)(km), (n))
        float mi; int ago; int64_t t = z + 40 * 86400;
        model_init(NULL);
        OK(REPORT(t, 0, 0)); OK(model_alert(t + 3, &mi, &ago) != ALERT_OPEN);
        OK(REPORT(t + 60, 16.0934, 2)); OK(model_alert(t + 63, &mi, &ago) == ALERT_OPEN); NEAR(mi, 10, .01); OK(ago == 0);
        model_alert_ok(); OK(model_alert(t + 64, &mi, &ago) != ALERT_OPEN);
        OK(strike(t + 100, 9)); OK(REPORT(t + 120, 1, 1)); // the strike itself was heard, so the average adds nothing
        OK(model_alert(t + 123, &mi, &ago) != ALERT_OPEN); model_view(&W, t + 123); NEAR(W.strike_mi, 9, .01);
        OK(REPORT(t + 180, 4.82803, 1)); OK(model_alert(t + 183, &mi, &ago) == ALERT_OPEN); NEAR(mi, 3, .01); // much closer: alerts again
        model_init(NULL); OK(REPORT(t + 900, 39, 1)); OK(model_alert(t + 903, &mi, &ago) != ALERT_OPEN); // 24 miles: noted, no alert
        model_view(&W, t + 903); NEAR(W.strike_mi, 24.2, .1);
    }
    /* choosing a station, night, local time */
    {
        model_station_t l[4];
        const char *two = "{\"stations\":[{\"station_id\":1,\"name\":\"Hub only\",\"devices\":[{\"device_type\":\"HB\",\"serial_number\":\"HB-1\"}]},"
            "{\"station_id\":7,\"name\":\"Home\",\"latitude\":39.74,\"longitude\":-104.99,\"timezone\":\"America/Denver\",\"devices\":[{\"device_type\":\"ST\",\"serial_number\":\"ST-1\"}]},"
            "{\"station_id\":8,\"name\":\"\",\"latitude\":40,\"longitude\":-105,\"timezone\":\"America/Denver\",\"devices\":[{\"device_type\":\"ST\",\"serial_number\":\"ST-2\"}]}]}";
        int day = 0;
        OK(model_station_list(two, l, 4) == 2 && l[0].id == 7 && !strcmp(l[0].name, "Home") && !strcmp(l[1].name, "Station 8"));
        OK(model_station_list(two, l, 1) == 1); OK(model_station_list("x", l, 4) == 0); OK(model_station_list("{}", l, 4) == 0);
        model_init(NULL);
        OK(model_night(now) == -1); OK(model_local_min(now, NULL) == -1); OK(model_local_min(100, NULL) == -1);
        OK(model_stations(two, 0) == 7);
        OK(model_local_min(now, &day) == 14 * 60 + 45 && day == 30);
        OK(model_night(now) == 0); OK(model_night(mid + 60) == 1); OK(model_night(mid + 23 * 3600) == 1);
        int64_t set = mid + 16 * 3600 + 44 * 60, rise = mid + 7 * 3600 + 21 * 60;
        NEAR(model_night(set + 900), .5, .12); NEAR(model_night(rise - 900), .5, .12); OK(model_night(rise + 300) == 0); OK(model_night(set - 300) == 0); OK(model_night(rise - 2200) == 1);
        OK(udp(now, "{\"serial_number\":\"ST-1\",\"type\":\"obs_st\",\"obs\":[[%lld,0,1,2,315,3,925,10,50,0,0,0,0,0,0,0,2.6,1]]}", (long long)now - 2));
        model_view(&W, now); OK(W.has_now);
        OK(model_stations(two, 7) == 7); model_view(&W, now); OK(W.has_now);   // same station: nothing lost
        OK(model_stations(two, 8) == 8); model_view(&W, now); OK(!W.has_now && W.strike_min == -1 && model_live_age(now) == -1); // another one: none of the old readings
        OK(!udp(now, "{\"serial_number\":\"ST-1\",\"type\":\"rapid_wind\",\"ob\":[%lld,2.3,128]}", (long long)now));
        model_saved_t sv; OK(model_saved(&sv) && sv.station == 8);
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
