// Wi-Fi, phone setup, the hub's broadcasts and the internet services.
#pragma once
#include "model.h"
#include "ui.h"
typedef struct { wx_t wx; ui_net_t net; alert_t alert; float strike_mi; int strike_min; } net_view_t;
void net_start(void);
bool net_poll(net_view_t *v);   // for the screens; false if busy just now
void net_setup(bool on);        // start or cancel phone setup
void net_alert_ok(void);
