/* Core 1 only touches the right part of the current VRES buffer.
 * No SDK calls on its hot path, no second scene, no interaction with PIO/DMA. */
#include "flight_worker.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#if FLIGHT_DUAL_CORE
#include "pico/multicore.h"

static _Alignas(8) uint32_t s_stack[1024];
static struct {
    uint8_t *dst;
    uint32_t stride;
    int y, h;
    bool ok;
    volatile uint32_t request, done;
} s_job;
static bool s_online;
static volatile bool s_ready;
enum { COL = FLIGHT_WIDTH / 2 };

/* The dedicated drawing core waits in SRAM between strips. No interrupts
 * are routed to this core and no job can start except by core 0 publishing
 * a new token. The BOOTSEL sampler depends on these invariants. */
__attribute__((noinline)) static void worker(void)
{
    (void)save_and_disable_interrupts();
    __dmb();
    s_ready=true;
    uint32_t seen = 0;
    for (;;) {
        while (s_job.request == seen) __wfe();
        __dmb();
        seen = s_job.request;
        s_job.ok = flight_draw(s_job.dst, s_job.stride, COL, s_job.y,
                             FLIGHT_WIDTH-COL, s_job.h);
        __dmb();
        s_job.done = seen;
        __sev();
    }
}

void flight_worker_init(void)
{
    /* Keil's ARM_LIB_STACK_ONE in the original linker script is only 512 B. */
    multicore_launch_core1_with_stack(worker, s_stack, sizeof s_stack);
    s_online = true;
}

bool flight_worker_active(void)
{
    return s_online;
}

bool flight_worker_draw(void *dst, uint32_t stride, int x, int y, int w, int h)
{
    if (!s_online || x || w != FLIGHT_WIDTH || !dst || stride < 2u*FLIGHT_WIDTH) {
        return flight_draw(dst, stride, x, y, w, h);
    }
    uint32_t token = s_job.request + 1;
    s_job.dst = (uint8_t *)dst + COL * 2;
    s_job.stride = stride;
    s_job.y = y;
    s_job.h = h;
    __dmb();
    s_job.request = token;
    __sev();
    bool ok = flight_draw(dst, stride, 0, y, COL, h);
    uint32_t start = time_us_32();
    while (s_job.done != token) {
        if ((uint32_t)(time_us_32() - start) > 100000u) {
            /* Never hand a live buffer back to Arm-2D while it is being written. */
            multicore_reset_core1();
            s_online = false;
            return ok && flight_draw(s_job.dst, stride, COL, y, w-COL, h);
        }
    }
    __dmb();
    return ok && s_job.ok;
}
#endif

/* BOOTSEL shares the active-low QSPI chip-select pad. The sampler and the
 * idle loop above must be linked into SRAM. The display DMA only reads the
 * SRAM PFB. Never sample during startup, rendering, or a core-1 reset. */
__attribute__((noinline)) bool flight_bootsel_pressed(void)
{
#if FLIGHT_DUAL_CORE
    if (!s_online || !s_ready || s_job.request!=s_job.done) return false;
#endif
    uint32_t irq=save_and_disable_interrupts();
    __dmb();
    io_rw_32 *ctrl=&ioqspi_hw->io[1].ctrl;
    uint32_t old=*ctrl;
    *ctrl=(old & ~IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS) |
        (IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_VALUE_DISABLE << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB);
    __asm volatile ("dsb" ::: "memory");
    uint32_t start=timer_hw->timerawl;
    while ((uint32_t)(timer_hw->timerawl-start)<6u) {}
    bool pressed=(sio_hw->gpio_hi_in & (1u<<1))==0;
    *ctrl=old;
    __asm volatile ("dsb" ::: "memory");
    restore_interrupts(irq);
    return pressed;
}
