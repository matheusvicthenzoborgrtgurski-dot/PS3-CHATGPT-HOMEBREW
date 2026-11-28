#ifndef LV2_SYSTIME_H
#define LV2_SYSTIME_H
/* Host-side stand-in for PSL1GHT's lv2/systime.h (preview harness only).
 * Returns microseconds from the host monotonic clock. */
#include <time.h>
#include <ppu-types.h>

static inline u64 sysGetSystemTime(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);

    return (u64)ts.tv_sec * 1000000ULL + (u64)(ts.tv_nsec / 1000);
}

#endif
