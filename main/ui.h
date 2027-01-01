#pragma once
#include "wx.h"
#include <stdint.h>

typedef struct { int bright, amber, white, tile, night, dim, update; } ui_prefs_t; // day %; the three color choices, 0..4; night %; dim at night; automatic updates. Add new ones at the end.
#define UI_PREFS_DEFAULT {80, 2, 2, 2, 30, 1, 1}

typedef enum { NET_SETUP, NET_CONNECTING, NET_ONLINE, NET_OFFLINE } net_mode_t;
typedef enum { UPD_WAIT, UPD_OFF, UPD_OK, UPD_READY, UPD_ERROR, UPD_GAVE_UP } upd_t;
typedef enum { JOIN_NONE, JOIN_BUSY, JOIN_OK, JOIN_FAILED } join_t;
typedef enum { FC_WAIT, FC_OK, FC_NO_INTERNET, FC_BAD_TOKEN, FC_NO_TOKEN, FC_NO_STATION, FC_ERROR } fc_state_t;
typedef struct {
    net_mode_t mode;
    fc_state_t fc;
    bool configured;          // Wi-Fi details are saved
    int rssi, hub_age, fc_age; // dBm; seconds, -1 never
    char ssid[33], ap_name[24], ap_pass[12], problem[48];
    upd_t upd;
    char upd_why[32]; // for UPD_ERROR
    join_t join;              // a network chosen on the panel
    bool scanning, choose;    // choose: ask which station to show
    int naps, nstations;
    struct { char ssid[33]; int8_t rssi; bool open; } ap[16];
    int32_t station_id;
    struct { int32_t id; char name[32]; } station[8];
} ui_net_t;

void ui_init(const ui_prefs_t *p, const char *version);
void ui_update(const wx_t *w);
void ui_net(const ui_net_t *n);
void ui_lightning(float miles, int min_ago, bool open);

// implemented by the board (main.c, net.c) or the desktop tests
void hal_preview(int percent);     // show this brightness for a moment, while a slider moves
void hal_save(const ui_prefs_t *p);
void hal_setup(bool on);          // start or cancel phone setup
void hal_alert_ok(void);
void hal_scan(void);              // look for networks
void hal_join(const char *ssid, const char *pass);
void hal_station(int32_t id);
