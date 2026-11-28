/*
 * PS3 CHATGPT - input
 *
 * Controller + USB keyboard polling for PSL1GHT.
 *
 * Controller: ioPadGetData() only reports a fresh snapshot when something
 * changed, and zero fills the structure otherwise. The button bits are
 * therefore latched per port and turned into press transitions, which keeps
 * a held Circle latched even though no new reports arrive while it is down.
 *
 * Keyboard: ioKbInit() + ioKbRead() are the PSL1GHT bindings for the system
 * keyboard library (libio, io/kb.h). The device is switched to character input
 * mode with ASCII codes, so the firmware performs the layout/shift mapping;
 * keys that have no ASCII representation arrive flagged with KB_RAWDAT and are
 * translated here. No keyboard is simulated: when none is plugged in,
 * input_keyboard_connected() reports 0 and no key events are produced.
 */
#include <stdio.h>
#include <string.h>

#include <lv2/systime.h>

#include <ppu-types.h>
#include <io/pad.h>
#include <io/kb.h>
#include <io/mouse.h>

#include "input.h"

#define PAD_PORTS      7
#define KB_PORTS       MAX_KB_PORT_NUM
#define MOUSE_PORTS    1
#define CIRCLE_HOLD_US 5000000ULL   /* 5 seconds */

/* Latch bits for the controller buttons that matter to the UI. */
#define LB_UP       (1u << 0)
#define LB_DOWN     (1u << 1)
#define LB_LEFT     (1u << 2)
#define LB_RIGHT    (1u << 3)
#define LB_CROSS    (1u << 4)
#define LB_CIRCLE   (1u << 5)
#define LB_SQUARE   (1u << 6)
#define LB_TRIANGLE (1u << 7)
#define LB_L1       (1u << 8)
#define LB_R1       (1u << 9)
#define LB_L2       (1u << 10)
#define LB_R2       (1u << 11)

static int g_pad_ready;
static int g_kb_ready;
static int g_pad_connected;
static int g_keyboard_connected;
static int g_mouse_ready;
static int g_mouse_connected;
static int g_mouse_moved;
static int g_mouse_x;
static int g_mouse_y;
static int g_mouse_width = 1;
static int g_mouse_height = 1;
static u8 g_mouse_buttons_previous;

static unsigned g_pad_latch[PAD_PORTS];

static int g_circle_active;
static int g_circle_percent;
static int g_circle_progress;
static u64 g_circle_start;
static int g_quit;

static int g_events_dropped;

static void push_event(InputEvent *events, int *count, int max,
                       InputEventType type)
{
    if (*count >= max) {
        g_events_dropped++;
        return;
    }

    events[*count].type = type;
    events[*count].codepoint = 0;
    events[*count].x = 0;
    events[*count].y = 0;
    (*count)++;
}

static void push_text(InputEvent *events, int *count, int max, u32 codepoint)
{
    if (*count >= max) {
        g_events_dropped++;
        return;
    }

    events[*count].type = EV_TEXT;
    events[*count].codepoint = codepoint;
    events[*count].x = 0;
    events[*count].y = 0;
    (*count)++;
}

static unsigned pad_bits(const padData *data)
{
    unsigned bits = 0;

    if (data->BTN_UP)       bits |= LB_UP;
    if (data->BTN_DOWN)     bits |= LB_DOWN;
    if (data->BTN_LEFT)     bits |= LB_LEFT;
    if (data->BTN_RIGHT)    bits |= LB_RIGHT;
    if (data->BTN_CROSS)    bits |= LB_CROSS;
    if (data->BTN_CIRCLE)   bits |= LB_CIRCLE;
    if (data->BTN_SQUARE)   bits |= LB_SQUARE;
    if (data->BTN_TRIANGLE) bits |= LB_TRIANGLE;
    if (data->BTN_L1)       bits |= LB_L1;
    if (data->BTN_R1)       bits |= LB_R1;
    if (data->BTN_L2)       bits |= LB_L2;
    if (data->BTN_R2)       bits |= LB_R2;

    return bits;
}

