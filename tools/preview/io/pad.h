#ifndef IO_PAD_H
#define IO_PAD_H
/* Host-side stand-in for PSL1GHT's io/pad.h (preview harness only). */
#include <ppu-types.h>

#define MAX_PADS 7

typedef struct {
    unsigned int status[MAX_PADS];
} padInfo;

typedef struct {
    unsigned int BTN_START;
    unsigned int BTN_CROSS;
    unsigned int BTN_CIRCLE;
    unsigned int BTN_UP;
    unsigned int BTN_DOWN;
    unsigned int BTN_LEFT;
    unsigned int BTN_RIGHT;
} padData;

static inline int ioPadInit(int max) { (void)max; return 0; }
static inline int ioPadEnd(void) { return 0; }
static inline int ioPadGetInfo(padInfo *info) { (void)info; return 0; }
static inline int ioPadGetData(unsigned int port, padData *data)
{
    (void)port;
    (void)data;
    return 0;
}

#endif
