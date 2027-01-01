#include "net.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "form.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "store.h"
#include "update.h"
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

static const char *TAG = "net";
#define AP_NAME "Tempest-Setup"
#define API "https://swd.weatherflow.com/swd/rest"

static SemaphoreHandle_t lock;    // guards the weather model and st
static store_cfg_t cfg, trial;    // saved details; details just entered on the phone
static ui_net_t st;
static volatile bool got_ip, want_setup, want_cancel, form_saved, want_scan, want_join, want_station, updates_on, alert_open;
static volatile uint32_t polls;   // the screens are alive
static store_cfg_t panel;         // a network chosen on the panel
static volatile int last_reason, why; // the newest failure, and the newest one worth telling about
static int64_t up_ms(void) { return esp_timer_get_time() / 1000; }
#define WITH_LOCK(x) do { xSemaphoreTake(lock, portMAX_DELAY); x; xSemaphoreGive(lock); } while (0)

/* ---------- Wi-Fi ---------- */
static void on_event(void *a, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        got_ip = false;
        last_reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        if (last_reason != WIFI_REASON_ASSOC_LEAVE) why = last_reason;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        last_reason = 0;
        got_ip = true;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) got_ip = false;
}
static void join(const store_cfg_t *c)
{
    wifi_config_t w = {0};
    memcpy(w.sta.ssid, c->ssid, strnlen(c->ssid, 32));
    memcpy(w.sta.password, c->pass, strnlen(c->pass, 64));
    w.sta.scan_method = WIFI_ALL_CHANNEL_SCAN; // several access points can share a name: take the strongest
    w.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    w.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    w.sta.pmf_cfg.capable = true;
    got_ip = false;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(200)); // let the old connection's goodbye arrive first
    last_reason = why = 0;
    esp_wifi_set_config(WIFI_IF_STA, &w);
    esp_wifi_connect();
}
static bool wrong_password(int r)
{
    return r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_MIC_FAILURE;
}

/* ---------- phone setup: a private network, a DNS that always answers "here", and one page ---------- */
static httpd_handle_t web;
static int dns_sock = -1;
static volatile bool dns_run;
static char nets[4096];           // the <option> list
extern const char page_start[] asm("_binary_portal_html_start");

