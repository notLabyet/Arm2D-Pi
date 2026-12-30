#ifndef FLIGHT_WORKER_H
#define FLIGHT_WORKER_H
#include "su27.h"

bool flight_bootsel_pressed(void);
#if FLIGHT_DUAL_CORE
void flight_worker_init(void);
bool flight_worker_active(void);
bool flight_worker_draw(void *dst, uint32_t stride, int x, int y, int w, int h);
#else
static inline void flight_worker_init(void) {}
static inline bool flight_worker_active(void) { return false; }
#define flight_worker_draw flight_draw
#endif
#endif
