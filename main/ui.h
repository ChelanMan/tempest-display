#pragma once
#include "wx.h"

typedef struct { int bright, amber, white, tile; } ui_prefs_t;   // percent; the three color choices, 0..4
#define UI_PREFS_DEFAULT {80, 2, 2, 2}

typedef enum { NET_SETUP, NET_CONNECTING, NET_ONLINE, NET_OFFLINE } net_mode_t;
typedef enum { FC_WAIT, FC_OK, FC_NO_INTERNET, FC_BAD_TOKEN, FC_NO_TOKEN, FC_NO_STATION, FC_ERROR } fc_state_t;
typedef struct {
    net_mode_t mode;
    fc_state_t fc;
    bool configured;          // Wi-Fi details are saved
    int rssi, hub_age, fc_age; // dBm; seconds, -1 never
    char ssid[33], ap_name[24], ap_pass[12], problem[48];
} ui_net_t;

void ui_init(const ui_prefs_t *p, const char *version);
void ui_update(const wx_t *w);
void ui_net(const ui_net_t *n);
void ui_lightning(float miles, int min_ago, bool open);

// implemented by the board (main.c, net.c) or the desktop tests
void hal_brightness(int percent);
void hal_save(const ui_prefs_t *p);
void hal_setup(bool on);          // start or cancel phone setup
void hal_alert_ok(void);
