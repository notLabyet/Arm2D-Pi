/* SPDX-License-Identifier: Apache-2.0
 * RP2040 / ST7789 board support from 02_RP2040_Keil-arm2d_3d. */
#include "platform/platform.h"
#include "power_key.h"
#include "flight_worker.h"
#include "qmi8658c_task.h"
#include "arm_2d_disp_adapters.h"
#include "arm_2d_scene_su27.h"

static user_scene_su27_t s_tSu27;

int main(void)
{
    /* Latch battery power before the clock settling delay and LCD reset. */
    power_key_init(0);
    platform_init();
    arm_2d_init();
    disp_adapter0_init();
    (void)qmi8658c_init();
    flight_worker_init();
    if (NULL == arm_2d_scene_su27_init(&DISP0_ADAPTER, &s_tSu27)) {
        panic("su27 init");
    }
    uint32_t last_bootsel=get_system_ms();
    for (;;) {
        uint32_t now = get_system_ms();
        power_key_poll(now);
        if (now-last_bootsel>=8u) {
            last_bootsel=now;
            power_key_bootsel_sample(now,flight_bootsel_pressed());
        }
        qmi8658c_task(now);
        disp_adapter0_task();
    }
}
