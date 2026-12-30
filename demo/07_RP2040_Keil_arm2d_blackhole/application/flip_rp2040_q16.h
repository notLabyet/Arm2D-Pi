/* Synchronous RP2040 row dispatch extracted from the original FLIP worker. */
#ifndef BLACKHOLE_PARALLEL_H
#define BLACKHOLE_PARALLEL_H
#include <stdint.h>
#include "flip_config.h"

typedef void (*flip_parallel_sweep_fn_t)(void *context, int16_t firstX,
                                         int16_t endX, uint8_t colour);
/* Core 0 only. Returns after both halves finish; do not nest calls. */
void flip_parallel_sweep(flip_parallel_sweep_fn_t sweep, void *context,
                         int16_t endX, uint8_t colour);

#endif
