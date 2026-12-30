/* Crystal Mouse I2C0 setup from the original 3D demo. Only core 0 owns I2C.
 * Never issue a transaction in an Arm-2D callback. */
#include "qmi8658c_task.h"
#include "flight_motion.h"
#include "drv_QMI8658.h"
#include "hardware/gpio.h"

_Static_assert(ACCRANGE == 16 && GYRRANGE == 2048, "Check motion input scaling");
enum { SAMPLE_MS = 20, RETRY_MS = 3000 };
static uint32_t s_last_poll;
static bool s_present;
static bool s_slow_bus;
static unsigned s_failures;

uint8_t qmi8658c_init(void)
{
    i2c_init(I2C_PORT, QMI8658_I2C_BAUD_HZ);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);
    s_failures = 0;
    s_present = QMI8658A_Init() != 0;
    if (s_present) {
        flight_motion_reset();
        /* Keep the original 40 kHz probe. Switch to standard-mode for the
         * 12-byte samples. Fall back on the first failed burst. */
        if (!s_slow_bus) i2c_set_baudrate(I2C_PORT, 100000u);
    }
    return s_present;
}

void qmi8658c_task(uint32_t now_ms)
{
    if ((now_ms-s_last_poll) < (s_present ? SAMPLE_MS : RETRY_MS)) return;
    s_last_poll = now_ms;
    if (!s_present) {
        (void)qmi8658c_init();
        return;
    }
    int16_t raw[6];
    if (QMI8658A_ReadData(raw)) {
        s_failures = 0;
        (void)flight_motion_sample(now_ms, raw);
    } else {
        if (!s_slow_bus) {
            s_slow_bus = true;
            i2c_set_baudrate(I2C_PORT, QMI8658_I2C_BAUD_HZ);
        }
        if (++s_failures >= 5) {
            s_present = false;
            flight_motion_reset();
        }
    }
}
