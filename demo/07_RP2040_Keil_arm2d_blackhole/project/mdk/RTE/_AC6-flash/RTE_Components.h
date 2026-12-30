
/*
 * Auto generated Run-Time-Environment Configuration File
 *      *** Do not modify ! ***
 *
 * Project: 'template' 
 * Target:  'AC6-flash' 
 */

#ifndef RTE_COMPONENTS_H
#define RTE_COMPONENTS_H


/*
 * Define the Device Header File: 
 */
#define CMSIS_device_header "rp2040.h"

/* ARM::Acceleration:Arm-2D Extras:Controls:2.16.3 */
#define RTE_Acceleration_Arm_2D_Extra_Controls
/* ARM::Acceleration:Arm-2D Extras:LCD ASCII Printf:3.0.2 */
#define RTE_Acceleration_Arm_2D_Extra_LCD_printf
/* ARM::Acceleration:Arm-2D Extras:Loaders:5.6.12 */
#define RTE_Acceleration_Arm_2D_Extra_Loader
    #define RTE_Acceleration_Arm_2D_Extra_JPEG_Loader
    #define RTE_Acceleration_Arm_2D_Extra_QOI_Loader
    #define RTE_Acceleration_Arm_2D_Extra_LMSK_Loader
    #define RTE_Acceleration_Arm_2D_Extra_TJpgDec_Loader
    #define RTE_Acceleration_Arm_2D_Extra_ZJpgDec_Loader
    #define RTE_Acceleration_Arm_2D_Extra_FreeType_Loader
    #define RTE_Acceleration_Arm_2D_Extra_zhRGB565_Loader
/* ARM::Acceleration:Arm-2D Helper:Display Adapter:4.4.3 */
#define RTE_Acceleration_Arm_2D_Helper_Disp_Adapter0
    #define __RTE_ACCELERATION_ARM_2D_HELPER_DISP_ADAPTER0__  /* this macro is deprecated, please use the macro above in your code */

/* ARM::Acceleration:Arm-2D Helper:PFB:3.2.9 */
#define RTE_Acceleration_Arm_2D_Helper_PFB
/* ARM::Acceleration:Arm-2D:Alpha-Blending:1.3.0-dev */
#define RTE_Acceleration_Arm_2D_Alpha_Blending
/* ARM::Acceleration:Arm-2D:Core:1.3.0-dev */
#define RTE_Acceleration_Arm_2D
#define __RTE_ACCELERATION_ARM_2D__     /* this macro is deprecated, please use the macro above in your code */
/* ARM::Acceleration:Arm-2D:Filter:1.3.0-dev */
#define RTE_Acceleration_Arm_2D_Filter
/* ARM::Acceleration:Arm-2D:Transform:1.3.0-dev */
#define RTE_Acceleration_Arm_2D_Transform
/* ARM::CMSIS-Compiler:STDOUT:Event Recorder:1.1.0 */
#define RTE_CMSIS_Compiler_STDOUT                /* CMSIS-Compiler STDOUT */
        #define RTE_CMSIS_Compiler_STDOUT_Event_Recorder /* CMSIS-Compiler STDOUT: Event Recorder */
/* ARM::CMSIS-View:Event Recorder:DAP:1.6.0 */
#define RTE_CMSIS_View_EventRecorder
        #define RTE_CMSIS_View_EventRecorder_DAP
/* GorgonMeducer::Utilities:perf_counter:Core:Source:2.5.5-dev */
#define __PERF_COUNTER__ 1
/* RaspberryPi::Device:Pico SDK:1.5.1 */
#define RTE_Device_Pico_SDK     /* Device Pico-SDK */
/* RaspberryPi::Device:Startup:C Startup:1.1.0 */
#define RTE_Device_Startup_RP2040    /* Device Startup for RP2040 */


#endif /* RTE_COMPONENTS_H */
