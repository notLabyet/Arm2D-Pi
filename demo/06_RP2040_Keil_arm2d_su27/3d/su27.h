/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SU27_H
#define SU27_H
#include "../application/flight_motion.h"

enum { FLIGHT_WIDTH=240, FLIGHT_HEIGHT=240, FLIGHT_ROWS=16, FOES=3 };
void flight_reset(void);
void flight_prepare(uint32_t elapsed_ms, flight_input_t input);
/* A frame is immutable after prepare. Each worker owns a disjoint X interval. */
bool flight_draw(void *dst, uint32_t stride_bytes, int x, int y, int w, int h);
#endif
