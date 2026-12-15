#ifndef COCKPIT_H
#define COCKPIT_H

#include "corex.h"

enum { COCKPIT_W = 1024, COCKPIT_HGT = 600, COCKPIT_EXIT = 4, COCKPIT_DIAGNOSTICS = 5 };

typedef struct {
    float speed_kmh;
    float road_phase;
    float boot;
    float alert;
} CockpitMotion;

void cockpit_draw(uint32_t *pixels, const CorexStatus *status, int connected, unsigned frame);
void cockpit_draw_view(uint32_t *pixels, const CorexStatus *status, int connected,
                       CockpitMotion motion, int show_diagnostics);
int cockpit_hit(int x, int y);

#endif