static int scan(void)             // fills st.ap, strongest first; returns how many
{
    static wifi_ap_record_t ap[32];
    uint16_t n = 32;
    int k = 0;
    if (esp_wifi_scan_start(NULL, true) != ESP_OK || esp_wifi_scan_get_ap_records(&n, ap) != ESP_OK) return 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    memset(st.ap, 0, sizeof st.ap);
    for (int i = 0; i < n && k < (int)(sizeof st.ap / sizeof *st.ap); i++) {
        bool skip = !ap[i].ssid[0]; // hidden, or another access point of a network already listed
        for (int j = 0; j < k && !skip; j++) skip = !strcmp(st.ap[j].ssid, (char *)ap[i].ssid);
        if (skip) continue;
        snprintf(st.ap[k].ssid, sizeof st.ap[k].ssid, "%s", (char *)ap[i].ssid);
        st.ap[k].rssi = ap[i].rssi;
        st.ap[k++].open = ap[i].authmode == WIFI_AUTH_OPEN;
    }
    st.naps = k;
    xSemaphoreGive(lock);
    return k;
}
static void scan_nets(void)       // the same list for the phone's page
{
    size_t o = 0;
    int k = scan();
    nets[0] = 0;
    for (int i = 0; i < k; i++) {
        char e[200];
        form_html(st.ap[i].ssid, e, sizeof e);
        int w = snprintf(nets + o, sizeof nets - o, "<option value=\"%s\"%s>%s</option>", e, strcmp(st.ap[i].ssid, cfg.ssid) ? "" : " selected", e);
        if (w < 0 || o + w >= sizeof nets) { nets[o] = 0; break; }
        o += w;
    }
}
static esp_err_t send_page(httpd_req_t *r, const char *err)
{
    static const char *M[] = {"<!--ERR-->", "<!--NETS-->", "<!--TOKPH-->"};
    char e[200] = "";
    if (err) snprintf(e, sizeof e, "<p class=\"err\">%s</p>", err);
    const char *v[] = {e, nets, cfg.token[0] ? "Saved. Leave blank to keep it" : ""}, *p = page_start;
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    for (int i = 0; i < 3; i++) {
        const char *q = strstr(p, M[i]);
        if (!q) return ESP_FAIL;
        if (q > p) httpd_resp_send_chunk(r, p, q - p);
        if (*v[i]) httpd_resp_sendstr_chunk(r, v[i]);
        p = q + strlen(M[i]);
    }
    httpd_resp_sendstr_chunk(r, p);
    return httpd_resp_sendstr_chunk(r, NULL);
}
static esp_err_t get_page(httpd_req_t *r)
{
    if (!strcmp(r->uri, "/")) return send_page(r, st.problem[0] ? st.problem : NULL);
    httpd_resp_set_status(r, "302 Found"); // phones probe odd addresses to find a sign-in page
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    return httpd_resp_send(r, NULL, 0);
}
static esp_err_t post_save(httpd_req_t *r)
{
    static char b[1024];
    int n = 0;
    if (r->content_len >= sizeof b) return send_page(r, "That was too long. Please try again.");
    while (n < (int)r->content_len) {
        int k = httpd_req_recv(r, b + n, r->content_len - n);
        if (k == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (k <= 0) return ESP_FAIL;
        n += k;
    }
    b[n] = 0;
    store_cfg_t c = {0};
    form_get(b, "ssid", c.ssid, sizeof c.ssid);
    if (!strcmp(c.ssid, "*")) form_get(b, "other", c.ssid, sizeof c.ssid);
    bool ok = form_get(b, "pass", c.pass, sizeof c.pass);
    form_get(b, "token", c.token, sizeof c.token);
    memset(b, 0, sizeof b);
    form_trim(c.token);
    if (!c.ssid[0]) return send_page(r, "Choose your Wi-Fi network.");
    if (!ok || (c.pass[0] && strlen(c.pass) < 8)) return send_page(r, "Wi-Fi passwords have at least 8 characters.");
    if (!form_token_ok(c.token)) return send_page(r, "That doesn't look like a Tempest token. Copy only the token itself.");
    if (!c.pass[0] && !strcmp(c.ssid, cfg.ssid)) strcpy(c.pass, cfg.pass); // same network, blank: keep it
    if (!c.token[0]) strcpy(c.token, cfg.token);
    c.station = strcmp(c.token, cfg.token) ? 0 : cfg.station; // another account: its stations are different
    trial = c;
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr(r, "<!doctype html><meta name=viewport content=\"width=device-width,initial-scale=1\"><body style=\"font:20px/1.5 -apple-system,system-ui,sans-serif;max-width:460px;margin:40px auto;padding:0 20px\"><h1>Saved</h1><p>The display is connecting now. Look at its screen: if something is wrong, it will say so and show the code again.</p><p>You can close this page.</p>");
    form_saved = true;
    return ESP_OK;
}
static void dns_task(void *a)
{
    uint8_t b[320];
    while (dns_run) {
        struct sockaddr_in from;
        socklen_t fl = sizeof from;
        int n = recvfrom(dns_sock, b, 256, 0, (struct sockaddr *)&from, &fl);
        if (n < 17 || (b[2] & 0x80)) continue;
        int q = 12;
        while (q < n && b[q]) q += b[q] + 1; // past the name
        q += 5;
        if (q > n) continue;
        bool isA = b[q - 4] == 0 && b[q - 3] == 1;
        b[2] = 0x84; b[3] = 0; b[4] = 0; b[5] = 1; b[6] = 0; b[7] = isA; b[8] = b[9] = b[10] = b[11] = 0;
        if (isA) {
            static const uint8_t ans[] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 168, 4, 1};
            memcpy(b + q, ans, sizeof ans);
            q += sizeof ans;
        }
        sendto(dns_sock, b, q, 0, (struct sockaddr *)&from, fl);
    }
    close(dns_sock);
    dns_sock = -1;
    vTaskDelete(NULL);
}
static void portal_start(const char *problem)
{
    static const char AB[] = "abcdefghjkmnpqrstuvwxyz23456789"; // nothing easily confused
    char pw[12];
    ESP_LOGI(TAG, "Setup: starting (%s)", problem);
    got_ip = false;
    esp_wifi_disconnect();
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    wifi_config_t w = {.ap = {.ssid = AP_NAME, .ssid_len = strlen(AP_NAME), .channel = 1, .max_connection = 3, .authmode = WIFI_AUTH_WPA2_PSK}};
    for (int i = 0; i < 9; i++) pw[i] = i == 4 ? '-' : AB[esp_random() % (sizeof AB - 1)];
    pw[9] = 0;
    memcpy(w.ap.password, pw, 10);
    esp_wifi_set_config(WIFI_IF_AP, &w);
    vTaskDelay(pdMS_TO_TICKS(300));
    scan_nets();
    if (!nets[0]) { vTaskDelay(pdMS_TO_TICKS(500)); scan_nets(); } // before a phone joins, since scanning interrupts it

    httpd_config_t h = HTTPD_DEFAULT_CONFIG();
    h.uri_match_fn = httpd_uri_match_wildcard;
    h.lru_purge_enable = true;
    h.stack_size = 8192;
    form_saved = false;
    if (!web && httpd_start(&web, &h) == ESP_OK) {
        httpd_register_uri_handler(web, &(httpd_uri_t){.uri = "/save", .method = HTTP_POST, .handler = post_save});
        httpd_register_uri_handler(web, &(httpd_uri_t){.uri = "/*", .method = HTTP_GET, .handler = get_page});
    }
    if (dns_sock < 0) {
        dns_sock = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in me = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
        struct timeval tv = {.tv_sec = 1};
        setsockopt(dns_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        if (dns_sock >= 0 && !bind(dns_sock, (struct sockaddr *)&me, sizeof me)) {
            dns_run = true;
            xTaskCreate(dns_task, "dns", 3072, NULL, 4, NULL);
        }
    }
    WITH_LOCK(strcpy(st.ap_name, AP_NAME); strcpy(st.ap_pass, pw); snprintf(st.problem, sizeof st.problem, "%s", problem); st.mode = NET_SETUP);
}
static void portal_stop(void)
{
    if (web) httpd_stop(web);
    web = NULL;
    dns_run = false;
    WITH_LOCK(st.ap_pass[0] = 0);
    for (int i = 0; i < 20 && dns_sock >= 0; i++) vTaskDelay(pdMS_TO_TICKS(100));
    esp_wifi_set_mode(WIFI_MODE_STA);
}

/* ---------- internet ---------- */
static int get(const char *url, char **out) // HTTP status, or -1. Never logs the address: it can hold the token.
{
    *out = NULL;
    esp_http_client_config_t c = {.url = url, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 15000, .buffer_size = 4096, .buffer_size_tx = 1024,
                                  .user_agent = "tempest-display/" PROJECT_VERSION};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) return -1;
    int status = -1, n = 0, cap = 64 * 1024;
    if (esp_http_client_open(h, 0) == ESP_OK && esp_http_client_fetch_headers(h) >= 0) {
        status = esp_http_client_get_status_code(h);
        char *b = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
        while (b) {
            if (n + 8192 > cap) {
                char *g = cap < 1024 * 1024 ? heap_caps_realloc(b, cap * 2, MALLOC_CAP_SPIRAM) : NULL;
                if (!g) { free(b); b = NULL; break; }
                b = g;
                cap *= 2;
            }
            int k = esp_http_client_read(h, b + n, 4096);
            if (k < 0) { free(b); b = NULL; }
            if (k <= 0) break;
            n += k;
        }
        if (b && !esp_http_client_is_complete_data_received(h)) { free(b); b = NULL; }
        if (b) b[n] = 0; else status = -1;
        *out = b;
    }
    esp_http_client_cleanup(h);
    return status;
}
static void set_fc(fc_state_t s) { WITH_LOCK(st.fc = s); }
static bool station_known; // the account was checked since the token was last entered
static bool ask;           // on a new network: maybe the display moved to another station

