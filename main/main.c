// Tempest weather display for the Waveshare ESP32-S3-Touch-LCD-7B (1024x600).
// Pins and panel timings follow Waveshare's published examples for this board.
#include <string.h>
#include "dim.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "net.h"
#include "store.h"
#include "ui.h"

static const char *TAG = "tempest";
#define W 1024
#define H 600

/* ---------- I2C devices ---------- */
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t exp_dev, tp_dev;
static bool exp_ok, tp_ok;
static uint8_t exp_out = 0xFF;

static i2c_master_dev_handle_t add_dev(uint8_t addr)
{
    i2c_device_config_t c = {.device_address = addr, .scl_speed_hz = 400000};
    i2c_master_dev_handle_t d = NULL;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &c, &d));
    return d;
}

/* Waveshare's IO chip at 0x24: 0x02 mode, 0x03 outputs, 0x05 backlight PWM.
   IO1 touch reset, IO2 backlight, IO3 LCD reset, IO4 SD select, IO5 0=USB 1=CAN, IO6 LCD power */
static esp_err_t exp_write(uint8_t reg, uint8_t v)
{
    if (!exp_ok) return ESP_ERR_INVALID_STATE;
    uint8_t d[2] = {reg, v};
    esp_err_t e = i2c_master_transmit(exp_dev, d, 2, 100);
    if (e != ESP_OK) ESP_LOGW(TAG, "IO chip write 0x%02x failed: %s", reg, esp_err_to_name(e));
    return e;
}
static void exp_pin(int pin, int on)
{
    if (on) exp_out |= 1 << pin; else exp_out &= ~(1 << pin);
    exp_write(0x03, exp_out);
}

static uint32_t tick_ms(void) { return esp_timer_get_time() / 1000; }
static int64_t touched_at = -DIM_TOUCH_MS;
static void set_backlight(int pct)
{
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;
    exp_write(0x05, (100 - pct) * 255 / 100); // inverted: 0 is brightest
}

static esp_err_t tp_read(uint16_t reg, uint8_t *buf, size_t n)
{
    uint8_t r[2] = {reg >> 8, reg & 0xFF};
    return i2c_master_transmit_receive(tp_dev, r, 2, buf, n, 50);
}

static void i2c_start(void)
{
    i2c_master_bus_config_t c = {
        .i2c_port = I2C_NUM_0, .sda_io_num = GPIO_NUM_8, .scl_io_num = GPIO_NUM_9,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true};
    ESP_ERROR_CHECK(i2c_new_master_bus(&c, &bus));

    exp_ok = i2c_master_probe(bus, 0x24, 100) == ESP_OK;
    ESP_LOGI(TAG, "IO chip 0x24: %s", exp_ok ? "found" : "NOT FOUND");
    if (exp_ok) {
        exp_dev = add_dev(0x24);
        exp_write(0x02, 0xFF);          // all outputs
        exp_out = 0xFF & ~(1 << 5) & ~(1 << 2); // USB selected, backlight off until there is a picture
        exp_write(0x03, exp_out);
    }

    // Reset touch with INT held low, which selects address 0x5D
    gpio_config_t g = {.pin_bit_mask = 1ULL << 4, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&g);
    gpio_set_level(4, 0);
    exp_pin(1, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    exp_pin(1, 1);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_set_direction(4, GPIO_MODE_INPUT);

    uint8_t addr = i2c_master_probe(bus, 0x5D, 100) == ESP_OK ? 0x5D
                 : i2c_master_probe(bus, 0x14, 100) == ESP_OK ? 0x14 : 0;
    if (addr) {
        tp_dev = add_dev(addr);
        uint8_t id[5] = {0}, res[4] = {0};
        tp_ok = tp_read(0x8140, id, 4) == ESP_OK;
        tp_read(0x8048, res, 4);
        ESP_LOGI(TAG, "Touch 0x%02x: GT%s, %dx%d", addr, (char *)id, res[0] | res[1] << 8, res[2] | res[3] << 8);
    } else ESP_LOGE(TAG, "Touch: NOT FOUND");
}

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    static bool down;
    static int x, y;
    uint8_t st, p[4];
    if (tp_ok && tp_read(0x814E, &st, 1) == ESP_OK && (st & 0x80)) { // new data ready
        down = (st & 0x0F) > 0;
        if (down && tp_read(0x8150, p, 4) == ESP_OK) {
            x = p[0] | p[1] << 8;
            y = p[2] | p[3] << 8;
        }
        uint8_t clr[3] = {0x81, 0x4E, 0};
        i2c_master_transmit(tp_dev, clr, 3, 50);
    }
    data->point.x = LV_CLAMP(0, x, W - 1);
    data->point.y = LV_CLAMP(0, y, H - 1);
    if (down) touched_at = tick_ms();
    data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

/* ---------- display ---------- */
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t frame_sem;

static bool IRAM_ATTR on_frame(esp_lcd_panel_handle_t p, const esp_lcd_rgb_panel_event_data_t *e, void *u)
{
    BaseType_t woke = pdFALSE;
    xSemaphoreGiveFromISR(frame_sem, &woke);
    return woke == pdTRUE;
}

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    if (lv_display_flush_is_last(d)) {
        esp_lcd_panel_draw_bitmap(panel, 0, 0, W, H, px); // px is a whole frame buffer: this swaps to it
        xSemaphoreTake(frame_sem, 0);
        xSemaphoreTake(frame_sem, pdMS_TO_TICKS(100));    // wait until it is on screen
    }
    lv_display_flush_ready(d);
}


