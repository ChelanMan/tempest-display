// Wi-Fi, phone setup, the hub's broadcasts and the internet services.
#pragma once
#include "model.h"
#include "ui.h"
typedef struct { wx_t wx; ui_net_t net; alert_t alert; float strike_mi; int strike_min; float night; } net_view_t; // night: see model_night
void net_start(void);
bool net_poll(net_view_t *v);   // for the screens; false if busy just now
void net_setup(bool on);        // start or cancel phone setup
void net_alert_ok(void);
void net_updates(bool on);      // automatic updates
void net_scan(void);
void net_join(const char *ssid, const char *pass); // pass NULL: the saved one
void net_station(int32_t id);
