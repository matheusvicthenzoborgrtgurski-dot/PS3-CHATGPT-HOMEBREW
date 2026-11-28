/*
 * PS3 CHATGPT - input
 *
 * Controller and USB keyboard polling.
 *
 * Both devices are read without blocking: every poll drains whatever the
 * system has queued since the previous call and returns translated events.
 * The Circle button is the only exit path, and it must be held continuously
 * for CIRCLE_HOLD_US before the application shuts down.
 */
#ifndef PS3_CHATGPT_INPUT_H
#define PS3_CHATGPT_INPUT_H

#include <ppu-types.h>

typedef enum {
    EV_NONE = 0,
    EV_TEXT,         /* 'codepoint' holds a Unicode code point to insert */
    EV_BACKSPACE,    /* Delete the character before the caret       */
    EV_DELETE,       /* Delete the character under the caret        */
    EV_HOME,         /* Start of the current line                   */
    EV_END,          /* End of the current line                     */
    EV_SUBMIT,       /* Enter: send the message                     */
    EV_NEWLINE,      /* Shift+Enter: insert a line break            */
    EV_UP,
    EV_DOWN,
    EV_LEFT,
    EV_RIGHT,
    EV_CONFIRM,      /* Cross                                       */
    EV_CANCEL,       /* Circle released before the hold completed   */
    EV_SQUARE,
    EV_TRIANGLE,
    EV_SCROLL_UP,
    EV_SCROLL_DOWN,
    EV_PAGE_UP,
    EV_PAGE_DOWN,
    EV_MOUSE_CLICK
} InputEventType;

typedef struct {
    InputEventType type;
    u32 codepoint;
    int x;
    int y;
} InputEvent;

/* Initialise the pad library. Never fails hard: a missing pad simply reports
 * as disconnected. */
void input_init(void);

/* Initialise the USB keyboard library. Called after the first frame is on
 * screen, so a keyboard problem can never stop the application from starting. */
void input_init_keyboard(void);

/* Release both libraries. */
void input_shutdown(void);

/* Drain pending input into 'events' (at most 'max' entries) and return how
 * many were produced. */
int input_poll(InputEvent *events, int max);

/* Hold progress for the Circle button, 0..100. */
int input_circle_percent(void);
int input_circle_progress(void);

/* Non-zero once Circle has been held for the full hold time. */
int input_quit_requested(void);

/* Pause input gathering while the XMB overlay owns the screen: the Circle
 * hold is cancelled and every button latch is released, so a press that spans
 * the menu cannot quit the application or stay latched on return. */
void input_pause(void);

/* Request a clean shutdown, e.g. from the XMB quit callback. */
void input_request_quit(void);

int input_keyboard_connected(void);
int input_pad_connected(void);
void input_init_mouse(int width, int height);
int input_mouse_connected(void);
int input_mouse_take_moved(void);
int input_mouse_x(void);
int input_mouse_y(void);

#endif /* PS3_CHATGPT_INPUT_H */