static bool fetch_station(void)
{
    char url[200], *b;
    snprintf(url, sizeof url, API "/stations?token=%s", cfg.token);
    int s = get(url, &b), id = 0;
    if (s == 200 && b) {
        model_station_t l[8];
        int n = model_station_list(b, l, 8);
        WITH_LOCK(id = model_stations(b, cfg.station);
                  memset(st.station, 0, sizeof st.station);
                  st.nstations = n;
                  st.station_id = id;
                  for (int i = 0; i < n; i++) { st.station[i].id = l[i].id; memcpy(st.station[i].name, l[i].name, sizeof l[i].name); }
                  st.choose = n > 1 && (!cfg.station || ask));
        ask = false;
    }
    free(b);
    ESP_LOGI(TAG, "Stations: HTTP %d, %s", s, id ? "station found" : "no station");
    if (id) { station_known = true; return true; }
    set_fc(s == 401 || s == 403 ? FC_BAD_TOKEN : s == 200 ? FC_NO_STATION : s < 0 ? FC_NO_INTERNET : FC_ERROR);
    return false;
}
static bool fetch_forecast(void)
{
    char url[300], *b;
    model_saved_t m;
    if (!cfg.token[0]) { set_fc(FC_NO_TOKEN); return false; }
    if (!station_known && !fetch_station()) return false;
    WITH_LOCK(m = *model_peek());
    snprintf(url, sizeof url, API "/better_forecast?station_id=%d&units_temp=f&units_wind=mph&units_pressure=inhg&units_precip=in&units_distance=mi&token=%s", (int)m.station, cfg.token);
    int64_t t0 = up_ms();
    int s = get(url, &b);
    bool ok = false;
    if (s == 200 && b) WITH_LOCK(ok = model_forecast(b, time(NULL)));
    ESP_LOGI(TAG, "Forecast: HTTP %d, %u bytes, %s, %d ms", s, b ? (unsigned)strlen(b) : 0, ok ? "ok" : "not usable", (int)(up_ms() - t0));
    free(b);
    set_fc(ok ? FC_OK : s == 401 || s == 403 ? FC_BAD_TOKEN : s < 0 ? FC_NO_INTERNET : FC_ERROR);
    return ok;
}
static bool fetch_sky(void)
{
    char url[260], *b;
    model_saved_t m;
    WITH_LOCK(m = *model_peek());
    if (!m.lat && !m.lon) return false;
    // two decimals is about half a mile: plenty for clouds, and it doesn't give away the house
    snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&hourly=cloud_cover,wind_speed_10m&wind_speed_unit=mph&timeformat=unixtime&timezone=auto&forecast_days=3", m.lat, m.lon);
    int s = get(url, &b);
    bool ok = false;
    if (s == 200 && b) WITH_LOCK(ok = model_sky(b, time(NULL)));
    free(b);
    ESP_LOGI(TAG, "Night sky: HTTP %d, %s", s, ok ? "ok" : "not usable");
    return ok;
}

