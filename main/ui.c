#include "ui.h"
#include "icons.h"
#include "lvgl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FONTS(X) X(b600_32) X(b600_35) X(b600_38) X(b600_40) X(b600_42) X(b600_48) X(b600_50) X(b700_38) X(b700_55) X(b700_60) \
    X(b700_75) X(b700_78) X(b700_95) X(b700_105) X(b700_140) X(b700_188) X(b700_250) X(b700_270) X(b700_362)
#define X(f) LV_FONT_DECLARE(f)
FONTS(X)
#undef X

// Colors as designed, for a normal screen. C_AMBER and C_CARD are matched by eye in Settings.
enum { C_BG = 0x000000, C_CARD = 0x1B222B, C_LINE = 0x8FA0B3, C_WHITE = 0xFFFFFF, C_SOFT = 0xD5DDE6, C_AMBER = 0xFFC04A, C_BLUE = 0x6DB7FF, C_DARKMOON = 0x465261, C_PALEMOON = 0xF4F1E6 };

static ui_prefs_t P = UI_PREFS_DEFAULT;
static wx_t W;
static ui_net_t N;
static const char *g_version = "";
static lv_obj_t *s_main, *s_night, *s_fore, *s_alert, *s_set, *s_match, *s_setup, *s_nets, *s_keys, *s_stat;

/* ---------- color ----------
   This panel's light output follows the signal almost directly (50% gray gives about 49% light; a normal
   screen gives 22%), and its white is short of red. So a designed color is first turned into light, and
   that is what gets sent. Measured from photos of the panel, 2026-12-30. */
typedef struct { uint8_t r, g, b; } rgb_t;
static const uint8_t WHITE[5][2] = {{100, 100}, {82, 86}, {68, 74}, {58, 58}, {50, 44}}; // green, blue in % of red
static const uint8_t AMBER[5][2] = {{50, 5}, {43, 5}, {36, 5}, {31, 4}, {26, 3}};
static const rgb_t TILE[5] = {{0, 4, 8}, {8, 4, 8}, {8, 8, 8}, {8, 8, 16}, {16, 16, 24}}; // the panel's darkest steps

static float light(int v) { float x = v / 255.0f; return x <= 0.04045f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f); }
static lv_color_t white_mix(uint32_t c, int w)
{
    return lv_color_make(lroundf(light(c >> 16) * 255), lroundf(light(c >> 8 & 255) * 2.55f * WHITE[w][0]), lroundf(light(c & 255) * 2.55f * WHITE[w][1]));
}
static lv_color_t amber(int i) { return lv_color_make(255, AMBER[i][0] * 255 / 100, AMBER[i][1] * 255 / 100); }
static lv_color_t tile_color(int i) { return lv_color_make(TILE[i].r, TILE[i].g, TILE[i].b); }
static lv_color_t col(uint32_t c) { return c == C_AMBER ? amber(P.amber) : c == C_CARD ? tile_color(P.tile) : white_mix(c, P.white); }

// Text placed by its baseline, the way the approved mockups measure it.
static void base(lv_obj_t *l, int y)
{
    const lv_font_t *f = lv_obj_get_style_text_font(l, 0);
    lv_obj_set_y(l, y - (f->line_height - f->base_line));
}
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, const char *s)
{
    lv_obj_t *l = lv_label_create(p);
    lv_label_set_text(l, s);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, col(c), 0);
    lv_obj_set_x(l, x);
    base(l, y);
    return l;
}
static int width(const char *s, const lv_font_t *f)
{
    lv_point_t z;
    lv_text_get_size(&z, s, f, 0, 0, LV_COORD_MAX, 0);
    return z.x;
}
static void font(lv_obj_t *l, const lv_font_t *f, int y) { lv_obj_set_style_text_font(l, f, 0); base(l, y); }
static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, uint32_t c, int r)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, col(c), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, r, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
static lv_obj_t *icon(lv_obj_t *p, const lv_image_dsc_t *d, uint32_t c, int x, int y)
{
    lv_obj_t *i = lv_image_create(p);
    lv_image_set_src(i, d);
    lv_image_set_antialias(i, true);
    lv_obj_set_pos(i, x, y);
    lv_obj_set_style_image_recolor(i, col(c), 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    return i;
}
static lv_obj_t *button(lv_obj_t *p, const char *s, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = box(p, x, y, w, h, C_BG, 15);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 12);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_border_color(b, col(C_LINE), 0);
    lv_obj_set_style_bg_color(b, col(C_DARKMOON), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)arg);
    lv_obj_t *l = txt(b, &b600_35, C_WHITE, 0, 0, s);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, 3); // capitals look centered this way
    return b;
}
static lv_obj_t *screen(uint32_t c)
{
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_remove_style_all(s);
    lv_obj_set_style_bg_color(s, col(c), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}
static void go_cb(lv_event_t *e) { lv_screen_load(*(lv_obj_t **)lv_event_get_user_data(e)); }
static void nav(lv_obj_t *p, const char *s, int x, int w, lv_obj_t **to) { button(p, s, x, 25, w, 65, go_cb, (intptr_t)to); }

/* ---------- main ---------- */
static lv_obj_t *m_date, *m_clock, *m_temp, *m_deg, *m_feels, *m_hilo, *m_needle, *m_wind, *m_gust;
static lv_obj_t *m_now, *m_press, *m_arrow, *m_trend, *m_uv, *m_uvw, *m_uvl, *m_ago, *m_agow, *m_rain, *m_in;

#define DIAL 105
static uint8_t needle_px[DIAL * DIAL];
static lv_image_dsc_t needle_dsc;
static float side(float ax, float ay, float bx, float by, float x, float y) { return (bx - ax) * (y - ay) - (by - ay) * (x - ax); }
static void draw_needle(int deg) // drawn at each angle with smooth edges; rotating a picture left them rough
{
    float a = deg * (float)M_PI / 180, c = cosf(a), n = sinf(a), k = 84.0f / DIAL;
    for (int y = 0; y < DIAL; y++)
        for (int x = 0; x < DIAL; x++) {
            int in = 0;
            for (int i = 0; i < 16; i++) {
                float dx = (x + (i % 4 + 0.5f) / 4) * k - 42, dy = (y + (i / 4 + 0.5f) / 4) * k - 42;
                float u = fabsf(dx * c + dy * n), v = dy * c - dx * n; // back to "pointing up"; the arrow is symmetric
                in += side(0, -28, 16, 20, u, v) >= 0 && side(0, 10, 16, 20, u, v) <= 0;
            }
            needle_px[y * DIAL + x] = in * 255 / 16;
        }
    needle_dsc = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = DIAL, .h = DIAL, .stride = DIAL}, .data_size = sizeof needle_px, .data = needle_px};
}

