/*
 * Copyright (c) 2009-2025 Arm Limited. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 * Su27 variant of 02_RP2040_Keil-arm2d_3d/3d/user_generic_loader_3d.
 */
#ifndef FLIGHT_GENERIC_LOADER_3D_H
#define FLIGHT_GENERIC_LOADER_3D_H
#include "arm_2d_helper.h"
#include "arm_2d_example_loaders.h"
#include "su27.h"

typedef struct ThD_sim_t {
    union {
        arm_2d_tile_t tTile;
        inherit(arm_generic_loader_t);
    };
    arm_2d_err_t tLastError;
    uint32_t wDrawUs;
    uint16_t hwShowFPS, hwPrepareMs, hwDrawMs;
} ThD_sim_t;

arm_2d_err_t ThD_sim_init(ThD_sim_t *ptThis, arm_2d_scene_t *ptScene);
void ThD_sim_depose(ThD_sim_t *ptThis);
void ThD_sim_on_load(ThD_sim_t *ptThis);
void ThD_sim_on_frame_start(ThD_sim_t *ptThis, uint32_t ms, flight_input_t input);
void ThD_sim_on_frame_complete(ThD_sim_t *ptThis);
void ThD_sim_show(ThD_sim_t *ptThis, const arm_2d_tile_t *ptTile,
                  const arm_2d_region_t *ptRegion, bool bIsNewFrame);
#endif