/* ---------- the hub's broadcasts ---------- */
static void hub_task(void *a)
{
    static char b[1500];
    int s = -1;
    bool heard = false;
    while (1) {
        if (s < 0) {
            s = socket(AF_INET, SOCK_DGRAM, 0);
            int on = 1;
            struct sockaddr_in me = {.sin_family = AF_INET, .sin_port = htons(50222), .sin_addr.s_addr = htonl(INADDR_ANY)};
            setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
            if (s < 0 || bind(s, (struct sockaddr *)&me, sizeof me)) {
                if (s >= 0) close(s);
                s = -1;
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }
        int n = recv(s, b, sizeof b, 0);
        if (n <= 0) { close(s); s = -1; vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        if (time(NULL) < 1700000000) { // the hub knows the time even without internet
            int64_t t = 0;
            WITH_LOCK(t = model_udp_time(b, n));
            if (t) settimeofday(&(struct timeval){.tv_sec = t}, NULL);
        }
        bool ok = false;
        if (time(NULL) > 1700000000) WITH_LOCK(ok = model_udp(b, n, time(NULL)));
        if (ok && !heard) { heard = true; ESP_LOGI(TAG, "Hub: receiving"); }
    }
}

/* ---------- the main loop ---------- */
static void net_task(void *a)
{
    enum { CONNECT, TRY, UP, DOWN, SETUP } s = SETUP;
    int64_t since = 0, next_upd = 0, next_fc = 0, next_sky = 0, next_save = 0, retry = 0;
    bool dirty = false, sntp = false, by_panel = false;
    model_saved_t keep;

    if (cfg.ssid[0]) { s = CONNECT; since = up_ms(); join(&cfg); }
    else portal_start("");
    while (1) {
        int64_t t = up_ms();
        if (want_setup) { want_setup = false; if (s != SETUP) { portal_start(""); s = SETUP; since = up_ms(); } }
        if (want_cancel) {
            want_cancel = false;
            if (s == SETUP && cfg.ssid[0]) { portal_stop(); WITH_LOCK(st.mode = NET_CONNECTING; st.problem[0] = 0); s = CONNECT; since = up_ms(); join(&cfg); }
        }
        if (want_scan) {
            want_scan = false;
            if (s != SETUP) {
                if (!got_ip) { esp_wifi_disconnect(); vTaskDelay(pdMS_TO_TICKS(200)); } // it can't look around while trying to connect
                if (!scan()) { vTaskDelay(pdMS_TO_TICKS(500)); scan(); }
                if (!got_ip) last_reason = WIFI_REASON_ASSOC_LEAVE; // then carry on trying
            }
            WITH_LOCK(st.scanning = false);
        }
        if (want_station) {
            want_station = false;
            station_known = false;
            store_cfg(&cfg);
            next_fc = next_sky = 0;
        }
        if (want_join) {
            want_join = false;
            if (s != SETUP) {
                WITH_LOCK(trial = panel; memset(&panel, 0, sizeof panel); strcpy(st.ssid, trial.ssid); st.mode = NET_CONNECTING);
                by_panel = true;
                join(&trial);
                since = up_ms();
                s = TRY;
            }
        }
        switch (s) {
        case SETUP:
            if (!form_saved) { // with working details saved, don't sit here forever if someone opens this and walks away
                wifi_sta_list_t l;
                if (esp_wifi_ap_get_sta_list(&l) == ESP_OK && l.num) since = t;
                if (cfg.ssid[0] && t - since > 600000) want_cancel = true;
                break;
            }
            form_saved = false;
            vTaskDelay(pdMS_TO_TICKS(1500)); // let the phone receive the reply
            portal_stop();
            WITH_LOCK(st.mode = NET_CONNECTING; st.problem[0] = 0; strcpy(st.ssid, trial.ssid));
            by_panel = false;
            join(&trial);
            since = up_ms();
            s = TRY;
            break;
        case TRY: // new details are kept only once they work
            if (got_ip) {
                bool other = strcmp(trial.token, cfg.token);
                if (strcmp(trial.ssid, cfg.ssid)) ask = other = true;
                WITH_LOCK(cfg = trial);
                store_cfg(&cfg);
                memset(&trial, 0, sizeof trial);
                if (other) station_known = false;
                WITH_LOCK(st.configured = true; st.fc = FC_WAIT; if (by_panel) st.join = JOIN_OK);
                next_fc = next_sky = 0;
            } else if (last_reason || t - since > 25000) {
                if (!wrong_password(last_reason) && t - since < 25000) { // could be a passing problem
                    if (t - since > 2000) { last_reason = 0; esp_wifi_connect(); vTaskDelay(pdMS_TO_TICKS(2500)); }
                    break;
                }
                const char *p = wrong_password(why) ? "That Wi-Fi password didn't work" : why == WIFI_REASON_NO_AP_FOUND ? "Couldn't find that network" : "Couldn't connect, try again";
                memset(&trial, 0, sizeof trial);
                WITH_LOCK(strcpy(st.ssid, cfg.ssid); snprintf(st.problem, sizeof st.problem, "%s", p); if (by_panel) st.join = JOIN_FAILED);
                if (by_panel) { join(&cfg); s = CONNECT; } // back to the network that worked
                else { portal_start(p); s = SETUP; }
                since = up_ms();
                break;
            } else break;
            /* fall through */
        case CONNECT:
        case DOWN:
            if (got_ip) {
                s = UP;
                ESP_LOGI(TAG, "Wi-Fi: connected");
                esp_wifi_set_ps(WIFI_PS_NONE); // power saving would miss many of the hub's broadcasts
                WITH_LOCK(st.mode = NET_ONLINE; strcpy(st.ssid, cfg.ssid));
                if (!sntp) { sntp = true; esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org"); esp_netif_sntp_init(&c); }
                next_fc = next_fc < t + 2000 ? next_fc : t + 2000;
            } else {
                if (s == CONNECT && t - since > 30000) { s = DOWN; WITH_LOCK(st.mode = NET_OFFLINE); }
                if (last_reason && t > retry) { ESP_LOGI(TAG, "Wi-Fi: trying again (reason %d)", last_reason); retry = t + 8000; last_reason = 0; esp_wifi_connect(); }
            }
            break;
        case UP: {
            if (!got_ip) { s = CONNECT; since = t; retry = t + 1000; WITH_LOCK(st.mode = NET_CONNECTING); break; }
            if (time(NULL) < 1700000000) break; // wait for the clock
            int live;
            WITH_LOCK(live = model_live_age(time(NULL)));
            bool hub = live >= 0 && live < 180;
            if (t >= next_fc || (!hub && st.fc == FC_OK && next_fc - t > 120000)) { // the hub is quiet: ask the internet more often
                bool ok = fetch_forecast();
                next_fc = up_ms() + (ok ? hub ? 1200000 : 120000 : st.fc == FC_BAD_TOKEN || st.fc == FC_NO_TOKEN || st.fc == FC_NO_STATION ? 600000 : 60000);
            }
            if (t >= next_sky) next_sky = up_ms() + (fetch_sky() ? 3600000 : 300000);
            break;
        }
        }
        if (t >= next_upd) {
            update_in_t u = {.online = s == UP, .enabled = updates_on, .quiet = !alert_open};
            int live;
            WITH_LOCK(live = model_live_age(time(NULL)); u.local_min = model_local_min(time(NULL), &u.local_day));
            u.healthy = s == UP && polls > 20 && (st.fc == FC_OK || (live >= 0 && live < 180));
            upd_t r = update_tick(&u);
            WITH_LOCK(st.upd = r; snprintf(st.upd_why, sizeof st.upd_why, "%s", update_why()));
            next_upd = up_ms() + 5000;
        }
        WITH_LOCK(dirty |= model_saved(&keep));
        if (dirty && t >= next_save) { dirty = false; next_save = t + 300000; store_model(&keep); }
        int rssi;
        if (s == UP && esp_wifi_sta_get_rssi(&rssi) == ESP_OK) WITH_LOCK(st.rssi = rssi);
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}

bool net_poll(net_view_t *v)
{
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    int64_t now = time(NULL);
    model_view(&v->wx, now);
    v->alert = model_alert(now, &v->strike_mi, &v->strike_min);
    st.hub_age = model_live_age(now);
    st.fc_age = model_fc_age(now);
    v->net = st;
    v->night = model_night(now);
    alert_open = v->alert == ALERT_OPEN;
    polls++;
    xSemaphoreGive(lock);
    return true;
}
void net_setup(bool on)
{
    if (!on) { want_cancel = true; return; }
    WITH_LOCK(st.mode = NET_SETUP; st.ap_pass[0] = st.problem[0] = 0); // say so at once; the network takes a few seconds
    want_setup = true;
}
void net_alert_ok(void) { WITH_LOCK(model_alert_ok()); }

void net_updates(bool on) { updates_on = on; }
void net_scan(void) { WITH_LOCK(st.scanning = true); want_scan = true; }
void net_join(const char *ssid, const char *pass)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    panel = cfg; // keeps the token and station
    snprintf(panel.ssid, sizeof panel.ssid, "%s", ssid);
    if (pass) snprintf(panel.pass, sizeof panel.pass, "%s", pass);
    st.join = JOIN_BUSY;
    st.problem[0] = 0;
    xSemaphoreGive(lock);
    want_join = true;
}
void net_station(int32_t id)
{
    bool same;
    WITH_LOCK(same = id == cfg.station; cfg.station = id; st.choose = false; if (!same) st.station_id = id);
    if (!same) want_station = true;
}

static void *big(size_t n) { return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT); }
void net_start(void)
{
    model_saved_t m;
    lock = xSemaphoreCreateMutex();
    cJSON_InitHooks(&(cJSON_Hooks){.malloc_fn = big, .free_fn = free}); // the forecast is large; keep fast memory for Wi-Fi
    model_init(store_load_model(&m) ? &m : NULL);
    st.configured = store_load_cfg(&cfg);
    strcpy(st.ssid, cfg.ssid);
    st.mode = NET_CONNECTING;
    st.hub_age = st.fc_age = -1;
    update_start();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(sta, "tempest-display");
    wifi_init_config_t c = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&c));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, on_event, NULL, NULL);
    esp_wifi_set_mode(WIFI_MODE_STA);
    ESP_ERROR_CHECK(esp_wifi_start());
    xTaskCreatePinnedToCore(hub_task, "hub", 6144, NULL, 4, NULL, 0);
    xTaskCreatePinnedToCore(net_task, "net", 14336, NULL, 3, NULL, 0);
}
