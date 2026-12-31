// Settings kept in flash across restarts and power cuts.
#pragma once
#include "model.h"
#include "ui.h"
typedef struct { char ssid[33], pass[65], token[64]; int32_t station; } store_cfg_t;
void store_init(void);
void store_load_prefs(ui_prefs_t *p);
void store_prefs(const ui_prefs_t *p);
bool store_load_cfg(store_cfg_t *c);
bool store_cfg(const store_cfg_t *c);
bool store_load_model(model_saved_t *m);
typedef struct { char version[16]; int32_t tries; } store_upd_t; // an update that has been started
bool store_load_upd(store_upd_t *u);
void store_upd(const store_upd_t *u);
void store_model(const model_saved_t *m);
