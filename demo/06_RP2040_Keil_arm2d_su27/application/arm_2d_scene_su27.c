/*
 * Copyright (c) 2009-2025 Arm Limited. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 * Adapted from arm_2d_scene_0 and arm_2d_scene_gas_gauge.
 */
#define __USER_SCENE_SU27_IMPLEMENT__
#include "arm_2d_scene_su27.h"
#include "power_key.h"
#include "perf_counter.h"
#include "su27.h"
#include "hardware/timer.h"
#include "../platform/st7789_simple.h"

#undef this
#define this (*ptThis)

static void __on_scene_su27_load(arm_2d_scene_t *ptScene)
{
    user_scene_su27_t *ptThis = (user_scene_su27_t *)ptScene;
    flight_reset();
    this.wStart = get_system_ms();
    this.wShowStart = this.wStart - 16000u;
    this.wIntervalStart = time_us_32();
    ThD_sim_on_load(&this.tRenderer);
}

static void __on_scene_su27_frame_start(arm_2d_scene_t *ptScene)
{
    user_scene_su27_t *ptThis = (user_scene_su27_t *)ptScene;
    uint32_t now = get_system_ms();
    power_key_event_t event = power_key_take_event();
    if (event == POWER_KEY_MIRROR) {
        st7789_toggle_mirror();
    } else if (event == POWER_KEY_RECENTER) {
        this.wShowStart = now;
        flight_motion_reset();
    }
    this.tRenderer.hwShowFPS = now-this.wShowStart < 15000u ? this.hwFPSx10 : 0;
    this.tRenderer.wDrawUs = 0;
    uint32_t t0 = time_us_32();
    flight_input_t input = flight_motion_read(now);
    input.boost = event == POWER_KEY_BOOST;
    input.gun = power_key_firing();
    input.power_hold_ms = power_key_shutdown_ms();
    input.missile = event == POWER_KEY_MISSILE;
    ThD_sim_on_frame_start(&this.tRenderer, now - this.wStart, input);
    this.wPrepareUs += time_us_32()-t0;
}

static void __on_scene_su27_frame_complete(arm_2d_scene_t *ptScene)
{
    user_scene_su27_t *ptThis = (user_scene_su27_t *)ptScene;
    ThD_sim_on_frame_complete(&this.tRenderer);
    this.tError = this.tRenderer.tLastError;
    uint32_t now = time_us_32(), elapsed = now - this.wIntervalStart;
    this.wDrawUs += this.tRenderer.wDrawUs;
    this.hwFrames++;
    if (elapsed >= 1000000u) {
        this.hwFPSx10 = (this.hwFrames * 10000u + elapsed/2000u) / (elapsed/1000u);
        uint32_t denom = this.hwFrames*1000u;
        this.tRenderer.hwPrepareMs = (this.wPrepareUs+denom/2)/denom;
        this.tRenderer.hwDrawMs = (this.wDrawUs+denom/2)/denom;
        this.wPrepareUs = this.wDrawUs = 0;
        this.hwFrames = 0;
        this.wIntervalStart = now;
    }
}

static void __on_scene_su27_depose(arm_2d_scene_t *ptScene)
{
    user_scene_su27_t *ptThis = (user_scene_su27_t *)ptScene;
    ThD_sim_depose(&this.tRenderer);
    ptScene->ptPlayer = NULL;
    if (!this.bUserAllocated) {
        __arm_2d_free_scratch_memory(ARM_2D_MEM_TYPE_UNSPECIFIED, ptScene);
    }
}

static
IMPL_PFB_ON_DRAW(__pfb_draw_scene_su27_handler)
{
    user_scene_su27_t *ptThis = (user_scene_su27_t *)pTarget;
    arm_2d_canvas(ptTile, tCanvas) {
        arm_2d_align_centre(tCanvas, FLIGHT_WIDTH, FLIGHT_HEIGHT) {
            ThD_sim_show(&this.tRenderer, ptTile, &__centre_region, bIsNewFrame);
        }
    }
    ARM_2D_OP_WAIT_ASYNC();
    return arm_fsm_rt_cpl;
}

ARM_NONNULL(1)
user_scene_su27_t *__arm_2d_scene_su27_init(
    arm_2d_scene_player_t *ptDispAdapter, user_scene_su27_t *ptThis)
{
    bool allocated = (ptThis != NULL);
    if (!allocated) {
        ptThis = __arm_2d_allocate_scratch_memory(sizeof(user_scene_su27_t),
                        __alignof__(user_scene_su27_t), ARM_2D_MEM_TYPE_UNSPECIFIED);
        if (!ptThis) {
            return NULL;
        }
    }
    *ptThis = (user_scene_su27_t){
        .use_as__arm_2d_scene_t = {
            .tCanvas = {GLCD_COLOR_BLACK},
            .fnOnLoad = &__on_scene_su27_load,
            .fnScene = &__pfb_draw_scene_su27_handler,
            .fnOnFrameStart = &__on_scene_su27_frame_start,
            .fnOnFrameCPL = &__on_scene_su27_frame_complete,
            .fnDepose = &__on_scene_su27_depose,
            .bUseDirtyRegionHelper = false,
        },
        .bUserAllocated = allocated,
    };
    this.tError = ThD_sim_init(&this.tRenderer, &this.use_as__arm_2d_scene_t);
    if (this.tError != ARM_2D_ERR_NONE) {
        if (!allocated) {
            __arm_2d_free_scratch_memory(ARM_2D_MEM_TYPE_UNSPECIFIED, ptThis);
        }
        return NULL;
    }
    arm_2d_scene_player_append_scenes(ptDispAdapter, &this.use_as__arm_2d_scene_t, 1);
    return ptThis;
}