static void display_start(void)
{
    frame_sem = xSemaphoreCreateBinary();
    esp_lcd_rgb_panel_config_t c = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings = {
            .pclk_hz = 30850000, .h_res = W, .v_res = H,
            .hsync_pulse_width = 162, .hsync_back_porch = 152, .hsync_front_porch = 48,
            .vsync_pulse_width = 45, .vsync_back_porch = 13, .vsync_front_porch = 3,
            .flags.pclk_active_neg = 1},
        .data_width = 16, .bits_per_pixel = 16, .num_fbs = 2,
        .bounce_buffer_size_px = W * 10, .dma_burst_size = 64,
        .hsync_gpio_num = 46, .vsync_gpio_num = 3, .de_gpio_num = 5, .pclk_gpio_num = 7, .disp_gpio_num = -1,
        .data_gpio_nums = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40},
        .flags.fb_in_psram = 1};
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&c, &panel));
    esp_lcd_rgb_panel_event_callbacks_t cb = {.on_bounce_frame_finish = on_frame};
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel, &cb, NULL));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

    void *f1, *f2;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel, 2, &f1, &f2));
    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_display_t *d = lv_display_create(W, H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, f2, f1, W * H * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush_cb);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, touch_cb);
    ESP_LOGI(TAG, "Display started, %dx%d", W, H);
}

/* ---------- what the screens need from the rest ---------- */
static ui_prefs_t prefs = UI_PREFS_DEFAULT;
static int64_t preview_until;
static int level = 80;
static RTC_NOINIT_ATTR uint32_t kept_magic, kept_level; // survives a restart, so an update at 2 a.m. doesn't light up the room
#define KEPT 0x7E3957A1

void hal_save(const ui_prefs_t *p) { prefs = *p; store_prefs(p); net_updates(p->update); }
void hal_preview(int percent) { preview_until = tick_ms() + 2000; set_backlight(level = percent); }
void hal_scan(void) { net_scan(); }
void hal_join(const char *ssid, const char *pass) { net_join(ssid, pass); }
void hal_station(int32_t id) { net_station(id); }
static void dim(float night, bool alert)
{
    if (tick_ms() < preview_until || (night < 0 && !alert)) return; // night unknown yet: leave it as it is
    int want = dim_step(level, dim_target(&prefs, night, alert, tick_ms() - touched_at < DIM_TOUCH_MS));
    if (want != level) set_backlight(want);
    kept_level = level = want;
    kept_magic = KEPT;
}
void hal_setup(bool on) { net_setup(on); }
void hal_alert_ok(void) { net_alert_ok(); }

static void poll_cb(lv_timer_t *t)
{
    static net_view_t v; // cleared once; the padding stays put so changes can be compared
    static bool open;
    static int mi = -1, min = -1, n;
    if (!net_poll(&v)) return; // busy: next time
    ui_net(&v.net);
    ui_update(&v.wx);
    dim(v.night, v.alert == ALERT_OPEN);
    if (v.alert == ALERT_OPEN) {
        int m = v.strike_mi * 10;
        if (!open || m != mi || v.strike_min != min || ++n % 8 == 0) ui_lightning(v.strike_mi, v.strike_min, open = true); // redrawing it constantly would be slow
        mi = m;
        min = v.strike_min;
    } else if (open) { if (v.alert == ALERT_CLOSE) ui_lightning(0, 0, false); open = false; }
}

static void lvgl_task(void *arg)
{
    display_start();
    store_load_prefs(&prefs);
    level = LV_CLAMP(5, prefs.bright, 100);
    if (esp_reset_reason() == ESP_RST_SW && kept_magic == KEPT && kept_level >= 5 && kept_level <= 100) level = kept_level;
    ui_init(&prefs, "v" PROJECT_VERSION " \u00b7 " GIT_COMMIT);
    lv_refr_now(NULL);
    set_backlight(level);
    exp_pin(2, 1); // backlight on, now that there is a picture
    ESP_LOGI(TAG, "Ready");
    lv_timer_create(poll_cb, 250, NULL);
    net_updates(prefs.update);
    net_start();
    uint32_t last = 0;
    while (1) {
        uint32_t ms = lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(LV_CLAMP(2, ms, 20)));
        if (tick_ms() - last > 30000) {
            last = tick_ms();
            ESP_LOGI(TAG, "Up %lus, free internal %u, free PSRAM %u", (unsigned long)(last / 1000),
                     heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
    }
}

void app_main(void)
{
    int ps = esp_psram_is_initialized() ? esp_psram_get_size() >> 20 : 0;
    ESP_LOGI(TAG, "Tempest display v%s (%s). PSRAM %d MB", PROJECT_VERSION, GIT_COMMIT, ps);
    store_init();
    i2c_start();
    if (!ps) { ESP_LOGE(TAG, "PSRAM not found: the display cannot start"); return; }
    xTaskCreatePinnedToCore(lvgl_task, "lvgl", 12288, NULL, 5, NULL, 1);
}
