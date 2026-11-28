#ifndef SYSUTIL_SYSUTIL_H
#define SYSUTIL_SYSUTIL_H
/* Host-side stand-in for PSL1GHT's sysutil/sysutil.h (preview harness only). */
#include <ppu-types.h>

#define SYSUTIL_EVENT_SLOT0 0
#define SYSUTIL_EVENT_SLOT1 1
#define SYSUTIL_EVENT_SLOT2 2
#define SYSUTIL_EVENT_SLOT3 3

#define SYSUTIL_EXIT_GAME 0x0101
#define SYSUTIL_DRAW_BEGIN 0x0121
#define SYSUTIL_DRAW_END 0x0122
#define SYSUTIL_MENU_OPEN 0x0131
#define SYSUTIL_MENU_CLOSE 0x0132

typedef void (*sysutilCallback)(u64 status, u64 param, void *usrdata);

static inline s32 sysUtilRegisterCallback(s32 slot, sysutilCallback cb, void *usrdata)
{
    (void)slot; (void)cb; (void)usrdata;
    return 0;
}
static inline s32 sysUtilUnregisterCallback(s32 slot) { (void)slot; return 0; }
static inline s32 sysUtilCheckCallback(void) { return 0; }

#endif
