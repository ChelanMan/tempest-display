#include "store.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <string.h>

static const char *TAG = "store";
static nvs_handle_t h;

void store_init(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        e = nvs_flash_init();
    }
    if (e == ESP_OK) e = nvs_open("display", NVS_READWRITE, &h);
    if (e != ESP_OK) { ESP_LOGE(TAG, "Settings unavailable: %s", esp_err_to_name(e)); h = 0; }
}
static bool load(const char *k, void *v, size_t n) // only if the stored item has the size this version expects
{
    size_t have = 0;
    return h && nvs_get_blob(h, k, NULL, &have) == ESP_OK && have == n && nvs_get_blob(h, k, v, &have) == ESP_OK;
}
static bool save(const char *k, const void *v, size_t n)
{
    esp_err_t e = h ? nvs_set_blob(h, k, v, n) : ESP_ERR_INVALID_STATE;
    if (e == ESP_OK) e = nvs_commit(h);
    if (e != ESP_OK) ESP_LOGE(TAG, "Couldn't save %s: %s", k, esp_err_to_name(e));
    return e == ESP_OK;
}
void store_load_prefs(ui_prefs_t *p) { ui_prefs_t t; if (load("prefs", &t, sizeof t)) *p = t; }
void store_prefs(const ui_prefs_t *p) { save("prefs", p, sizeof *p); }
bool store_load_cfg(store_cfg_t *c)
{
    memset(c, 0, sizeof *c);
    bool ok = load("cfg", c, sizeof *c);
    c->ssid[32] = c->pass[64] = c->token[63] = 0;
    return ok && c->ssid[0];
}
bool store_cfg(const store_cfg_t *c) { return save("cfg", c, sizeof *c); }
bool store_load_model(model_saved_t *m) { return load("model", m, sizeof *m); }
void store_model(const model_saved_t *m) { save("model", m, sizeof *m); }
