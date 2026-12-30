/* SPDX-License-Identifier: Apache-2.0 */
#ifndef __ARM_2D_SCENE_BLACKHOLE_H__
#define __ARM_2D_SCENE_BLACKHOLE_H__
#include "arm_2d.h"
#if defined(RTE_Acceleration_Arm_2D_Helper_PFB)
#include "arm_2d_helper_scene.h"
#include "arm_2d_example_controls.h"
#ifdef __USER_SCENE_BLACKHOLE_IMPLEMENT__
#   undef __USER_SCENE_BLACKHOLE_IMPLEMENT__
#   define __ARM_2D_IMPL__
#endif
#ifdef __USER_SCENE_BLACKHOLE_INHERIT__
#   undef __USER_SCENE_BLACKHOLE_INHERIT__
#   define __ARM_2D_INHERIT__
#endif
#include "arm_2d_utils.h"

#define arm_2d_scene_blackhole_init(__DISP_ADAPTER_PTR, ...) \
    __arm_2d_scene_blackhole_init((__DISP_ADAPTER_PTR), (NULL, ##__VA_ARGS__))

typedef struct user_scene_blackhole_t user_scene_blackhole_t;
struct user_scene_blackhole_t {
    implement(arm_2d_scene_t);
ARM_PRIVATE(
    bool bUserAllocated;
    union {
        arm_2d_tile_t tTile;
        inherit(arm_generic_loader_t);
    } tBlackhole;
    uint32_t wReleaseSequence;
)
};
ARM_NONNULL(1)
user_scene_blackhole_t *__arm_2d_scene_blackhole_init(arm_2d_scene_player_t *ptDispAdapter,
                                                user_scene_blackhole_t *ptScene);
#endif
#endif
