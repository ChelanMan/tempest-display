#include "wx.h"
static const wx_t SAMPLES[] = {
    {.has_time = 1, .has_now = 1, .has_fc = 1, .has_night = 1, .has_pressure = 1, .has_sunset = 1, .wday = 0, .mon = 12, .mday = 27, .hour = 14, .min = 45, .temp = 34, .feels = 28, .hi = 38, .lo = 26,
     .wind = 12, .gust = 21, .wind_dir = 315, .pressure = 29.92f, .trend = 1, .uv = 1, .rain = 0.08f,
     .strike_min = 3 * 1440 + 90, .strike_mi = 6,
     .day = {{1, SKY_CLOUD, 10, 36, 27}, {2, SKY_SNOW, 70, 33, 24}, {3, SKY_SUN, 0, 31, 18}, {4, SKY_SUN, 0, 35, 21}, {5, SKY_RAIN, 40, 41, 30}},
     .night_cloud = 10, .night_wind = 4, .moon = 0.62f, .set_hour = 17, .set_min = 14},
    {.has_time = 1, .has_now = 1, .has_fc = 1, .has_night = 1, .has_pressure = 1, .has_sunset = 1, .wday = 3, .mon = 7, .mday = 22, .hour = 16, .min = 10, .temp = 104, .feels = 101, .hi = 106, .lo = 71,
     .wind = 8, .gust = 14, .wind_dir = 225, .pressure = 29.71f, .trend = -1, .uv = 9, .rain = 0,
     .strike_min = 12, .strike_mi = 6,
     .day = {{4, SKY_STORM, 30, 102, 70}, {5, SKY_PARTLY, 10, 98, 66}, {6, SKY_SUN, 0, 101, 68}, {0, SKY_SUN, 0, 103, 70}, {1, SKY_WIND, 5, 96, 64}},
     .night_cloud = 45, .night_wind = 9, .moon = 0.08f, .set_hour = 21, .set_min = 17},
    {.has_time = 1, .has_now = 1, .has_fc = 1, .has_night = 1, .has_pressure = 1, .has_sunset = 1, .wday = 4, .mon = 1, .mday = 14, .hour = 7, .min = 5, .temp = -12, .feels = -27, .hi = 3, .lo = -15,
     .wind = 24, .gust = 38, .wind_dir = 0, .pressure = 30.61f, .trend = 0, .uv = 0, .rain = 0,
     .strike_min = 143 * 1440, .strike_mi = 6,
     .day = {{5, SKY_FOG, 10, 5, -10}, {6, SKY_CLOUD, 10, 12, -4}, {0, SKY_SNOW, 80, 19, 8}, {1, SKY_SNOW, 60, 24, 12}, {2, SKY_PARTLY, 10, 27, 10}},
     .night_cloud = 85, .night_wind = 18, .moon = 0.98f, .set_hour = 17, .set_min = 32},
};
