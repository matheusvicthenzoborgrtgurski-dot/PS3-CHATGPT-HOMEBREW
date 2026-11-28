#ifndef IO_KB_H
#define IO_KB_H
/* Host-side stand-in for PSL1GHT's io/kb.h (preview harness only).
 * Mirrors the subset source/input.c uses; no keyboard is ever reported. */
#include <ppu-types.h>

#define MAX_KEYBOARDS 127
#define MAX_KB_PORT_NUM 7
#define MAX_KEYCODES 62

#define KB_RAWDAT 0x8000U
#define KB_KEYPAD 0x4000U

#define KB_RAWKEY_ENTER 0x28
#define KB_RAWKEY_ESC 0x29
#define KB_RAWKEY_BS 0x2A
#define KB_RAWKEY_F4 0x3D
#define KB_RAWKEY_SPACE 0x2C
#define KB_RAWKEY_DELETE 0x4C
#define KB_RAWKEY_HOME 0x4A
#define KB_RAWKEY_END 0x4D
#define KB_RAWKEY_PAGE_UP 0x4B
#define KB_RAWKEY_PAGE_DOWN 0x4E
#define KB_RAWKEY_RIGHT_ARROW 0x4F
#define KB_RAWKEY_LEFT_ARROW 0x50
#define KB_RAWKEY_DOWN_ARROW 0x51
#define KB_RAWKEY_UP_ARROW 0x52
#define KB_RAWKEY_KPAD_ENTER 0x58

typedef struct KbLed {
    union {
        u32 leds;
        struct { u32 : 27; u32 kana : 1; u32 compose : 1; u32 scroll_lock : 1;
                 u32 caps_lock : 1; u32 num_lock : 1; } _KbLedS;
    } _KbLedU;
} KbLed;

typedef struct KbMkey {
    union {
        u32 mkeys;
        struct { u32 : 24; u32 r_win : 1; u32 r_alt : 1; u32 r_shift : 1;
                 u32 r_ctrl : 1; u32 l_win : 1; u32 l_alt : 1;
                 u32 l_shift : 1; u32 l_ctrl : 1; } _KbMkeyS;
    } _KbMkeyU;
} KbMkey;

typedef struct KbData {
    KbLed led;
    KbMkey mkey;
    s32 nb_keycode;
    u16 keycode[MAX_KEYCODES];
} KbData;

typedef enum KbRmode {
    KB_RMODE_INPUTCHAR = 0,
    KB_RMODE_PACKET = 1
} KbRmode;

typedef enum KbCodeType {
    KB_CODETYPE_RAW = 0,
    KB_CODETYPE_ASCII = 1
} KbCodeType;

typedef struct KbInfo {
    u32 max;
    u32 connected;
    u32 info;
    u8 status[MAX_KEYBOARDS];
} KbInfo;

static inline s32 ioKbInit(u32 max) { (void)max; return 0; }
static inline s32 ioKbEnd(void) { return 0; }
static inline s32 ioKbRead(u32 kb_no, KbData *data)
{
    (void)kb_no;
    (void)data;
    return 0;
}
static inline s32 ioKbSetReadMode(u32 kb_no, KbRmode mode)
{
    (void)kb_no;
    (void)mode;
    return 0;
}
static inline s32 ioKbSetCodeType(u32 kb_no, KbCodeType type)
{
    (void)kb_no;
    (void)type;
    return 0;
}
static inline s32 ioKbClearBuf(u32 kb_no) { (void)kb_no; return 0; }
static inline s32 ioKbGetInfo(KbInfo *info) { (void)info; return 0; }

#endif
