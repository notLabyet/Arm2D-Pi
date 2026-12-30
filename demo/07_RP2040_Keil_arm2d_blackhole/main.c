/****************************************************************************
*  Copyright 2021 Gorgon Meducer                                            *
*                                                                           *
*  Licensed under the Apache License, Version 2.0 (the "License");          *
*  you may not use this file except in compliance with the License.         *
*  You may obtain a copy of the License at                                  *
*                                                                           *
*     http://www.apache.org/licenses/LICENSE-2.0                            *
*                                                                           *
*  Unless required by applicable law or agreed to in writing, software      *
*  distributed under the License is distributed on an "AS IS" BASIS,        *
*  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. *
*  See the License for the specific language governing permissions and      *
*  limitations under the License.                                           *
*                                                                           *
****************************************************************************/

/* Standalone entry point for the black hole scene. */
#include "platform/platform.h"
#include "arm_2d.h"
#include "arm_2d_helper.h"
#include "arm_2d_disp_adapters.h"
#include "arm_2d_scene_blackhole.h"
#include "qmi8658c_task.h"
#include "qmi8658_motion.h"
#include "power_key_service.h"
#include <string.h>

/* The display adapter uses memory-mapped Flash for virtual resources. */
uintptr_t __disp_adapter0_vres_get_asset_address(uintptr_t address,
                                                arm_2d_vres_t *resource)
{
    ARM_2D_UNUSED(resource);
    return address;
}

void __disp_adapter0_vres_read_memory(intptr_t obj, void *dst,
                                      uintptr_t address, size_t size)
{
    ARM_2D_UNUSED(obj);
    memcpy(dst, (const void *)address, size);
}

int main(void)
{
    power_key_init();
    platform_init();
    arm_2d_init();
    disp_adapter0_init();
    sleep_ms(500);
    const bool imu_ready = qmi8658c_init();
    if (imu_ready) {
        qmi8658_motion_init();
    }
    sleep_ms(10);
    arm_2d_scene_blackhole_init(&DISP0_ADAPTER);

    while (true) {
        const uint32_t now = get_system_ms();
        power_key_poll(now);
        if (imu_ready) {
            (void)qmi8658_motion_poll(now);
        }
        disp_adapter0_task();
    }
}
