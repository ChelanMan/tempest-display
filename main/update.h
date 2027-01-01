// Automatic updates: finds, checks and installs new releases, and goes back if one doesn't work.
#pragma once
#include "ui.h"
void update_start(void);  // once at startup, after store_init
typedef struct { bool online, healthy, enabled, quiet; int local_min, local_day; } update_in_t; // quiet: no alert on screen
upd_t update_tick(const update_in_t *in); // call often from the network task; a download blocks it for a minute or so
const char *update_why(void); // a few words about the last problem, for UPD_ERROR
