#include "wx.h"
#include <math.h>
#include <stdio.h>

static const char *DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void wx_date(const wx_t *w, char *b, size_t n) { snprintf(b, n, "%s, %s %d", DAYS[w->wday % 7], MON[(w->mon + 11) % 12], w->mday); }
void wx_clock(int h, int m, char *b, size_t n) { snprintf(b, n, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM"); }
const char *wx_wday3(int d)
{
    static const char *S[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    return S[d % 7];
}
const char *wx_compass(int deg)
{
    static const char *P[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return P[((deg % 360 + 360) % 360 * 2 + 45) / 90 % 8];
}
const char *wx_trend(const wx_t *w) { return w->trend > 0 ? "Pressure rising" : w->trend < 0 ? "Pressure falling" : "Pressure steady"; }
const char *wx_uv(float uv)
{
    int u = lroundf(uv); // EPA scale
    return u <= 2 ? "Low" : u <= 5 ? "Moderate" : u <= 7 ? "High" : u <= 10 ? "Very high" : "Extreme";
}
void wx_ago(int m, char *b, size_t n, const char **suffix)
{
    *suffix = "ago";
    if (m < 0) { snprintf(b, n, "None"); *suffix = "yet"; }
    else if (m < 1) { snprintf(b, n, "Now"); *suffix = ""; }
    else if (m < 60) snprintf(b, n, "%d min", m);
    else if (m < 48 * 60) { int h = m / 60; snprintf(b, n, "%d hr", h); }
    else snprintf(b, n, "%d days", m / 1440);
}
const char *wx_sky(const wx_day_t *d, char *b, size_t n)
{
    switch (d->sky) {
    case SKY_SUN: return "Sunny";
    case SKY_PARTLY: return "Some sun";
    case SKY_CLOUD: return "Cloudy";
    case SKY_FOG: return "Fog";
    case SKY_WIND: return "Windy";
    case SKY_RAIN: snprintf(b, n, "Rain %d%%", d->pop); return b;
    case SKY_SNOW: snprintf(b, n, "Snow %d%%", d->pop); return b;
    default: snprintf(b, n, "Storm %d%%", d->pop); return b;
    }
}
void wx_headline(const wx_t *w, char *b, size_t n)
{
    if (!w->has_fc) { snprintf(b, n, "No forecast yet"); return; }
    // The first wet day wins, likely ones before possible ones; then extremes; then "dry".
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 5; i++) {
            const wx_day_t *d = &w->day[i];
            if (d->sky != SKY_RAIN && d->sky != SKY_SNOW && d->sky != SKY_STORM) continue;
            const char *when = i ? DAYS[d->wday % 7] : "tomorrow";
            bool s = d->sky == SKY_SNOW, t = d->sky == SKY_STORM;
            if (!pass && d->pop >= 50) { snprintf(b, n, "%s likely %s", s ? "Snow" : t ? "Storms" : "Rain", when); return; }
            if (pass && d->pop >= 20) { snprintf(b, n, "Chance of %s %s", s ? "snow" : t ? "storms" : "rain", when); return; }
        }
    int hot = 0, cold = 0;
    for (int i = 1; i < 5; i++) {
        if (w->day[i].hi > w->day[hot].hi) hot = i;
        if (w->day[i].lo < w->day[cold].lo) cold = i;
    }
    if (w->day[hot].hi >= 100) snprintf(b, n, "%d° %s", w->day[hot].hi, hot ? DAYS[w->day[hot].wday % 7] : "tomorrow");
    else if (w->day[cold].lo <= 10) snprintf(b, n, "Down to %d° %s", w->day[cold].lo, cold ? DAYS[w->day[cold].wday % 7] : "tomorrow");
    else snprintf(b, n, "Dry through %s", DAYS[w->day[4].wday % 7]);
}
void wx_tonight(const wx_t *w, const char **t, const char **s)
{
    bool windy = w->night_wind > 12;
    if (!w->has_night) { *t = "No sky forecast yet"; *s = "It needs the internet"; return; }
    if (w->night_cloud <= 25 && !windy) { *t = "Good for stargazing"; *s = "Clear and calm after dark"; }
    else if (w->night_cloud <= 25) { *t = "Fair for stargazing"; *s = "Clear, but windy"; }
    else if (w->night_cloud <= 55) { *t = "Fair for stargazing"; *s = windy ? "Some clouds and wind" : "Some clouds after dark"; }
    else { *t = "Not a stargazing night"; *s = "Too cloudy"; }
}
const char *wx_moon(float p)
{
    float lit = (1 - cosf(2 * (float)M_PI * p)) / 2;
    return lit < 0.03f ? "New moon" : lit < 0.35f ? "Crescent" : lit < 0.65f ? "Half moon" : lit < 0.97f ? "Mostly full" : "Full moon";
}

void wx_age(int m, char *b, size_t n)
{
    if (m < 60) snprintf(b, n, "%d min", m);
    else if (m < 48 * 60) snprintf(b, n, "%d hour%s", m / 60, m < 120 ? "" : "s");
    else snprintf(b, n, "%d days", m / 1440);
}
