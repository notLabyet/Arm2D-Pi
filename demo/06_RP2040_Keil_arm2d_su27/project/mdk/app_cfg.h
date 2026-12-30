#ifndef FLIGHT_APP_CFG_H
#define FLIGHT_APP_CFG_H

/* Keep assertion file names without the machine's SDK directory. */
#if defined(__clang__) && defined(__FILE_NAME__)
#   pragma clang diagnostic push
#   pragma clang diagnostic ignored "-Wbuiltin-macro-redefined"
#   define __FILE__ __FILE_NAME__
#   pragma clang diagnostic pop
#endif

/* Keep the Arm-2D scene and the loader local to the prism aperture. */
#define __GLCD_CFG_SCEEN_WIDTH__            240
#define __DISP0_CFG_SCEEN_WIDTH__           240
#define __DISP0_CFG_PFB_BLOCK_WIDTH__       240
/* Two buffers for DMA + one reserved for the generic loader. */
#define __DISP0_CFG_PFB_BLOCK_HEIGHT__      16
#define __DISP0_CFG_NAVIGATION_LAYER_MODE__ 0
#endif
