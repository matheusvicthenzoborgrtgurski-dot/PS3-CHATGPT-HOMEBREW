#ifndef IO_PAD_H
#define IO_PAD_H
/* Host-side stand-in for PSL1GHT's io/pad.h (preview harness only).
 * Mirrors the fields source/input.c reads; no device is present. */
#include <ppu-types.h>

#define MAX_PADS 7

typedef struct {
    u32 max;
    u32 connected;
    u32 info;
    u8 status[MAX_PADS];
} padInfo;

typedef struct {
    s32 len;
    unsigned int BTN_LEFT : 1;
    unsigned int BTN_DOWN : 1;
    unsigned int BTN_RIGHT : 1;
    unsigned int BTN_UP : 1;
    unsigned int BTN_START : 1;
    unsigned int BTN_R3 : 1;
    unsigned int BTN_L3 : 1;
    unsigned int BTN_SELECT : 1;
    unsigned int BTN_SQUARE : 1;
    unsigned int BTN_CROSS : 1;
    unsigned int BTN_CIRCLE : 1;
    unsigned int BTN_TRIANGLE : 1;
    unsigned int BTN_R1 : 1;
    unsigned int BTN_L1 : 1;
    unsigned int BTN_R2 : 1;
    unsigned int BTN_L2 : 1;
} padData;

static inline s32 ioPadInit(u32 max) { (void)max; return 0; }
static inline s32 ioPadEnd(void) { return 0; }
static inline s32 ioPadGetInfo(padInfo *info) { (void)info; return 0; }
static inline s32 ioPadGetData(u32 port, padData *data)
{
    (void)port;
    (void)data;
    return 0;
}

#endif