/* Emit one event for every button that went from released to pressed. */
static void pad_transitions(unsigned previous, unsigned current,
                            InputEvent *events, int *count, int max)
{
    unsigned pressed = current & ~previous;

    if (pressed & LB_UP)       push_event(events, count, max, EV_UP);
    if (pressed & LB_DOWN)     push_event(events, count, max, EV_DOWN);
    if (pressed & LB_LEFT)     push_event(events, count, max, EV_LEFT);
    if (pressed & LB_RIGHT)    push_event(events, count, max, EV_RIGHT);
    if (pressed & LB_CROSS)    push_event(events, count, max, EV_CONFIRM);
    if (pressed & LB_SQUARE)   push_event(events, count, max, EV_SQUARE);
    if (pressed & LB_TRIANGLE) push_event(events, count, max, EV_TRIANGLE);
    if (pressed & LB_L1)       push_event(events, count, max, EV_SCROLL_UP);
    if (pressed & LB_L2)       push_event(events, count, max, EV_PAGE_UP);
    if (pressed & LB_R1)       push_event(events, count, max, EV_SCROLL_DOWN);
    if (pressed & LB_R2)       push_event(events, count, max, EV_PAGE_DOWN);
}

static void poll_pad(InputEvent *events, int *count, int max)
{
    padInfo info;
    padData data;
    unsigned i;
    unsigned any_circle = 0;
    u64 now;

    if (!g_pad_ready)
        return;

    memset(&info, 0, sizeof(info));
    if (ioPadGetInfo(&info) != 0)
        return;

    g_pad_connected = 0;

    for (i = 0; i < PAD_PORTS; i++) {
        unsigned current;
        unsigned previous;

        if (info.status[i] == 0)
            continue;

        g_pad_connected = 1;

        memset(&data, 0, sizeof(data));
        if (ioPadGetData(i, &data) != 0)
            continue;

        /* len == 0 means "no new report", not "all buttons released". */
        if (data.len <= 0) {
            if (g_pad_latch[i] & LB_CIRCLE)
                any_circle = 1;
            continue;
        }

        current = pad_bits(&data);
        previous = g_pad_latch[i];
        g_pad_latch[i] = current;

        pad_transitions(previous, current, events, count, max);

        if (current & LB_CIRCLE)
            any_circle = 1;
    }

    /* Circle is the only way out: it must be held, not tapped. */
    now = (u64)sysGetSystemTime();

    if (any_circle) {
        if (!g_circle_active) {
            g_circle_active = 1;
            g_circle_start = now;
            g_circle_percent = 0;
            g_circle_progress = 0;
        }

        if (now > g_circle_start) {
            u64 held = now - g_circle_start;
            u64 progress = held * 1000ULL / CIRCLE_HOLD_US;

            g_circle_progress = progress > 1000 ? 1000 : (int)progress;
            g_circle_percent = g_circle_progress / 10;

            if (held >= CIRCLE_HOLD_US)
                g_quit = 1;
        }
    } else if (g_circle_active) {
        g_circle_active = 0;

        /* A short press cancels only after it actually started. */
        if (g_circle_percent < 100)
            push_event(events, count, max, EV_CANCEL);

        g_circle_percent = 0;
        g_circle_progress = 0;
    }
}

/* Translate a raw keyboard code (KB_RAWDAT flag stripped) into an event. */
static void kb_raw_code(u16 raw, int shift, int alt, InputEvent *events,
                        int *count, int max)
{
    switch (raw) {
    case KB_RAWKEY_ENTER:
    case KB_RAWKEY_KPAD_ENTER:
        push_event(events, count, max, shift ? EV_NEWLINE : EV_SUBMIT);
        break;
    case KB_RAWKEY_ESC:
        push_event(events, count, max, EV_CANCEL);
        break;
    case KB_RAWKEY_BS:
        push_event(events, count, max, EV_BACKSPACE);
        break;
    case KB_RAWKEY_DELETE:
        push_event(events, count, max, EV_DELETE);
        break;
    case KB_RAWKEY_SPACE:
        push_text(events, count, max, ' ');
        break;
    case KB_RAWKEY_UP_ARROW:
        push_event(events, count, max, EV_UP);
        break;
    case KB_RAWKEY_DOWN_ARROW:
        push_event(events, count, max, EV_DOWN);
        break;
    case KB_RAWKEY_LEFT_ARROW:
        push_event(events, count, max, EV_LEFT);
        break;
    case KB_RAWKEY_RIGHT_ARROW:
        push_event(events, count, max, EV_RIGHT);
        break;
    case KB_RAWKEY_PAGE_UP:
        push_event(events, count, max, EV_PAGE_UP);
        break;
    case KB_RAWKEY_PAGE_DOWN:
        push_event(events, count, max, EV_PAGE_DOWN);
        break;
    case KB_RAWKEY_HOME:
        push_event(events, count, max, EV_HOME);
        break;
    case KB_RAWKEY_END:
        push_event(events, count, max, EV_END);
        break;
    case KB_RAWKEY_F4:
        /* Alt+F4 asks for the same clean shutdown as the XMB quit request. */
        if (alt)
            input_request_quit();
        break;
    default:
        break;
    }
}