static void build_main(void)
{
    lv_obj_t *s = s_main = screen(C_BG);
    m_clock = txt(s, &b700_55, C_WHITE, 30, 79, "");
    m_date = txt(s, &b600_40, C_WHITE, 0, 74, "");
    lv_obj_t *tap[] = {m_clock, m_date}; // tap either for settings
    for (int i = 0; i < 2; i++) {
        lv_obj_add_flag(tap[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(tap[i], i ? 12 : 24); // the date is close to a button
        lv_obj_add_event_cb(tap[i], go_cb, LV_EVENT_CLICKED, &s_set);
    }
    nav(s, "Forecast", 642, 176, &s_fore);
    nav(s, "Tonight", 836, 158, &s_night);

    m_now = txt(s, &b600_40, C_WHITE, 30, 146, "");
    lv_obj_add_flag(m_now, LV_OBJ_FLAG_CLICKABLE); // tap a problem to see the details
    lv_obj_set_ext_click_area(m_now, 14);
    lv_obj_add_event_cb(m_now, go_cb, LV_EVENT_CLICKED, &s_set);
    m_temp = txt(s, &b700_362, C_AMBER, 30, 450, "");
    lv_obj_set_style_text_letter_space(m_temp, -5, 0);
    m_deg = txt(s, &b700_188, C_AMBER, 0, 318, "°");
    m_feels = txt(s, &b600_50, C_WHITE, 30, 511, "");
    m_hilo = txt(s, &b600_42, C_WHITE, 30, 566, "");

    box(s, 510, 110, 484, 143, C_CARD, 18);
    icon(s, &ic_dial, C_LINE, 532, 129);
    draw_needle((W.wind_dir + 180) % 360);
    m_needle = icon(s, &needle_dsc, C_WHITE, 532, 129);
    m_wind = txt(s, &b700_60, C_WHITE, 659, 186, "");
    m_gust = txt(s, &b600_32, C_SOFT, 659, 231, "");

    box(s, 510, 268, 255, 143, C_CARD, 18);
    m_press = txt(s, &b700_60, C_WHITE, 528, 342, "");
    m_arrow = icon(s, &ic_up, C_AMBER, 0, 300);
    m_trend = txt(s, &b600_32, C_SOFT, 528, 389, "");
    box(s, 780, 268, 214, 143, C_CARD, 18);
    m_uv = txt(s, &b700_60, C_WHITE, 798, 342, "");
    m_uvw = txt(s, &b700_38, C_WHITE, 0, 342, "");
    m_uvl = txt(s, &b600_32, C_SOFT, 798, 389, "");

    box(s, 510, 427, 255, 143, C_CARD, 18);
    m_ago = txt(s, &b700_60, C_WHITE, 528, 500, "");
    m_agow = txt(s, &b700_38, C_WHITE, 0, 500, "");
    txt(s, &b600_32, C_SOFT, 528, 547, "Last lightning");
    box(s, 780, 427, 214, 143, C_CARD, 18);
    m_rain = txt(s, &b700_60, C_WHITE, 798, 500, "");
    m_in = txt(s, &b700_38, C_WHITE, 0, 500, "in");
    txt(s, &b600_32, C_SOFT, 798, 547, "Rain today");
}
// big value with a small word after it, on one baseline
static void pair(lv_obj_t *big, lv_obj_t *small, const char *v, const char *u)
{
    lv_label_set_text(big, v);
    lv_label_set_text(small, u);
    lv_obj_set_x(small, lv_obj_get_style_x(big, 0) + width(v, &b700_60) + 9);
}
static void show_now(void) // the line above the temperature says how far to trust it
{
    char a[16], b[64];
    bool bad = true;
    wx_age(W.stale_min, a, sizeof a);
    if (W.has_now && !W.stale_min) { snprintf(b, sizeof b, "Outside now"); bad = false; }
    else if (N.mode == NET_OFFLINE || N.mode == NET_CONNECTING) {
        if (W.has_now) snprintf(b, sizeof b, "No Wi-Fi, from %s ago", a);
        else snprintf(b, sizeof b, N.mode == NET_OFFLINE ? "No Wi-Fi" : "Connecting to Wi-Fi");
    }
    else if (W.has_now) snprintf(b, sizeof b, "From %s ago", a);
    else snprintf(b, sizeof b, "Waiting for the station");
    lv_label_set_text(m_now, b);
    lv_obj_set_style_text_color(m_now, col(bad ? C_AMBER : C_WHITE), 0);
}
static void show_main(void)
{
    char b[48];
    const char *u;
    show_now();
    if (W.has_time) wx_clock(W.hour, W.min, b, sizeof b); else snprintf(b, sizeof b, "Settings"); // always something to tap
    lv_label_set_text(m_clock, b);
    if (W.has_time) wx_date(&W, b, sizeof b); else b[0] = 0;
    lv_label_set_text(m_date, b);
    lv_obj_set_x(m_date, 617 - width(b, &b600_40));

    if (W.has_now) snprintf(b, sizeof b, "%ld", lroundf(W.temp)); else snprintf(b, sizeof b, "--");
    bool big = width(b, &b700_362) <= 385;
    font(m_temp, big ? &b700_362 : &b700_270, big ? 450 : 418);
    lv_label_set_text(m_temp, b);
    font(m_deg, big ? &b700_188 : &b700_140, 318);
    if (W.has_now) lv_obj_remove_flag(m_deg, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(m_deg, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_x(m_deg, 30 + width(b, big ? &b700_362 : &b700_270) - 5 * (int)strlen(b));
    if (W.has_now) {
        lv_label_set_text_fmt(m_feels, "Feels like %d°", (int)lroundf(W.feels));
        lv_label_set_text_fmt(m_hilo, "High %d°  Low %d°", (int)lroundf(W.hi), (int)lroundf(W.lo));
    } else {
        lv_label_set_text(m_feels, "");
        lv_label_set_text(m_hilo, "");
    }

    static int drawn = -1;
    if (drawn != W.wind_dir) { // points where the wind is going
        drawn = W.wind_dir;
        draw_needle((W.wind_dir + 180) % 360);
        lv_obj_invalidate(m_needle);
    }
    bool calm = W.wind < 0.5f;
    if (!W.has_now) { lv_label_set_text(m_wind, "--"); lv_obj_add_flag(m_needle, LV_OBJ_FLAG_HIDDEN); }
    else if (calm) { lv_label_set_text(m_wind, "Calm"); lv_obj_add_flag(m_needle, LV_OBJ_FLAG_HIDDEN); }
    else { lv_label_set_text_fmt(m_wind, "%d mph", (int)lroundf(W.wind)); lv_obj_remove_flag(m_needle, LV_OBJ_FLAG_HIDDEN); }
    if (!W.has_now) lv_label_set_text(m_gust, "Wind");
    else if (calm) lv_label_set_text_fmt(m_gust, "Gusts %d", (int)lroundf(W.gust));
    else lv_label_set_text_fmt(m_gust, "%s wind, gusts %d", wx_compass(W.wind_dir), (int)lroundf(W.gust));

    if (W.has_pressure) { snprintf(b, sizeof b, "%.2f", W.pressure); lv_obj_remove_flag(m_arrow, LV_OBJ_FLAG_HIDDEN); }
    else { snprintf(b, sizeof b, "--"); lv_obj_add_flag(m_arrow, LV_OBJ_FLAG_HIDDEN); }
    lv_label_set_text(m_press, b);
    lv_obj_set_x(m_arrow, 528 + width(b, &b700_60) + 10);
    lv_image_set_rotation(m_arrow, W.trend > 0 ? 0 : W.trend < 0 ? 1800 : 900);
    lv_label_set_text(m_trend, W.has_pressure ? wx_trend(&W) : "Pressure");

    if (W.has_now) snprintf(b, sizeof b, "%ld", lroundf(W.uv)); else snprintf(b, sizeof b, "--");
    u = W.has_now ? wx_uv(W.uv) : "";
    bool fits = width(b, &b700_60) + 9 + width(u, &b700_38) <= 180;
    pair(m_uv, m_uvw, b, fits ? u : "");
    if (fits) lv_label_set_text(m_uvl, "UV index");
    else lv_label_set_text_fmt(m_uvl, "UV %c%s", u[0] | 32, u + 1); // "UV very high"

    wx_ago(W.strike_min, b, sizeof b, &u);
    if (width(b, &b700_60) + 9 + width(u, &b700_38) > 222) u = ""; // "143 days"
    pair(m_ago, m_agow, b, u);
    snprintf(b, sizeof b, "%.2f", W.rain);
    if (!W.has_now) snprintf(b, sizeof b, "--");
    pair(m_rain, m_in, b, W.has_now ? "in" : "");
}

/* ---------- tonight ---------- */
static lv_obj_t *n_title, *n_sub, *n_cloud, *n_wind, *n_moon, *n_moonimg, *n_set;
#define MOON 85
static uint8_t moon_px[MOON * MOON];
static lv_image_dsc_t moon_dsc;

static void draw_moon(float phase) // lit part of the disc as seen from the northern hemisphere
{
    float c = cosf(2 * (float)M_PI * phase), R = MOON * 31 / 68.0f, m = (MOON - 1) / 2.0f;
    bool wax = phase < 0.5f;
    for (int y = 0; y < MOON; y++)
        for (int x = 0; x < MOON; x++) {
            int n = 0;
            for (int k = 0; k < 16; k++) {
                float dx = x - m + (k % 4 - 1.5f) / 4, dy = y - m + (k / 4 - 1.5f) / 4, q = R * R - dy * dy;
                if (q <= 0 || dx * dx > q) continue;
                n += (wax ? dx : -dx) > sqrtf(q) * c;
            }
            moon_px[y * MOON + x] = n * 255 / 16;
        }
    moon_dsc = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = MOON, .h = MOON, .stride = MOON}, .data_size = sizeof moon_px, .data = moon_px};
}
static lv_obj_t *tile(lv_obj_t *s, int x, int y, const char *name)
{
    box(s, x, y, 474, 129, C_CARD, 18);
    txt(s, &b600_32, C_SOFT, x + 25, y + 45, name);
    return txt(s, &b700_60, C_WHITE, x + 25, y + 108, "");
}
static void build_night(void)
{
    lv_obj_t *s = s_night = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Tonight");
    nav(s, "Back", 861, 133, &s_main);
    n_title = txt(s, &b700_95, C_AMBER, 30, 200, "");
    n_sub = txt(s, &b600_42, C_WHITE, 30, 265, "");
    n_cloud = tile(s, 30, 296, "Cloud cover");
    n_wind = tile(s, 520, 296, "Wind");
    n_moon = tile(s, 30, 441, "Moon");
    n_set = tile(s, 520, 441, "Sunset");
    int r = MOON * 62 / 68;
    box(s, 395 + (MOON - r) / 2, 463 + (MOON - r) / 2, r, r, C_DARKMOON, r / 2);
    draw_moon(W.moon); // show_night() redraws it when it changes
    n_moonimg = icon(s, &moon_dsc, C_PALEMOON, 395, 463);
}
static void show_night(void)
{
    const char *t, *u;
    char b[16];
    wx_tonight(&W, &t, &u);
    lv_label_set_text(n_title, t);
    lv_label_set_text(n_sub, u);
    if (W.has_night) {
        lv_label_set_text_fmt(n_cloud, "%d%%", W.night_cloud);
        lv_label_set_text_fmt(n_wind, "%d mph", (int)lroundf(W.night_wind));
    } else { lv_label_set_text(n_cloud, "--"); lv_label_set_text(n_wind, "--"); }
    lv_label_set_text(n_moon, W.has_time ? wx_moon(W.moon) : "--");
    if (W.has_sunset) wx_clock(W.set_hour, W.set_min, b, sizeof b); else snprintf(b, sizeof b, "--");
    lv_label_set_text(n_set, b);
    static float drawn = -1;
    if (drawn != W.moon) { drawn = W.moon; draw_moon(W.moon); lv_obj_invalidate(n_moonimg); }
}

/* ---------- forecast ---------- */
static lv_obj_t *f_head, *f_trend, *f_age;
static struct { lv_obj_t *name, *sky, *hi, *lo, *ic[2]; } f_day[5];

static lv_obj_t *mid(lv_obj_t *p, const lv_font_t *f, uint32_t c, int y)
{
    lv_obj_t *l = txt(p, f, c, 0, y, "");
    lv_obj_set_width(l, 181);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}
static void build_fore(void)
{
    lv_obj_t *s = s_fore = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Next 5 days");
    f_age = txt(s, &b600_35, C_AMBER, 240, 74, "");
    nav(s, "Back", 861, 133, &s_main);
    f_head = txt(s, &b700_75, C_AMBER, 30, 177, "");
    f_trend = txt(s, &b600_38, C_SOFT, 0, 177, "");
    for (int i = 0; i < 5; i++) {
        lv_obj_t *c = box(s, 30 + (i * 1958 + 5) / 10, 205, 181, 365, C_CARD, 18);
        f_day[i].name = mid(c, &b600_42, C_WHITE, 58);
        for (int k = 0; k < 2; k++) f_day[i].ic[k] = icon(c, &ic_cloud, C_SOFT, 40, 77);
        f_day[i].sky = mid(c, &b600_35, C_WHITE, 203);
        f_day[i].hi = mid(c, &b700_78, C_WHITE, 288);
        f_day[i].lo = mid(c, &b600_38, C_SOFT, 341);
    }
}
static void show_fore(void)
{
    static const struct { const lv_image_dsc_t *a, *b; uint32_t ca, cb; } IC[] = {
        [SKY_SUN] = {&ic_sun, NULL, C_AMBER}, [SKY_PARTLY] = {&ic_psun, &ic_pcloud, C_AMBER, C_SOFT}, [SKY_CLOUD] = {&ic_cloud, NULL, C_SOFT},
        [SKY_RAIN] = {&ic_cloud, &ic_rain, C_SOFT, C_BLUE}, [SKY_SNOW] = {&ic_cloud, &ic_snow, C_SOFT, C_WHITE},
        [SKY_STORM] = {&ic_cloud, &ic_storm, C_SOFT, C_AMBER}, [SKY_FOG] = {&ic_cloud, &ic_fog, C_SOFT, C_LINE}, [SKY_WIND] = {&ic_wind, NULL, C_SOFT}};
    char b[48];
    const char *tr = W.has_pressure ? wx_trend(&W) : "";
    lv_label_set_text(f_trend, tr);
    int tw = width(tr, &b600_38);
    if (W.fc_stale_h && W.fc_stale_h < 48) lv_label_set_text_fmt(f_age, "Updated %d hours ago", W.fc_stale_h);
    else if (W.fc_stale_h) lv_label_set_text_fmt(f_age, "Updated %d days ago", W.fc_stale_h / 24);
    else lv_label_set_text(f_age, "");
    lv_obj_set_x(f_trend, 994 - tw);
    wx_headline(&W, b, sizeof b);
    font(f_head, width(b, &b700_75) > 934 - tw ? &b700_60 : &b700_75, 177);
    lv_label_set_text(f_head, b);
    for (int i = 0; i < 5; i++) {
        const wx_day_t *d = &W.day[i];
        if (!W.has_fc) {
            lv_label_set_text(f_day[i].name, "--");
            lv_label_set_text(f_day[i].sky, "");
            lv_label_set_text(f_day[i].hi, "");
            lv_label_set_text(f_day[i].lo, "");
            for (int k = 0; k < 2; k++) lv_obj_add_flag(f_day[i].ic[k], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_label_set_text(f_day[i].name, wx_wday3(d->wday));
        lv_label_set_text(f_day[i].sky, wx_sky(d, b, sizeof b));
        lv_label_set_text_fmt(f_day[i].hi, "%d°", d->hi);
        lv_label_set_text_fmt(f_day[i].lo, "Low %d°", d->lo);
        const lv_image_dsc_t *im[2] = {IC[d->sky].a, IC[d->sky].b};
        uint32_t c[2] = {IC[d->sky].ca, IC[d->sky].cb};
        for (int k = 0; k < 2; k++) {
            if (!im[k]) { lv_obj_add_flag(f_day[i].ic[k], LV_OBJ_FLAG_HIDDEN); continue; }
            lv_obj_remove_flag(f_day[i].ic[k], LV_OBJ_FLAG_HIDDEN);
            lv_image_set_src(f_day[i].ic[k], im[k]);
            lv_obj_set_style_image_recolor(f_day[i].ic[k], col(c[k]), 0);
        }
    }
}

/* ---------- lightning alert ---------- */
static lv_obj_t *a_mi, *a_word, *a_last;
static void ok_cb(lv_event_t *e) { (void)e; hal_alert_ok(); lv_screen_load(s_main); }
static void build_alert(void)
{
    lv_obj_t *s = s_alert = screen(C_AMBER);
    txt(s, &b700_105, C_BG, 45, 150, "Lightning");
    icon(s, &ic_bolt, C_BG, 859, 40);
    a_mi = txt(s, &b700_250, C_BG, 45, 416, "");
    a_word = txt(s, &b700_105, C_BG, 0, 416, "");
    a_last = txt(s, &b600_48, C_BG, 45, 531, "");
    lv_obj_t *b = button(s, "OK", 806, 465, 173, 95, ok_cb, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(b, 0), &b600_48, 0);
}
void ui_lightning(float mi, int min, bool open)
{
    lv_obj_t *on = lv_screen_active();
    if (!open) { if (on == s_alert) lv_screen_load(s_main); return; }
    if (on == s_setup && !N.configured) return;
    char b[8];
    int m = LV_MAX(1, (int)lroundf(mi));
    snprintf(b, sizeof b, "%d", m);
    lv_label_set_text(a_mi, b);
    lv_label_set_text(a_word, m == 1 ? "mile away" : "miles away");
    lv_obj_set_x(a_word, 45 + width(b, &b700_250) + 25);
    if (min < 1) lv_label_set_text(a_last, "Last strike just now");
    else lv_label_set_text_fmt(a_last, "Last strike %d minute%s ago", min, min == 1 ? "" : "s");
    if (on != s_alert) lv_screen_load(s_alert);
}

/* ---------- settings ---------- */
static lv_obj_t *s_day, *s_low, *s_dayp, *s_lowp, *s_wifi, *s_hub, *s_fc, *s_ver;
static void build_all(void);
static void show_set(void);

static void bright_cb(lv_event_t *e)
{
    lv_obj_t *l = lv_event_get_target_obj(e);
    int v = lv_slider_get_value(l);
    if (l == s_day) { P.bright = v; if (P.night > v) P.night = v; } else { P.night = v; if (P.bright < v) P.bright = v; } // night is never brighter than day
    lv_slider_set_value(l == s_day ? s_low : s_day, l == s_day ? P.night : P.bright, LV_ANIM_OFF);
    lv_label_set_text_fmt(s_dayp, "%d%%", P.bright);
    lv_label_set_text_fmt(s_lowp, "%d%%", P.night);
    hal_preview(v);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) hal_save(&P);
}
static void switch_cb(lv_event_t *e)
{
    *(int *)lv_event_get_user_data(e) = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
    hal_save(&P);
    show_set();
}
static void setup_cb(lv_event_t *e) { hal_setup((intptr_t)lv_event_get_user_data(e)); }
static void nets_cb(lv_event_t *e) { (void)e; hal_scan(); lv_screen_load(s_nets); }

static lv_obj_t *slider(lv_obj_t *s, const char *name, int y, int v, lv_obj_t **pct)
{
    txt(s, &b600_35, C_WHITE, 55, y + 12, name);
    *pct = txt(s, &b600_40, C_AMBER, 870, y + 13, "");
    lv_label_set_text_fmt(*pct, "%d%%", v);
    lv_obj_t *l = lv_slider_create(s);
    lv_obj_set_pos(l, 345, y - 15);
    lv_obj_set_size(l, 490, 30);
    lv_slider_set_range(l, 5, 100);
    lv_slider_set_value(l, v, LV_ANIM_OFF);
    lv_obj_set_ext_click_area(l, 20);
    lv_obj_set_style_bg_color(l, col(C_DARKMOON), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(l, col(C_AMBER), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(l, col(C_WHITE), LV_PART_KNOB);
    lv_obj_set_style_pad_all(l, 12, LV_PART_KNOB);
    lv_obj_add_event_cb(l, bright_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(l, bright_cb, LV_EVENT_RELEASED, NULL);
    return l;
}
static void toggle(lv_obj_t *s, const char *name, int x, int *v)
{
    box(s, x, 273, 474, 84, C_CARD, 18);
    txt(s, &b600_35, C_WHITE, x + 25, 327, name);
    lv_obj_t *w = lv_switch_create(s);
    lv_obj_set_pos(w, x + 345, 287);
    lv_obj_set_size(w, 104, 56);
    lv_obj_set_ext_click_area(w, 14);
    lv_obj_set_style_bg_color(w, col(C_DARKMOON), LV_PART_MAIN);
    lv_obj_set_style_bg_color(w, col(C_AMBER), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(w, col(C_DARKMOON), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(w, col(C_WHITE), LV_PART_KNOB);
    lv_obj_set_style_pad_all(w, -5, LV_PART_KNOB);
    if (*v) lv_obj_add_state(w, LV_STATE_CHECKED);
    lv_obj_add_event_cb(w, switch_cb, LV_EVENT_VALUE_CHANGED, v);
}
static void build_set(void)
{
    lv_obj_t *s = s_set = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Settings");
    nav(s, "Back", 861, 133, &s_main);

    box(s, 30, 105, 964, 156, C_CARD, 18);
    s_day = slider(s, "Day brightness", 145, P.bright, &s_dayp);
    s_low = slider(s, "Night brightness", 219, P.night, &s_lowp);
    toggle(s, "Dim at night", 30, &P.dim);
    toggle(s, "Automatic updates", 520, &P.update);

    button(s, "Wi-Fi", 30, 369, 229, 70, nets_cb, 0);
    button(s, "Station", 275, 369, 229, 70, go_cb, (intptr_t)&s_stat);
    button(s, "Colors", 520, 369, 229, 70, go_cb, (intptr_t)&s_match);
    button(s, "Phone setup", 765, 369, 229, 70, setup_cb, 1);

    box(s, 30, 451, 964, 140, C_CARD, 18);
    static const char *T[] = {"Wi-Fi", "Station", "Forecast", "Version"};
    lv_obj_t **v[] = {&s_wifi, &s_hub, &s_fc, &s_ver};
    for (int i = 0; i < 4; i++) {
        txt(s, &b600_32, C_SOFT, 55, 482 + i * 33, T[i]);
        *v[i] = txt(s, &b600_32, C_WHITE, 205, 482 + i * 33, "");
        lv_obj_set_width(*v[i], 765); // a very long name ends in dots
        lv_label_set_long_mode(*v[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(*v[i], b600_32.line_height);
    }
}
static void ago(char *b, size_t n, const char *what, int s)
{
    char a[16];
    if (s < 60) { snprintf(b, n, "%s %d seconds ago", what, s); return; }
    wx_age(s / 60, a, sizeof a);
    snprintf(b, n, "%s %s ago", what, a);
}
static void say(lv_obj_t *l, const char *t, bool ok)
{
    if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
    lv_obj_set_style_text_color(l, col(ok ? C_WHITE : C_AMBER), 0);
}
static void show_set(void)
{
    char b[96];
    const char *q = N.rssi >= -67 ? "good signal" : N.rssi >= -75 ? "fair signal" : "weak signal";
    if (N.mode == NET_ONLINE) snprintf(b, sizeof b, "%s, %s", N.ssid, q);
    else snprintf(b, sizeof b, N.mode == NET_SETUP ? "Not set up" : N.mode == NET_CONNECTING ? "Connecting to %s" : "Can't reach %s", N.ssid);
    say(s_wifi, b, N.mode == NET_ONLINE);

    char a[16], who[40] = "";
    for (int i = 0; i < N.nstations; i++) if (N.station[i].id == N.station_id) snprintf(who, sizeof who, "%s, ", N.station[i].name);
    if (N.hub_age < 0) snprintf(b, sizeof b, "%s%s", who, W.has_now ? "from the internet" : "not heard yet");
    else if (N.hub_age < 60) snprintf(b, sizeof b, "%slive %d seconds ago", who, N.hub_age);
    else { wx_age(N.hub_age / 60, a, sizeof a); snprintf(b, sizeof b, N.hub_age < 180 ? "%slive %s ago" : "%shub quiet for %s", who, a); }
    if (!who[0] && b[0] >= 'a') b[0] -= 32;
    say(s_hub, b, N.hub_age < 0 ? W.has_now : N.hub_age < 180);

    static const char *E[] = {[FC_WAIT] = "Waiting", [FC_NO_INTERNET] = "No internet", [FC_BAD_TOKEN] = "Tempest didn't accept the token",
        [FC_NO_TOKEN] = "No Tempest token entered", [FC_NO_STATION] = "No Tempest station on this account", [FC_ERROR] = "The service had a problem, trying again"};
    if (N.fc == FC_OK && N.fc_age >= 0) ago(b, sizeof b, "Updated", N.fc_age);
    else snprintf(b, sizeof b, "%s", N.fc == FC_OK ? "Waiting" : E[N.fc]);
    say(s_fc, b, N.fc == FC_OK || N.fc == FC_WAIT);

    static const char *V[] = {[UPD_WAIT] = "", [UPD_OFF] = ", updates off", [UPD_OK] = ", up to date", [UPD_READY] = ", update at 2 AM", [UPD_ERROR] = ", update problem: ",
        [UPD_GAVE_UP] = ", an update didn't work"};
    snprintf(b, sizeof b, "%s%s%s", g_version, P.update ? V[N.upd == UPD_OFF ? UPD_WAIT : N.upd] : V[UPD_OFF], P.update && N.upd == UPD_ERROR ? N.upd_why : "");
    say(s_ver, b, N.upd != UPD_ERROR && N.upd != UPD_GAVE_UP);
}

/* ---------- lists: networks and stations ---------- */
static lv_obj_t *n_list, *n_note, *t_list, *t_note;
static char k_ssid[33], k_text[65];
static bool k_name, k_upper, k_sym, k_show, k_wait, k_failed; // typing a network's name; capitals; symbols; password visible; connecting; it didn't work
static void keys_open(const char *ssid);
static void keys_show(void);
static lv_obj_t *list(lv_obj_t *s)
{
    lv_obj_t *l = box(s, 0, 105, 1024, 495, C_BG, 0);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_style_pad_bottom(l, 15, 0);
    lv_obj_set_style_width(l, 8, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(l, col(C_LINE), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(l, 6, LV_PART_SCROLLBAR);
    return l;
}
static void row(lv_obj_t *l, int i, const char *name, const char *note, bool on, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = box(l, 30, i * 96, 964, 84, C_CARD, 16);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(b, col(C_DARKMOON), LV_STATE_PRESSED);
    if (on) { lv_obj_set_style_border_width(b, 4, 0); lv_obj_set_style_border_color(b, col(C_AMBER), 0); }
    lv_obj_t *t = txt(b, &b600_38, C_WHITE, 0, 0, name);
    lv_obj_set_size(t, 640, b600_38.line_height);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, on ? 24 : 28, 3);
    lv_obj_align(txt(b, &b600_32, C_SOFT, 0, 0, note), LV_ALIGN_RIGHT_MID, on ? -24 : -28, 3);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)arg);
}
static void net_cb(lv_event_t *e)
{
    int i = (intptr_t)lv_event_get_user_data(e);
    if (i >= 0 && i < N.naps && N.ap[i].open) { snprintf(k_ssid, sizeof k_ssid, "%s", N.ap[i].ssid); keys_open(k_ssid); k_wait = true; hal_join(k_ssid, ""); keys_show(); return; }
    keys_open(i >= 0 && i < N.naps ? N.ap[i].ssid : NULL);
}
static void show_nets(void)
{
    lv_obj_clean(n_list);
    if (N.scanning) { lv_obj_remove_flag(n_note, LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_add_flag(n_note, LV_OBJ_FLAG_HIDDEN);
    int k = 0;
    for (int i = 0; i < N.naps; i++) {
        bool on = N.mode == NET_ONLINE && !strcmp(N.ap[i].ssid, N.ssid);
        row(n_list, k++, N.ap[i].ssid, on ? "Connected" : N.ap[i].rssi >= -67 ? "Good" : N.ap[i].rssi >= -75 ? "Fair" : "Weak", on, net_cb, i);
    }
    row(n_list, k, "Other network", "Type the name", false, net_cb, -1);
    lv_obj_scroll_to_y(n_list, 0, LV_ANIM_OFF);
}
static void build_nets(void)
{
    lv_obj_t *s = s_nets = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Choose a Wi-Fi network");
    nav(s, "Back", 861, 133, &s_set);
    n_list = list(s);
    n_note = txt(s, &b600_40, C_SOFT, 30, 170, "Looking for networks");
}
static void stat_cb(lv_event_t *e)
{
    int i = (intptr_t)lv_event_get_user_data(e);
    if (i < N.nstations) hal_station(N.station[i].id);
    lv_screen_load(s_main);
}
static void stat_back_cb(lv_event_t *e)
{
    (void)e;
    if (N.choose) hal_station(N.station_id); // leaving without a choice keeps the one showing
    lv_screen_load(s_main);
}
static void show_stat(void)
{
    lv_obj_clean(t_list);
    for (int i = 0; i < N.nstations; i++) row(t_list, i, N.station[i].name, N.station[i].id == N.station_id ? "Showing now" : "", N.station[i].id == N.station_id, stat_cb, i);
    lv_label_set_text(t_note, N.nstations ? "These are the stations in your Tempest account." : "Waiting for the list from Tempest");
    base(t_note, 105 + (N.nstations < 5 ? N.nstations * 96 + 45 : 700)); // no room under a long list
}
static void build_stat(void)
{
    lv_obj_t *s = s_stat = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Choose a station");
    button(s, "Back", 861, 25, 133, 65, stat_back_cb, 0);
    t_list = list(s);
    t_note = txt(s, &b600_32, C_SOFT, 30, 170, "");
}

/* ---------- keyboard ---------- */
static lv_obj_t *k_title, *k_box, *k_line, *k_eye, *k_pad, *k_go;
#define R1 "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n"
static const char *const LOW[] = {R1, "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n", " ", "a", "s", "d", "f", "g", "h", "j", "k", "l", " ", "\n", "ABC", "z", "x", "c", "v", "b", "n", "m", "Delete", "\n", "#+=", "Space", " ", ""};
static const char *const UPP[] = {R1, "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n", " ", "A", "S", "D", "F", "G", "H", "J", "K", "L", " ", "\n", "abc", "Z", "X", "C", "V", "B", "N", "M", "Delete", "\n", "#+=", "Space", " ", ""};
static const char *const SYM[] = {"!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "\n", "-", "_", "=", "+", "[", "]", "{", "}", ";", ":", "\n", " ", "'", "\"", ",", ".", "/", "?", "\\", "|", "~", " ", "\n", " ", "`", "<", ">", "1", "2", "3", "4", "Delete", "\n", "abc", "Space", " ", ""};
static void keys_layout(void)
{
    lv_buttonmatrix_set_map(k_pad, k_sym ? SYM : k_upper ? UPP : LOW);
    static const uint8_t WIDTH[] = {2,2,2,2,2,2,2,2,2,2, 2,2,2,2,2,2,2,2,2,2, 1,2,2,2,2,2,2,2,2,2,1, 3,2,2,2,2,2,2,2,3, 3,12,5};
    lv_buttonmatrix_clear_button_ctrl_all(k_pad, LV_BUTTONMATRIX_CTRL_HIDDEN | LV_BUTTONMATRIX_CTRL_CHECKED);
    for (int i = 0; i < 43; i++) {
        lv_buttonmatrix_set_button_width(k_pad, i, WIDTH[i]);
        const char *t = lv_buttonmatrix_get_button_text(k_pad, i);
        if (!strcmp(t, " ")) lv_buttonmatrix_set_button_ctrl(k_pad, i, LV_BUTTONMATRIX_CTRL_HIDDEN);
        if (i == 31 || i == 39 || i == 40) lv_buttonmatrix_set_button_ctrl(k_pad, i, LV_BUTTONMATRIX_CTRL_CHECKED); // the working keys look different
        if (i != 39) lv_buttonmatrix_set_button_ctrl(k_pad, i, LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    }
}
static void keys_show(void)
{
    char b[80], t[72];
    bool busy = k_wait, failed = k_failed && !k_text[0];
    int n = strlen(k_text);
    for (int i = 0; i < n; i++) t[i] = k_name || k_show || i == n - 1 ? k_text[i] : '*';
    snprintf(t + n, sizeof t - n, "|");
    const char *p = t;
    while (width(p, &b600_40) > 750) p++; // the end stays visible
    lv_label_set_text(k_line, p);
    if (k_name) snprintf(b, sizeof b, "Network name");
    else snprintf(b, sizeof b, "%s %s", busy ? "Connecting to" : failed ? "" : "Password for", failed ? N.problem : k_ssid);
    lv_label_set_text(k_title, b[0] == ' ' ? b + 1 : b);
    lv_obj_set_style_text_color(k_title, col(failed ? C_AMBER : C_WHITE), 0);
    lv_label_set_text(lv_obj_get_child(k_eye, 0), k_show ? "Hide" : "Show");
    if (k_name) lv_obj_add_flag(k_eye, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(k_eye, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(lv_obj_get_child(k_go, 0), k_name ? "Next" : busy ? "Wait" : "Connect");
    bool ok = !busy && (k_name ? n > 0 : n >= 8 || (!n && !strcmp(k_ssid, N.ssid)));
    lv_obj_set_style_bg_color(k_go, col(ok ? C_AMBER : C_DARKMOON), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(k_go, 0), col(ok ? C_BG : C_SOFT), 0);
    if (ok) lv_obj_add_flag(k_go, LV_OBJ_FLAG_CLICKABLE); else lv_obj_remove_flag(k_go, LV_OBJ_FLAG_CLICKABLE);
}
static void keys_open(const char *ssid)
{
    k_name = !ssid;
    if (ssid && ssid != k_ssid) snprintf(k_ssid, sizeof k_ssid, "%s", ssid);
    memset(k_text, 0, sizeof k_text);
    k_upper = k_sym = k_show = k_wait = k_failed = false;
    keys_layout();
    keys_show();
    lv_screen_load(s_keys);
}
static void pad_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    const char *t = lv_buttonmatrix_get_button_text(o, lv_buttonmatrix_get_selected_button(o));
    int n = strlen(k_text), max = k_name ? 32 : 64;
    if (!t || k_wait) return;
    if (!strcmp(t, "ABC")) { k_upper = true; keys_layout(); }
    else if (!strcmp(t, "abc")) { k_upper = k_sym = false; keys_layout(); }
    else if (!strcmp(t, "#+=")) { k_sym = true; keys_layout(); }
    else if (!strcmp(t, "Delete")) { if (n) k_text[n - 1] = 0; }
    else if (n < max) k_text[n] = !strcmp(t, "Space") ? ' ' : t[0];
    keys_show();
}
static void eye_cb(lv_event_t *e) { (void)e; k_show = !k_show; keys_show(); }
static void join_cb(lv_event_t *e)
{
    (void)e;
    if (k_name) { snprintf(k_ssid, sizeof k_ssid, "%.32s", k_text); keys_open(k_ssid); return; }
    k_wait = true;
    k_failed = false;
    hal_join(k_ssid, k_text[0] ? k_text : NULL);
    keys_show();
}
static void build_keys(void)
{
    lv_obj_t *s = s_keys = screen(C_BG);
    k_title = txt(s, &b600_40, C_WHITE, 30, 74, "");
    lv_obj_set_size(k_title, 800, b600_40.line_height);
    lv_label_set_long_mode(k_title, LV_LABEL_LONG_MODE_DOTS);
    nav(s, "Back", 861, 133, &s_nets);
    k_box = box(s, 30, 105, 800, 78, C_CARD, 16);
    lv_obj_set_style_border_width(k_box, 2, 0);
    lv_obj_set_style_border_color(k_box, col(C_LINE), 0);
    k_line = txt(s, &b600_40, C_WHITE, 55, 159, "");
    k_eye = button(s, "Show", 846, 105, 148, 78, eye_cb, 0);

    k_pad = lv_buttonmatrix_create(s);
    lv_obj_remove_style_all(k_pad);
    lv_obj_set_pos(k_pad, 30, 200);
    lv_obj_set_size(k_pad, 964, 385);
    lv_obj_set_style_pad_gap(k_pad, 7, 0);
    lv_obj_set_style_text_font(k_pad, &b600_35, LV_PART_ITEMS);
    lv_obj_set_style_text_color(k_pad, col(C_WHITE), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(k_pad, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(k_pad, col(C_CARD), LV_PART_ITEMS);
    lv_obj_set_style_radius(k_pad, 12, LV_PART_ITEMS);
    lv_obj_set_style_border_width(k_pad, 2, LV_PART_ITEMS); // the dark tiles are hard to tell apart on this panel
    lv_obj_set_style_border_color(k_pad, col(C_DARKMOON), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(k_pad, col(C_DARKMOON), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(k_pad, col(C_LINE), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_event_cb(k_pad, pad_cb, LV_EVENT_VALUE_CHANGED, NULL);
    k_go = button(s, "Connect", 755, 515, 239, 70, join_cb, 0);
    lv_obj_set_style_border_width(k_go, 0, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(k_go, 0), col(C_BG), 0);
    lv_obj_set_ext_click_area(k_go, 0);
    keys_layout();
    keys_show();
}

/* ---------- match colors ---------- */
static void rebuild(void *p)
{
    (void)p;
    lv_obj_t *old[] = {s_main, s_night, s_fore, s_alert, s_set, s_match, s_setup, s_nets, s_keys, s_stat};
    build_all();
    lv_screen_load(s_match);
    for (int i = 0; i < 10; i++) lv_obj_delete(old[i]);
}
static void pick_cb(lv_event_t *e)
{
    int k = (intptr_t)lv_event_get_user_data(e);
    int *w[] = {&P.amber, &P.white, &P.tile};
    if (*w[k / 5] == k % 5) return;
    *w[k / 5] = k % 5;
    hal_save(&P);
    lv_async_call(rebuild, NULL); // not from inside the button's own event
}
static void build_match(void)
{
    lv_obj_t *s = s_match = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Tap the colors that look best");
    nav(s, "Done", 861, 133, &s_set);
    static const char *T[] = {"Amber", "White", "Tiles"}, *D[] = {"Orange-gold", "Like paper", "Dark slate"};
    for (int r = 0; r < 3; r++) {
        int y = 110 + r * 157, sel = r == 0 ? P.amber : r == 1 ? P.white : P.tile;
        txt(s, &b600_40, C_WHITE, 30, y + 68, T[r]);
        txt(s, &b600_32, C_SOFT, 30, y + 108, D[r]);
        for (int i = 0; i < 5; i++) {
            lv_obj_t *b = box(s, 250 + i * 151, y, 140, 143, C_BG, 18);
            if (r == 2) lv_obj_set_style_bg_color(b, tile_color(i), 0);
            lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_border_width(b, i == sel ? 6 : 2, 0);
            lv_obj_set_style_border_color(b, col(i == sel ? C_WHITE : C_DARKMOON), 0);
            lv_obj_add_event_cb(b, pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(r * 5 + i));
            lv_obj_t *l = txt(b, r == 2 ? &b700_60 : &b700_78, C_WHITE, 0, 0, r == 2 ? "12" : "34");
            lv_obj_set_style_text_color(l, r == 0 ? amber(i) : r == 1 ? white_mix(0xFFFFFF, i) : col(C_WHITE), 0);
            lv_obj_align(l, LV_ALIGN_CENTER, 0, -10);
            char n[2] = {'1' + i, 0};
            lv_obj_align(txt(b, &b600_32, C_SOFT, 0, 0, n), LV_ALIGN_BOTTOM_MID, 0, i == sel ? 0 : -4);
        }
    }
}

/* ---------- phone setup ---------- */
static lv_obj_t *q_code, *q_net, *q_back, *q_title, *q_steps;
static lv_obj_t *q_card;
static void build_setup(void)
{
    lv_obj_t *s = s_setup = screen(C_BG);
    txt(s, &b600_40, C_WHITE, 30, 74, "Set up this display");
    q_back = button(s, "Cancel", 846, 25, 148, 65, setup_cb, 0);
    q_card = box(s, 30, 115, 380, 380, C_WHITE, 18);
    q_code = lv_qrcode_create(q_card);
    lv_qrcode_set_size(q_code, 330);
    lv_qrcode_set_dark_color(q_code, lv_color_black());
    lv_qrcode_set_light_color(q_code, col(C_WHITE));
    lv_obj_center(q_code);
    q_net = txt(s, &b600_32, C_SOFT, 30, 535, "");
    lv_obj_set_width(q_net, 400);
    q_title = txt(s, &b700_60, C_AMBER, 460, 185, "");
    q_steps = txt(s, &b600_40, C_WHITE, 460, 270, "");
    lv_obj_set_style_text_line_space(q_steps, 26, 0);
}
static void show_setup(void)
{
    char b[96];
    lv_obj_t *need[] = {q_card, q_net, q_steps};
    for (int i = 0; i < 3; i++) if (N.ap_pass[0]) lv_obj_remove_flag(need[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(need[i], LV_OBJ_FLAG_HIDDEN);
    if (N.ap_pass[0]) {
        snprintf(b, sizeof b, "WIFI:T:WPA;S:%s;P:%s;;", N.ap_name, N.ap_pass);
        lv_qrcode_update(q_code, b, strlen(b));
        lv_label_set_text_fmt(q_net, "Or join %s\npassword %s", N.ap_name, N.ap_pass);
    }
    lv_label_set_text(q_title, N.problem[0] ? N.problem : N.ap_pass[0] ? "Scan with your phone" : "Getting ready");
    font(q_title, width(N.problem, &b700_60) > 535 ? &b600_42 : &b700_60, 185);
    lv_label_set_text(q_steps, "1.  Join the network it offers\n2.  Wait for the setup page\n3.  Pick your Wi-Fi, add the token\n4.  Tap Save");
    if (N.configured) lv_obj_remove_flag(q_back, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(q_back, LV_OBJ_FLAG_HIDDEN);
}

/* ---------- */
static void refresh(void) { show_main(); show_night(); show_fore(); show_set(); }
static void build_all(void)
{
    build_main();
    build_night();
    build_fore();
    build_alert();
    build_set();
    build_match();
    build_setup();
    build_nets();
    build_keys();
    build_stat();
    refresh();
    show_setup();
    show_nets();
    show_stat();
}
void ui_update(const wx_t *w)
{
    if (!memcmp(w, &W, sizeof W)) return; // nothing to redraw
    W = *w;
    refresh();
}
void ui_net(const ui_net_t *n)
{
    ui_net_t old = N;
    if (!memcmp(n, &N, sizeof N)) return;
    N = *n;
    if (N.mode == NET_SETUP && (old.mode != NET_SETUP || strcmp(old.ap_pass, N.ap_pass) || strcmp(old.problem, N.problem))) show_setup();
    if (N.mode == NET_SETUP && old.mode != NET_SETUP) lv_screen_load(s_setup);
    if (N.mode != NET_SETUP && lv_screen_active() == s_setup) lv_screen_load(s_main);
    if (old.mode != N.mode) show_now();
    if (old.scanning != N.scanning || (!N.scanning && lv_screen_active() != s_nets && (old.naps != N.naps || memcmp(old.ap, N.ap, sizeof N.ap)))) show_nets();
    if (old.nstations != N.nstations || old.station_id != N.station_id || memcmp(old.station, N.station, sizeof N.station)) show_stat();
    if (k_wait && (N.join == JOIN_OK || N.join == JOIN_FAILED)) {
        k_wait = false;
        k_failed = N.join == JOIN_FAILED;
        memset(k_text, 0, sizeof k_text);
        keys_show();
        if (!k_failed && lv_screen_active() == s_keys) lv_screen_load(s_main);
    }
    if (N.choose && !old.choose && lv_screen_active() != s_alert) lv_screen_load(s_stat);
    if (lv_screen_active() == s_set || old.mode != N.mode || old.fc != N.fc || old.upd != N.upd) show_set();
}
void ui_init(const ui_prefs_t *p, const char *version)
{
    P = *p;
    P.bright = LV_CLAMP(5, P.bright, 100);
    P.amber = LV_CLAMP(0, P.amber, 4);
    P.white = LV_CLAMP(0, P.white, 4);
    P.tile = LV_CLAMP(0, P.tile, 4);
    P.night = LV_CLAMP(5, P.night, 100);
    g_version = version;
    memset(&W, 0, sizeof W);
    W.strike_min = -1;
    memset(&N, 0, sizeof N);
    N.mode = NET_CONNECTING;
    N.hub_age = N.fc_age = -1;
    build_all();
    lv_screen_load(s_main);
}
