/* QMI8658A, +/-16 g and +/-2048 dps. Neutral axes from the original
 * RP2040 scene. Project gravity instead of integrating a drifting heading. */
#include "flight_motion.h"
#include <stdlib.h>
#include <string.h>

enum { CALIB = 16, STALE_MS = 250 };
static struct {
    int32_t sum[6], neutral[6], gravity[3], last[3];
    int32_t right[3], up[3], bank, pitch, rudder;
    uint32_t last_ms;
    unsigned count;
} imu;

static int limit(int x, int bound)
{
    return x > bound ? bound : x < -bound ? -bound : x;
}

static int dead(int x, int zone)
{
    return x > zone ? x-zone : x < -zone ? x+zone : 0;
}

/* Q11 unit vectors. Only evaluated when a new neutral pose is acquired. */
static void normalize(int32_t v[3])
{
    int sum = 0;
    for (unsigned i=0; i<3; ++i) sum += v[i]*v[i];
    int root = 0;
    for (int bit=4096; bit; bit>>=1) {
        int n = root+bit;
        if (n*n <= sum) root = n;
    }
    if (root) for (unsigned i=0; i<3; ++i) v[i] = v[i]*2048/root;
}

static void reference_axes(void)
{
    int x = imu.neutral[0], y = imu.neutral[1], z = imu.neutral[2];
    /* Project AY onto the plane perpendicular to the starting gravity.
     * Near an upright Y axis, AZ supplies the missing sideways component. */
    if (x*x+z*z >= 800*800) {
        imu.up[0] = z;
        imu.up[2] = -x;
        imu.right[0] = -x*y/2048;
        imu.right[1] = (x*x+z*z)/2048;
        imu.right[2] = -z*y/2048;
    } else {
        imu.right[1] = z;
        imu.right[2] = -y;
        imu.up[0] = (y*y+z*z)/2048;
        imu.up[1] = -x*y/2048;
        imu.up[2] = -x*z/2048;
    }
    normalize(imu.right);
    normalize(imu.up);
}

static int tilt_on(const int32_t axis[3])
{
    int dot = 0;
    for (unsigned i=0; i<3; ++i) dot += (imu.gravity[i]-imu.neutral[i])*axis[i];
    return dot/2048;
}

void flight_motion_reset(void)
{
    memset(&imu, 0, sizeof imu);
}

bool flight_motion_sample(uint32_t ms, const int16_t raw[6])
{
    if (!raw) return false;
    uint32_t elapsed = ms - imu.last_ms;
    if (imu.count && elapsed == 0) return false;
    if (elapsed > STALE_MS) flight_motion_reset();

    int ax = raw[0], ay = raw[1], az = raw[2];
    uint32_t norm = (uint32_t)(ax*ax) + (uint32_t)(ay*ay) + (uint32_t)(az*az);
    if (norm == 0 || (ax == -1 && ay == -1 && az == -1)) return false;

    if (imu.count < CALIB) {
        /* Consecutive quiet samples. Each 1 g axis reads 2048 counts.
         * Moving the board during startup restarts the short averaging window. */
        bool quiet = norm > 1650u*1650u && norm < 2410u*2410u;
        for (unsigned k = 0; k < 3; ++k) {
            if (abs(raw[k+3]) > 144 ||
                (imu.count && abs(raw[k]-imu.last[k]) > 90)) quiet = false;
            imu.last[k] = raw[k];
        }
        if (!quiet) {
            flight_motion_reset();
            return false;
        }
        imu.last_ms = ms;
        for (unsigned k = 0; k < 6; ++k) imu.sum[k] += raw[k];
        if (++imu.count == CALIB) {
            for (unsigned k = 0; k < 6; ++k) imu.neutral[k] = imu.sum[k] / CALIB;
            for (unsigned k = 0; k < 3; ++k) imu.gravity[k] = imu.neutral[k];
            reference_axes();
        }
        return true;
    }

    imu.last_ms = ms;
    int dt = elapsed > 70 ? 70 : (int)elapsed;
    int jerk = 0;
    for (unsigned k=0; k<3; ++k) {
        jerk += abs(raw[k]-imu.last[k]);
        imu.last[k] = raw[k];
    }
    /* Reject linear jolts. 2048*sin(24 deg) is about 833 counts. */
    if (norm > 1530u*1530u && norm < 2550u*2550u && jerk < 1300) {
        for (unsigned k=0; k<3; ++k)
            imu.gravity[k] += (raw[k]-imu.gravity[k])*dt/(55+dt);
    }
    /* Direct-view steering reverses both lateral tilt and yaw trim. */
    imu.bank  = -limit(dead( tilt_on(imu.right),90)*256/740,256);
    imu.pitch = limit(dead(-tilt_on(imu.up),   84)*256/700,256);
    /* A short twist trims yaw even with wings level. Rate only, no drift. */
    int twist = -dead(raw[5]-imu.neutral[5], 52);
    if (imu.neutral[2] < 0) twist = -twist;
    imu.rudder += (limit(twist/5,256)-imu.rudder)*dt/(55+dt);
    return true;
}

flight_input_t flight_motion_read(uint32_t ms)
{
    if (imu.count < CALIB || ms-imu.last_ms >= STALE_MS)
        return (flight_input_t){0};
    return (flight_input_t){.bank=imu.bank,.pitch=imu.pitch,.rudder=imu.rudder,.valid=true};
}
