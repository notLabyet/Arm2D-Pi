#ifndef AIRSPACE_H
#define AIRSPACE_H
#include "thd_raster.h"
#include "flight_sim.h"
void airspace_prepare(basis_t cam,int yaw,vec_t position);
void airspace_draw(const thd_tile_t *tile);
#endif
