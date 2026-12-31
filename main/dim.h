// How bright the screen should be. Pure logic, tested on a computer.
#pragma once
#include "ui.h"
#define DIM_TOUCH_MS 60000   // a touch brings back day brightness for this long
static inline int dim_target(const ui_prefs_t *p, float night, bool alert, bool touched)
{
    int low = p->night < p->bright ? p->night : p->bright; // night is never brighter than day
    if (!p->dim || alert || touched || night <= 0) return p->bright;
    return p->bright + (int)((low - p->bright) * (night < 1 ? night : 1) + (low < p->bright ? -0.5f : 0));
}
static inline int dim_step(int now, int target) { return target >= now ? target : now - target > 3 ? now - 3 : target; } // up at once, down gently
