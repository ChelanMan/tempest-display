#include "update.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "manifest.h"
#include "mbedtls/base64.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "store.h"
#include <stdlib.h>
#include <string.h>

static const char *TAG = "update";
// "latest" skips drafts and pre-releases, and needs no account
#ifndef UPDATE_BASE
#define UPDATE_BASE "https://github.com/ChelanMan/tempest-display/releases"
#define UPDATE_FROM 60       // minutes after local midnight: look from 1:00,
#define UPDATE_SPREAD 45     // each display at its own minute up to 1:45,
#define UPDATE_INSTALL 120   // restart into the new version at 2:00
#define RETRY_MS 300000      // after a failed look, up to three a night
#define TRIAL_MS 600000      // a new version has this long to start and get online
#endif
#define TRIES 3
#define URL_MAX 3072

extern const char key_main[] asm("_binary_update_key_pem_start"), key_spare[] asm("_binary_update_key_spare_pem_start");
static store_upd_t rec;      // the version being installed and how often it failed
static bool trial, ready;
static char ready_ver[16], why[32]; // why: what went wrong last, for Settings
static upd_t state = UPD_WAIT;
static int checked_day = -1, attempts, from;
static int64_t next_try, born; // born: when this start began; the clock may not begin at zero after a restart
static const esp_partition_t *slot;
static int64_t up_ms(void) { return esp_timer_get_time() / 1000; }

void update_start(void)
{
    uint8_t mac[6] = {0};
    born = up_ms();
    esp_ota_img_states_t s;
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    from = UPDATE_FROM + (mac[4] * 256 + mac[5]) % UPDATE_SPREAD;
    if (!store_load_upd(&rec)) memset(&rec, 0, sizeof rec);
    trial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY;
    if (trial) ESP_LOGI(TAG, "First start of %s: it must get online within 10 minutes", PROJECT_VERSION);
    else if (rec.version[0] && !version_cmp(rec.version, PROJECT_VERSION)) { memset(&rec, 0, sizeof rec); store_upd(&rec); } // running fine, or installed by cable
    else if (rec.version[0]) ESP_LOGW(TAG, "%s didn't work, %d of %d tries used", rec.version, rec.tries, TRIES);
}

const char *update_why(void) { return why; }

static esp_err_t on_header(esp_http_client_event_t *e) // keeps the whole redirect address: esp_http_client_get_url drops everything after the "?"
{
    if (e->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(e->header_key, "Location")) snprintf(e->user_data, URL_MAX, "%s", strlen(e->header_value) < URL_MAX ? e->header_value : "");
    return ESP_OK;
}
static esp_http_client_handle_t open_url(const char *first) // follows GitHub's redirects, with a fresh client each time: a reused one miscounts the next body
{
    char *url = malloc(URL_MAX), *to = malloc(URL_MAX);
    esp_http_client_handle_t h = NULL;
    strcpy(why, "no connection");
    if (url) snprintf(url, URL_MAX, "%s", first);
    for (int i = 0; url && to && i < 6; i++) {
        to[0] = 0;
        esp_http_client_config_t c = {.url = url, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 20000, .buffer_size = 4096, .buffer_size_tx = 4096,
                                      .user_agent = "tempest-display/" PROJECT_VERSION, .event_handler = on_header, .user_data = to};
        h = esp_http_client_init(&c);
        if (!h || esp_http_client_open(h, 0) != ESP_OK || esp_http_client_fetch_headers(h) < 0) break;
        int s = esp_http_client_get_status_code(h);
        if (s == 200) { why[0] = 0; free(url); free(to); return h; }
        if (s != 301 && s != 302 && s != 303 && s != 307 && s != 308) { snprintf(why, sizeof why, "GitHub error %d", s); ESP_LOGW(TAG, "HTTP %d", s); break; }
        if (strncmp(to, "http", 4)) { strcpy(why, "bad address from GitHub"); break; }
        strcpy(url, to);
        esp_http_client_cleanup(h);
        h = NULL;
    }
    if (h) esp_http_client_cleanup(h);
    free(url);
    free(to);
    return NULL;
}
static bool signed_by(const char *pem, const uint8_t *hash, const uint8_t *sig, size_t n)
{
    mbedtls_pk_context k;
    mbedtls_pk_init(&k);
    bool ok = !mbedtls_pk_parse_public_key(&k, (const uint8_t *)pem, strlen(pem) + 1) && !mbedtls_pk_verify(&k, MBEDTLS_MD_SHA256, hash, 32, sig, n);
    mbedtls_pk_free(&k);
    return ok;
}
static upd_t look(manifest_t *m, char *text, size_t cap) // UPD_READY: m describes a newer, properly signed release
{
    esp_http_client_handle_t h = open_url(UPDATE_BASE "/latest/download/update.txt");
    if (!h) return UPD_ERROR;
    int n = 0, k;
    while (n < (int)cap - 1 && (k = esp_http_client_read(h, text + n, cap - 1 - n)) > 0) n += k;
    text[n] = 0;
    esp_http_client_cleanup(h);
    uint8_t hash[32], sig[96];
    size_t sn = 0;
    if (!manifest_parse(text, m)) { strcpy(why, "unreadable release"); ESP_LOGE(TAG, "Unreadable release file"); return UPD_ERROR; }
    if (mbedtls_base64_decode(sig, sizeof sig, &sn, (const uint8_t *)m->sig, m->sig_len) || mbedtls_sha256((const uint8_t *)text, m->line, hash, 0)
        || !(signed_by(key_main, hash, sig, sn) || signed_by(key_spare, hash, sig, sn))) { strcpy(why, "bad signature"); ESP_LOGE(TAG, "Release %s refused: bad signature", m->version); return UPD_ERROR; }
    if (version_cmp(m->version, PROJECT_VERSION) <= 0) { ESP_LOGI(TAG, "Up to date"); return UPD_OK; }
    if (!strcmp(m->version, rec.version) && rec.tries >= TRIES) { ESP_LOGW(TAG, "Skipping %s: it failed %d times", m->version, rec.tries); return UPD_GAVE_UP; }
    return UPD_READY;
}
static bool download(const manifest_t *m)
{
    char url[160];
    snprintf(url, sizeof url, UPDATE_BASE "/download/v%s/tempest-display-update.bin", m->version);
    slot = esp_ota_get_next_update_partition(NULL);
    esp_http_client_handle_t h = slot ? open_url(url) : NULL;
    char *b = malloc(4096);
    esp_ota_handle_t ota = 0;
    mbedtls_sha256_context c;
    uint32_t n = 0;
    uint8_t hash[32];
    bool ok = false;
    int64_t t0 = up_ms();
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts(&c, 0);
    if (h && b && esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &ota) == ESP_OK) {
        int k;
        while ((k = esp_http_client_read(h, b, 4096)) > 0 && n + k <= m->size) {
            mbedtls_sha256_update(&c, (uint8_t *)b, k);
            if (esp_ota_write(ota, b, k) != ESP_OK) break;
            n += k;
            vTaskDelay(pdMS_TO_TICKS(5)); // the screen comes first
        }
        mbedtls_sha256_finish(&c, hash);
        if (n == m->size && !memcmp(hash, m->sha, 32)) ok = esp_ota_end(ota) == ESP_OK; // also checks the image itself
        else esp_ota_abort(ota);
    }
    mbedtls_sha256_free(&c);
    free(b);
    if (h) esp_http_client_cleanup(h);
    esp_app_desc_t d;
    if (h && !ok) {
        if (n < m->size) snprintf(why, sizeof why, "download stopped at %d%%", (int)(n * 100ULL / m->size)); else strcpy(why, "damaged download");
    }
    ok = ok && esp_ota_get_partition_description(slot, &d) == ESP_OK && !strcmp(d.version, m->version); // the firmware agrees about its version
    if (h && !ok && !why[0]) strcpy(why, "wrong version in the file");
    ESP_LOGI(TAG, "Download of %s: %lu of %lu bytes, %s, %d s", m->version, (unsigned long)n, (unsigned long)m->size, ok ? "ok" : "failed", (int)((up_ms() - t0) / 1000));
    return ok;
}