static void poll_keyboard(InputEvent *events, int *count, int max)
{
    KbInfo info;
    u32 port;

    if (!g_kb_ready) {
        g_keyboard_connected = 0;
        return;
    }

    memset(&info, 0, sizeof(info));
    if (ioKbGetInfo(&info) != 0) {
        g_keyboard_connected = 0;
        return;
    }

    g_keyboard_connected = info.connected > 0;

    for (port = 0; port < KB_PORTS; port++) {
        KbData data;
        u32 keys;
        int shift;
        int alt;
        s32 k;

        if (info.status[port] == 0)
            continue;

        memset(&data, 0, sizeof(data));
        if (ioKbRead(port, &data) != 0)
            continue;

        if (data.nb_keycode <= 0)
            continue;

        /* CELL_KB_MKEY_L_SHIFT / R_SHIFT and L_ALT / R_ALT. */
        keys = data.mkey._KbMkeyU.mkeys;
        shift = (keys & (0x02u | 0x20u)) != 0;
        alt = (keys & (0x04u | 0x40u)) != 0;

        for (k = 0; k < data.nb_keycode && k < MAX_KEYCODES; k++) {
            u16 code = data.keycode[k];
            u16 value;

            if (code == 0)
                continue;

            if (code & KB_RAWDAT) {
                kb_raw_code((u16)(code & ~KB_RAWDAT), shift, alt, events,
                            count, max);
                continue;
            }

            value = (u16)(code & ~KB_KEYPAD);

            if (value == 0x0D || value == 0x0A) {
                push_event(events, count, max,
                           shift ? EV_NEWLINE : EV_SUBMIT);
            } else if (value == 0x08 || value == 0x7F) {
                push_event(events, count, max, EV_BACKSPACE);
            } else if (value == 0x1B) {
                push_event(events, count, max, EV_CANCEL);
            } else if (value >= 0x20 && value != 0x7F) {
                /* ASCII stays as is; higher values are Latin-1 accents,
                 * which main.c encodes as UTF-8. */
                push_text(events, count, max, value);
            }
        }
    }
}

static int clamp_mouse(int value, int limit)
{
    if (value < 0)
        return 0;
    if (value >= limit)
        return limit - 1;
    return value;
}

void input_init_mouse(int width, int height)
{
    s32 rc;

    g_mouse_width = width > 0 ? width : 1;
    g_mouse_height = height > 0 ? height : 1;
    g_mouse_x = g_mouse_width / 2;
    g_mouse_y = g_mouse_height / 2;
    g_mouse_connected = 0;
    g_mouse_moved = 0;
    g_mouse_buttons_previous = 0;

    rc = ioMouseInit(MOUSE_PORTS);
    g_mouse_ready = (rc == 0);
    printf("input: ioMouseInit -> %s (rc=0x%08x)\n",
           g_mouse_ready ? "ok" : "unavailable", (unsigned)rc);
    fflush(stdout);

    g_mouse_buttons_previous = 0;
    if (g_mouse_ready)
        (void)ioMouseClearBuf(0);
}

static void poll_mouse(InputEvent *events, int *count, int max)
{
    mouseInfo info;
    mouseDataList list;
    int was_connected = g_mouse_connected;
    u32 i;
    u32 n;

    if (!g_mouse_ready) {
        g_mouse_connected = 0;
        return;
    }

    memset(&info, 0, sizeof(info));
    if (ioMouseGetInfo(&info) != 0 || info.connected == 0 ||
        info.status[0] == 0) {
        g_mouse_connected = 0;
        g_mouse_buttons_previous = 0;
        return;
    }

    g_mouse_connected = 1;
    if (!was_connected) {
        g_mouse_buttons_previous = 0;
        g_mouse_x = g_mouse_width / 2;
        g_mouse_y = g_mouse_height / 2;
        g_mouse_moved = 1;
    }

    /*
     * Drain the mouse packet queue instead of reading only its latest
     * snapshot. Some USB mice report a button transition in a packet where
     * the movement/update flag is clear; the old single-read path discarded
     * that click before checking buttons.
     */
    memset(&list, 0, sizeof(list));
    if (ioMouseGetDataList(0, &list) != 0)
        return;

    n = list.count;
    if (n > MOUSE_MAX_DATA_LIST)
        n = MOUSE_MAX_DATA_LIST;

    for (i = 0; i < n; i++) {
        mouseData *data = &list.list[i];
        u8 pressed;
        int next_x;
        int next_y;

        next_x = clamp_mouse(g_mouse_x + (int)data->x_axis * 2,
                             g_mouse_width);
        next_y = clamp_mouse(g_mouse_y + (int)data->y_axis * 2,
                             g_mouse_height);

        if (next_x != g_mouse_x || next_y != g_mouse_y) {
            g_mouse_x = next_x;
            g_mouse_y = next_y;
            g_mouse_moved = 1;
        }

        pressed = (u8)(data->buttons & (u8)~g_mouse_buttons_previous);

        /*
         * Treat either primary mouse button as a normal UI click:
         * bit 0 = left, bit 1 = right. This also supports mice whose
         * users naturally use the left button.
         */
        if ((pressed & 0x03u) != 0 && *count < max) {
            push_event(events, count, max, EV_MOUSE_CLICK);
            events[*count - 1].x = g_mouse_x;
            events[*count - 1].y = g_mouse_y;
        }

        g_mouse_buttons_previous = data->buttons;
    }
}

