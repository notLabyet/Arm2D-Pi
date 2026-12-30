/*
 * Copyright (c) 2009-2025 Arm Limited. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 * Based on 02_RP2040_Keil-arm2d_3d. Frame state is immutable between
 * on_frame_start and on_frame_complete, even for out-of-order ROI requests.
 */
#define __GENERIC_LOADER_INHERIT__
#include "user_generic_loader_3d.h"
#include "arm_2d_disp_adapter_0.h"
#include "flight_worker.h"
#include "hardware/timer.h"
#include <string.h>

/* Adapter hooks for memory-mapped resources, as in the VRES example.
 * Keeping that example scene out of this target removes its asset bundle. */
uintptr_t __disp_adapter0_vres_get_asset_address(uintptr_t obj, arm_2d_vres_t *vres)
{
    ARM_2D_UNUSED(vres);
    return obj;
}

void __disp_adapter0_vres_read_memory(intptr_t obj, void *dst, uintptr_t address, size_t bytes)
{
    ARM_2D_UNUSED(obj);
    memcpy(dst, (const void *)address, bytes);
}

_Static_assert(__DISP0_CFG_COLOUR_DEPTH__ == 16, "RGB565 required");
_Static_assert(__DISP0_CFG_SCEEN_WIDTH__ == FLIGHT_WIDTH &&
               __DISP0_CFG_SCEEN_HEIGHT__ == FLIGHT_HEIGHT, "prism aperture mismatch");
_Static_assert(__DISP0_CFG_PFB_BLOCK_WIDTH__ == FLIGHT_WIDTH &&
               __DISP0_CFG_PFB_BLOCK_HEIGHT__ == FLIGHT_ROWS, "PFB / Z mismatch");
_Static_assert(__DISP0_CFG_VIRTUAL_RESOURCE_HELPER__ >= 2, "Reserve a loader PFB");

static arm_2d_err_t __ThD_sim_decoder_init(arm_generic_loader_t *ptObj)
{
    ARM_2D_UNUSED(ptObj);
    return ARM_2D_ERR_NONE;
}

/* Short-lived on-device readout. Core count, frames/s, then average
 * milliseconds in prepare + drawing, timed separately on core 0. */
static void show_stats(const ThD_sim_t *s, const arm_2d_region_t *r,
                       uint8_t *dst, uint32_t stride)
{
    static const uint8_t font[][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
        {7,4,4,4,7},{0,0,0,0,2},{7,4,6,4,4},{7,5,7,4,4},{7,4,7,1,7},
        {0,2,7,2,0},{5,7,7,5,5},{0}
    };
    int x0 = r->tLocation.iX, y0 = r->tLocation.iY;
    if (!s->hwShowFPS || y0 >= 38 || x0 >= 215) return;
    enum { C=10, DOT, F, P, S, PLUS, M, GAP };
    unsigned fps = s->hwShowFPS, a = s->hwPrepareMs, b = s->hwDrawMs;
    uint8_t line[] = {flight_worker_active() ? 2 : 1,C,GAP,
        fps>=100 ? fps/100%10 : GAP,fps/10%10,DOT,fps%10,GAP,F,P,S,GAP,
        a>=100 ? a/100%10 : GAP,a>=10 ? a/10%10 : GAP,a%10,PLUS,
        b>=100 ? b/100%10 : GAP,b>=10 ? b/10%10 : GAP,b%10,GAP,M,S};
    for (int y=0; y<r->tSize.iHeight && y+y0<36; ++y) {
        int row = y+y0-26;
        if (row < 0) continue;
        uint16_t *out = (uint16_t *)(dst+y*stride);
        for (int x=0; x<r->tSize.iWidth; ++x) {
            unsigned col = (unsigned)(x+x0-32)/2;
            if (col >= 4*sizeof(line)) continue;
            if (font[line[col/4]][row/2] & (4u >> (col%4))) out[x] = 0xffff;
            else out[x] = 0x08e5;
        }
    }
}

static arm_2d_err_t __ThD_sim_draw(arm_generic_loader_t *ptObj,
    arm_2d_region_t *ptROI, uint8_t *pchBuffer,
    uint32_t iTargetStrideInByte, uint_fast8_t chBitsPerPixel)
{
    ThD_sim_t *ptThis = (ThD_sim_t *)ptObj;
    uint32_t t0 = time_us_32();
    if (chBitsPerPixel != 16 || !ptROI ||
        !flight_worker_draw(pchBuffer, iTargetStrideInByte, ptROI->tLocation.iX,
                   ptROI->tLocation.iY, ptROI->tSize.iWidth, ptROI->tSize.iHeight)) {
        ptThis->tLastError = ARM_2D_ERR_INVALID_PARAM;
    } else {
        ptThis->wDrawUs += time_us_32()-t0;
        show_stats(ptThis,ptROI,pchBuffer,iTargetStrideInByte);
    }
    return ptThis->tLastError;
}

arm_2d_err_t ThD_sim_init(ThD_sim_t *ptThis, arm_2d_scene_t *ptScene)
{
    arm_generic_loader_cfg_t cfg = {
        .bUseHeapForVRES = false,
        .tColourInfo.chScheme = ARM_2D_COLOUR_RGB565,
        .bBlendWithBG = false,       /* The decoder covers every pixel. */
        .UserDecoder = {
            .fnDecoderInit = &__ThD_sim_decoder_init,
            .fnDecode = &__ThD_sim_draw,
        },
        .ptScene = ptScene,
    };
    ptThis->tLastError = arm_generic_loader_init(&ptThis->use_as__arm_generic_loader_t, &cfg);
    ptThis->tTile.tRegion.tSize = (arm_2d_size_t){FLIGHT_WIDTH, FLIGHT_HEIGHT};
    return ptThis->tLastError;
}

void ThD_sim_on_load(ThD_sim_t *ptThis)
{
    arm_generic_loader_on_load(&ptThis->use_as__arm_generic_loader_t);
}

void ThD_sim_on_frame_start(ThD_sim_t *ptThis, uint32_t ms, flight_input_t input)
{
    flight_prepare(ms, input);
    arm_generic_loader_on_frame_start(&ptThis->use_as__arm_generic_loader_t);
}

void ThD_sim_show(ThD_sim_t *ptThis, const arm_2d_tile_t *ptTile,
                  const arm_2d_region_t *ptRegion, bool bIsNewFrame)
{
    ARM_2D_UNUSED(bIsNewFrame);
    arm_2d_tile_copy_only(&ptThis->tTile, ptTile, ptRegion);
}

void ThD_sim_on_frame_complete(ThD_sim_t *ptThis)
{
    arm_generic_loader_on_frame_complete(&ptThis->use_as__arm_generic_loader_t);
}

void ThD_sim_depose(ThD_sim_t *ptThis)
{
    arm_generic_loader_depose(&ptThis->use_as__arm_generic_loader_t);
}