upd_t update_tick(const update_in_t *in)
{
    if (trial) {
        if (in->healthy) {
            trial = false;
            esp_ota_mark_app_valid_cancel_rollback();
            memset(&rec, 0, sizeof rec);
            store_upd(&rec);
            ESP_LOGI(TAG, "%s works and stays", PROJECT_VERSION);
            state = UPD_OK;
        } else if (up_ms() - born > TRIAL_MS) {
            ESP_LOGE(TAG, "%s didn't get online: going back", PROJECT_VERSION);
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
        return state;
    }
    if (!in->enabled) return UPD_OFF;
    if (in->local_min < 0) return state;

#ifdef UPDATE_LOOK_NOW // test builds: look right away and every 2 minutes until there's an update, then restart at 2:00 as usual
    bool window = !ready;
    checked_day = -1;
#else
    bool window = in->local_min >= from && in->local_min < UPDATE_INSTALL;
#endif
    if (window && in->online && up_ms() >= next_try && checked_day != in->local_day) {
        char *text = malloc(1024);
        manifest_t m;
        upd_t r = text ? look(&m, text, 1024) : UPD_ERROR;
        if (r == UPD_READY && !(ready && !strcmp(ready_ver, m.version))) {
            ready = download(&m);
            if (ready) strcpy(ready_ver, m.version); else r = UPD_ERROR;
        }
        free(text);
        if (r == UPD_ERROR && ++attempts < 3) next_try = up_ms() + RETRY_MS;
        else { checked_day = in->local_day; attempts = 0; }
#ifdef UPDATE_LOOK_NOW
        next_try = up_ms() + 120000;
#endif
        if (r != UPD_ERROR || !ready) state = r;
    }
    if (ready && in->online && in->quiet && in->local_min >= UPDATE_INSTALL && in->local_min < UPDATE_INSTALL + 10) {
        if (strcmp(rec.version, ready_ver)) { memset(&rec, 0, sizeof rec); strcpy(rec.version, ready_ver); }
        rec.tries++;
        store_upd(&rec);
        ready = false;
        if (esp_ota_set_boot_partition(slot) == ESP_OK) { ESP_LOGI(TAG, "Restarting into %s", rec.version); vTaskDelay(pdMS_TO_TICKS(200)); esp_restart(); }
        strcpy(why, "couldn't switch version");
        state = UPD_ERROR;
    }
    return state;
}
