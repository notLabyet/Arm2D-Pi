/* Original FLIP worker shared by advection and RGB565 rasterisation. */
#include "flip_rp2040_q16.h"
#if FLIP_MULTICORE_ENABLE
#include "pico/multicore.h"
#include "pico/sem.h"

/* Explicit stack avoids the MDK scatter file's legacy 512-byte core 1 stack.
 * No heap allocation or Arm-2D calls are made by this worker. */
static uint32_t s_wFlipCore1Stack[2048u / sizeof(uint32_t)]
    __attribute__((aligned(8)));
static semaphore_t s_tPressureWork;
static semaphore_t s_tPressureDone;
static bool s_bPressureWorkerStarted;
static struct {
    void *fluid;
    flip_parallel_sweep_fn_t sweep;
    int16_t endX;
    int16_t firstX;
    uint8_t colour;
} s_tPressureJob;

static void flip_pressure_core1(void)
{
    /* Keep the SDK FIFO available for flash lockout. */
    multicore_lockout_victim_init();
    sem_release(&s_tPressureDone);
    for (;;) {
        sem_acquire_blocking(&s_tPressureWork);
        s_tPressureJob.sweep(s_tPressureJob.fluid, s_tPressureJob.firstX,
                            s_tPressureJob.endX,
                            s_tPressureJob.colour);
        sem_release(&s_tPressureDone);
    }
}

static void flip_pressure_worker_init(void)
{
    if (s_bPressureWorkerStarted) return;
    sem_init(&s_tPressureWork, 0, 1);
    sem_init(&s_tPressureDone, 0, 1);
    multicore_launch_core1_with_stack(flip_pressure_core1,
                                     s_wFlipCore1Stack,
                                     sizeof(s_wFlipCore1Stack));
    sem_acquire_blocking(&s_tPressureDone);
    s_bPressureWorkerStarted = true;
}
#endif

/* Core 0 only. Wait for both row ranges before returning. */
void flip_parallel_sweep(flip_parallel_sweep_fn_t sweep, void *context,
                         int16_t endX, uint8_t colour)
{
#if FLIP_MULTICORE_ENABLE
    flip_pressure_worker_init();
    int16_t splitX = 1 + (endX - 1) / 2;
    s_tPressureJob.fluid = context;
    s_tPressureJob.sweep = sweep;
    s_tPressureJob.endX = endX;
    s_tPressureJob.firstX = splitX;
    s_tPressureJob.colour = colour;
    /* SDK semaphores publish the job and fence shared grid writes. */
    sem_release(&s_tPressureWork);
    sweep(context, 1, splitX, colour);
    sem_acquire_blocking(&s_tPressureDone);
#else
    sweep(context, 1, endX, colour);
#endif
}
