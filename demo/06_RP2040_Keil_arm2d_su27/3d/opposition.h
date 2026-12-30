/* SPDX-License-Identifier: Apache-2.0 */
#ifndef FLIGHT_OPPOSITION_H
#define FLIGHT_OPPOSITION_H
#include "flight_sim.h"

/* All counters run on the 20 ms simulation clock, never the PFB frame rate. */
enum { TAIL_LOCK_TICKS=90, INBOUND_TICKS=90, FLARE_COOLDOWN=400,
       GUN_AIM_TICKS=55, GUN_BURST_TICKS=18, GUN_COOLDOWN=80, GUN_SALVO=6 };
void opposition_reset(void);
bool opposition_tick(vec_t dp);   /* true only on the step the player takes a hit */
#endif
