#ifndef FLIGHT_HUD_H
#define FLIGHT_HUD_H
#include "thd_raster.h"
enum { AFT_W=76, AFT_H=26, AFT_X=82, AFT_Y=37 };
/* Half-pixel offsets from the optical axis, intensity in Q8. */
typedef struct { int dx,dy,gain; } lens_source_t;
void hud_prepare(const uint16_t *rear,lens_source_t sun,uint16_t power_hold_ms);
void hud_trails(const thd_tile_t *r);
void hud_effects(const thd_tile_t *r);
void hud_draw(const thd_tile_t *r);
#endif
