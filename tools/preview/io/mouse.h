#ifndef PREVIEW_IO_MOUSE_H
#define PREVIEW_IO_MOUSE_H
/* Host-side stand-in for PSL1GHT's io/mouse.h. No mouse is simulated. */
#include <ppu-types.h>
#define MAX_MICE 127
typedef struct {
    u32 max;
    u32 connected;
    u32 info;
    u16 vendor_id[MAX_MICE];
    u16 product_id[MAX_MICE];
    u8 status[MAX_MICE];
} mouseInfo;
typedef struct {
    u8 update;
    u8 buttons;
    s8 x_axis;
    s8 y_axis;
    s8 wheel;
    s8 tilt;
} mouseData;
static inline s32 ioMouseInit(u32 max) { (void)max; return -1; }
static inline s32 ioMouseEnd(void) { return 0; }
static inline s32 ioMouseClearBuf(u32 port) { (void)port; return 0; }
static inline s32 ioMouseGetInfo(mouseInfo *info) { (void)info; return -1; }
static inline s32 ioMouseGetData(u32 port, mouseData *data)
{ (void)port; (void)data; return -1; }
#endif
