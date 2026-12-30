/*
 * Copyright (c) 2009-2025 Arm Limited. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 * Adapted from the Arm-2D scene template for the RP2040 su27.
 */
#ifndef __ARM_2D_SCENE_SU27_H__
#define __ARM_2D_SCENE_SU27_H__

#include "user_generic_loader_3d.h"

#ifdef __USER_SCENE_SU27_IMPLEMENT__
#   define __ARM_2D_IMPL__
#elif defined(__USER_SCENE_SU27_INHERIT__)
#   define __ARM_2D_INHERIT__
#endif
#include "arm_2d_utils.h"

#define arm_2d_scene_su27_init(__ADAPTER, ...)    \
    __arm_2d_scene_su27_init((__ADAPTER), (NULL, ##__VA_ARGS__))

typedef struct user_scene_su27_t user_scene_su27_t;
struct user_scene_su27_t {
    implement(arm_2d_scene_t);
ARM_PRIVATE(
    ThD_sim_t tRenderer;
    uint32_t wStart, wIntervalStart, wShowStart;
    uint32_t wPrepareUs, wDrawUs;
    uint16_t hwFrames;
    bool bUserAllocated;
)
    volatile uint16_t hwFPSx10;      /* Watch in MDK, or tap GP9 then hold for 1s. */
    volatile arm_2d_err_t tError;
};

extern
ARM_NONNULL(1)
user_scene_su27_t *__arm_2d_scene_su27_init(
    arm_2d_scene_player_t *ptDispAdapter, user_scene_su27_t *ptScene);

#undef __USER_SCENE_SU27_IMPLEMENT__
#undef __USER_SCENE_SU27_INHERIT__
#endif
