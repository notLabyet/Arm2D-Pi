#ifndef FLIGHT_MOTION_H
#define FLIGHT_MOTION_H
#include <stdint.h>
#include <stdbool.h>

/* Signed Q8 demands. Positive is right wing down, nose up, nose right. */
typedef struct {
    int16_t bank, pitch, rudder;
    bool valid, gun;       /* sampled levels */
    bool boost, missile;   /* one-frame events */
    uint16_t power_hold_ms; /* frame snapshot, zero outside shutdown warning */
} flight_input_t;

void flight_motion_reset(void);
bool flight_motion_sample(uint32_t now_ms, const int16_t raw[6]);
flight_input_t flight_motion_read(uint32_t now_ms);
#endif