void input_init(void)
{
    memset(g_pad_latch, 0, sizeof(g_pad_latch));
    g_circle_active = 0;
    g_circle_percent = 0;
    g_circle_progress = 0;
    g_circle_start = 0;
    g_quit = 0;
    g_events_dropped = 0;
    g_keyboard_connected = 0;

    g_kb_ready = 0;
    g_pad_ready = (ioPadInit(PAD_PORTS) == 0);

    printf("input: ioPadInit -> %s\n", g_pad_ready ? "ok" : "failed");
    fflush(stdout);
}

void input_init_keyboard(void)
{
    u32 port;
    s32 rc;

    /* The keyboard is optional. Any failure here disables typing only; the
     * application keeps running with the controller. */
    rc = ioKbInit(MAX_KB_PORT_NUM);
    g_kb_ready = (rc == 0);

    printf("input: ioKbInit -> %s (rc=0x%08x)\n",
           g_kb_ready ? "ok" : "unavailable", (unsigned)rc);

    if (!g_kb_ready) {
        fflush(stdout);
        return;
    }

    for (port = 0; port < KB_PORTS; port++) {
        s32 mode = ioKbSetReadMode(port, KB_RMODE_INPUTCHAR);
        s32 type = ioKbSetCodeType(port, KB_CODETYPE_ASCII);

        (void)ioKbClearBuf(port);

        if (mode != 0 || type != 0) {
            /* Expected for ports without a keyboard attached. */
            printf("input: keyboard port %u not configured "
                   "(mode=0x%08x type=0x%08x)\n",
                   (unsigned)port, (unsigned)mode, (unsigned)type);
        }
    }

    printf("input: keyboard ready (%d attached)\n",
           g_keyboard_connected);
    fflush(stdout);
}

void input_shutdown(void)
{
    if (g_kb_ready) {
        (void)ioKbEnd();
        g_kb_ready = 0;
    }

    if (g_mouse_ready) {
        (void)ioMouseEnd();
        g_mouse_ready = 0;
    }

    if (g_pad_ready) {
        (void)ioPadEnd();
        g_pad_ready = 0;
    }
}

void input_pause(void)
{
    g_circle_active = 0;
    g_circle_percent = 0;
    g_circle_progress = 0;
    g_circle_start = 0;
    memset(g_pad_latch, 0, sizeof(g_pad_latch));
    if (g_mouse_ready)
        (void)ioMouseClearBuf(0);
}

int input_poll(InputEvent *events, int max)
{
    int count = 0;

    if (events == NULL || max <= 0)
        return 0;

    poll_pad(events, &count, max);
    poll_keyboard(events, &count, max);
    poll_mouse(events, &count, max);

    return count;
}

int input_circle_percent(void)
{
    return g_circle_percent;
}

int input_circle_progress(void)
{
    return g_circle_progress;
}

int input_quit_requested(void)
{
    return g_quit;
}

void input_request_quit(void)
{
    g_quit = 1;
}

int input_keyboard_connected(void)
{
    return g_keyboard_connected;
}

int input_pad_connected(void)
{
    return g_pad_connected;
}

int input_mouse_connected(void)
{
    return g_mouse_connected;
}

int input_mouse_take_moved(void)
{
    int moved = g_mouse_moved;
    g_mouse_moved = 0;
    return moved;
}

int input_mouse_x(void)
{
    return g_mouse_x;
}

int input_mouse_y(void)
{
    return g_mouse_y;
}
