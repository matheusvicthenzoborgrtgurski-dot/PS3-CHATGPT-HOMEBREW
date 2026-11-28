/*
 * PS3 CHATGPT - Fase 0
 *
 * Boot test: shows
 *
 *     PS3 CHATGPT - SYSTEM ONLINE
 *
 * on a PS3 Super Slim running HFW 4.93 with HEN enabled.
 *
 * This phase is intentionally offline: no network, no AI API, no credentials.
 * Text is drawn with an embedded 5x7 bitmap font directly into the RSX
 * framebuffer, so the package has no external assets besides ICON0.PNG.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <lv2/systime.h>

#include <ppu-types.h>
#include <io/pad.h>
#include <sysutil/sysutil.h>

#include "fb.h"

/* ------------------------------------------------------------------------- */
/* Palette (XRGB)                                                            */
/* ------------------------------------------------------------------------- */
#define COL_BG_A      0x00100820u
#define COL_BG_B      0x00060312u
#define COL_WHITE     0x00F4EFFFu
#define COL_CYAN      0x00B56CFFu
#define COL_DIM       0x007D6699u
#define COL_GLOW      0x003A145Au
#define COL_GREEN     0x007BFFB0u
#define COL_AMBER     0x00D69AFFu
#define COL_PANEL     0x00241638u
/* Number of controller ports initialised with ioPadInit(); padInfo/
 * padData arrays are MAX_PADS (127) entries wide. */
#define PAD_PORTS     7

typedef struct {
    u32 *pixels;
    int width;
    int height;
} Canvas;

/* ------------------------------------------------------------------------- */
/* 5x7 bitmap font: one byte per row, bits 4..0 from left to right           */
/* ------------------------------------------------------------------------- */
static const char FONT_INDEX[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-.:/!?";

static const unsigned char FONT_GLYPHS[][7] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* space */
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, /* 0 */
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, /* 1 */
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, /* 2 */
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, /* 3 */
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, /* 4 */
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, /* 5 */
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, /* 6 */
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, /* 7 */
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, /* 8 */
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, /* 9 */
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, /* A */
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, /* B */
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, /* C */
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}, /* D */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, /* E */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, /* F */
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, /* G */
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, /* H */
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, /* I */
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, /* J */
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, /* K */
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, /* L */
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, /* M */
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, /* N */
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, /* O */
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, /* P */
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, /* Q */
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, /* R */
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, /* S */
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, /* T */
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, /* U */
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, /* V */
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, /* W */
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, /* X */
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, /* Y */
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, /* Z */
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, /* - */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, /* . */
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, /* : */
    {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}, /* / */
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}, /* ! */
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}, /* ? */
};

#define GLYPH_W 5
#define GLYPH_H 7
#define GLYPH_ADV 6 /* 5 columns + 1 space */

/* ------------------------------------------------------------------------- */
/* Drawing primitives                                                        */
/* ------------------------------------------------------------------------- */
static inline void put_pixel(Canvas *c, int x, int y, u32 color)
{
    if ((unsigned)x < (unsigned)c->width && (unsigned)y < (unsigned)c->height)
        c->pixels[y * c->width + x] = color;
}

static void fill_rect(Canvas *c, int x, int y, int w, int h, u32 color)
{
    int ix, iy;

    for (iy = y; iy < y + h; iy++) {
        if ((unsigned)iy >= (unsigned)c->height)
            continue;
        for (ix = x; ix < x + w; ix++) {
            if ((unsigned)ix >= (unsigned)c->width)
                continue;
            c->pixels[iy * c->width + ix] = color;
        }
    }
}

/* A 5x7 glyph rendered as scale x scale blocks per font pixel. */
static void draw_glyph(Canvas *c, int x, int y, int scale, u32 color, int glyph)
{
    int row, col;

    for (row = 0; row < GLYPH_H; row++) {
        unsigned char bits = FONT_GLYPHS[glyph][row];
        for (col = 0; col < GLYPH_W; col++) {
            if (bits & (0x10 >> col))
                fill_rect(c, x + col * scale, y + row * scale, scale, scale, color);
        }
    }
}

static int glyph_for_char(int cp)
{
    const char *p;

    /* Only printable ASCII is in the font; anything else (including the em
     * dash, handled separately) is drawn as a blank. */
    if (cp < 0x20 || cp > 0x7E)
        return 0;

    if (cp >= 'a' && cp <= 'z')
        cp = cp - 'a' + 'A';

    p = strchr(FONT_INDEX, (char)cp);
    if (p == NULL)
        return 0; /* space */
    return (int)(p - FONT_INDEX);
}

#define CODEPOINT_EM_DASH 0x2014

/* Decode one UTF-8 sequence and advance the cursor past it. Unknown or
 * malformed sequences return -1. */
static int decode_char(const char **sp)
{
    const unsigned char *s = (const unsigned char *)*sp;
    int cp;

    if (s[0] < 0x80) {
        *sp += 1;
        return s[0];
    }
    if ((s[0] & 0xE0) == 0xC0) {
        *sp += (s[1] != 0) ? 2 : 1;
        return -1;
    }
    if ((s[0] & 0xF0) == 0xE0) {
        if (s[1] == 0 || s[2] == 0) {
            *sp += 1;
            return -1;
        }
        cp = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *sp += 3;
        return cp;
    }
    *sp += 1;
    return -1;
}

/* Cell width in font units for a decoded character. */
static int glyph_units(int cp)
{
    return (cp == CODEPOINT_EM_DASH) ? GLYPH_ADV + 4 : GLYPH_ADV;
}

/*
 * Draw text and return the advance in pixels.
 *
 * The em dash of "PS3 CHATGPT - SYSTEM ONLINE" is drawn as a wider bar so it
 * reads as a dash rather than a hyphen; everything else goes through the
 * 5x7 bitmap font.
 */
static int draw_text(Canvas *c, int x, int y, int scale, u32 color, const char *s)
{
    int cx = x;

    while (*s != '\0') {
        int cp = decode_char(&s);

        if (cp == CODEPOINT_EM_DASH)
            fill_rect(c, cx, y + 3 * scale, (GLYPH_ADV + 3) * scale, scale, color);
        else if (cp > 0)
            draw_glyph(c, cx, y, scale, color, glyph_for_char(cp));

        cx += glyph_units(cp) * scale;
    }

    return cx - x;
}

static int text_width(const char *s, int scale)
{
    int units = 0;

    while (*s != '\0')
        units += glyph_units(decode_char(&s));

    if (units <= 0)
        return 0;
    /* No trailing inter-glyph gap on the last character. */
    return (units - 1) * scale;
}

static void fill_background(Canvas *c);
static void draw_frame(Canvas *c);
static void draw_credits(Canvas *c, unsigned frame, int freetype_ok)
{
    const char *title = "PS3 CHATGPT";
    const char *name = "MATHEUS VITCHENZO";
    const char *role = "PROJECT CREATOR";
    const char *assistant = "OPENAI CHATGPT";
    const char *credit = "PROGRAMMING ASSISTANT";
    const char *tagline = "A PROJECT BUILT WITH CREATIVITY";

    int scale = c->height / 180;
    int center = c->width / 2;
    int y = c->height / 5;
    int blink = (frame / 20) % 2;

    if (scale < 2)
        scale = 2;

    fill_background(c);
    draw_frame(c);

    {
    int title_size = 36;
    int title_width = fb_freetype_draw_text(
        c->pixels,
        c->width,
        c->height,
        0,
        y,
        title_size,
        COL_CYAN,
        title
    );

    if (title_width > 0) {
        int title_x = center - title_width / 2;

        /* Redraw the title centered using FreeType. */
        fb_freetype_draw_text(
            c->pixels,
            c->width,
            c->height,
            title_x,
            y,
            title_size,
            COL_CYAN,
            title
        );
    } else {
        draw_text(c, center - text_width(title, scale) / 2,
                  y, scale, COL_CYAN, title);
    }
}

    y += 12 * scale;

    draw_text(c, center - text_width(name, scale) / 2,
              y, scale, COL_WHITE, name);

    y += 9 * scale;

    draw_text(c, center - text_width(role, scale) / 2,
              y, scale, COL_DIM, role);

    y += 13 * scale;

    draw_text(c, center - text_width(assistant, scale) / 2,
              y, scale, COL_CYAN, assistant);

    y += 9 * scale;

    draw_text(c, center - text_width(credit, scale) / 2,
              y, scale, COL_DIM, credit);

    y += 15 * scale;

    draw_text(c, center - text_width(tagline, scale) / 2,
              y, scale, COL_WHITE, tagline);
    {
    const char *ft_status = freetype_ok
        ? "FREETYPE RUNTIME OK"
        : "FREETYPE TEST FAILED";

    u32 ft_color = freetype_ok ? COL_GREEN : COL_AMBER;
    int ft_scale = scale > 2 ? 2 : scale;

    y += 12 * scale;

    draw_text(c, center - text_width(ft_status, ft_scale) / 2,
              y, ft_scale, ft_color, ft_status);
    }
    if (blink)
        fill_rect(c, center - 3 * scale, c->height - 70,
                  6 * scale, 3 * scale, COL_CYAN);
}
/* ------------------------------------------------------------------------- */
/* Screen                                                                    */
/* ------------------------------------------------------------------------- */
static void fill_background(Canvas *c)
{
    int y, x;

    for (y = 0; y < c->height; y++) {
        int t = c->height > 1 ? (y * 255) / (c->height - 1) : 0;
        int r = 4 + (t * 4) / 255;
        int g = 7 + (t * 9) / 255;
        int b = 11 + (t * 14) / 255;
        u32 color = ((u32)r << 16) | ((u32)g << 8) | (u32)b;
        u32 scan = (((u32)(r * 2 / 3)) << 16) | (((u32)(g * 2 / 3)) << 8) |
                   (u32)(b * 2 / 3);

        for (x = 0; x < c->width; x++)
            c->pixels[y * c->width + x] = (y % 3 == 0) ? scan : color;
    }
}

static void draw_frame(Canvas *c)
{
    int margin = c->width / 40;
    int len = c->width / 20;
    int thick = c->height > 700 ? 2 : 1;

    if (margin < 8)
        margin = 8;

    /* Outer bracket frame: four corner ticks instead of a heavy border. */
    fill_rect(c, margin, margin, len, thick, COL_PANEL);
    fill_rect(c, margin, margin, thick, len, COL_PANEL);
    fill_rect(c, c->width - margin - len, margin, len, thick, COL_PANEL);
    fill_rect(c, c->width - margin - thick, margin, thick, len, COL_PANEL);
    fill_rect(c, margin, c->height - margin - thick, len, thick, COL_PANEL);
    fill_rect(c, margin, c->height - margin - len, thick, len, COL_PANEL);
    fill_rect(c, c->width - margin - len, c->height - margin - thick, len, thick, COL_PANEL);
    fill_rect(c, c->width - margin - thick, c->height - margin - len, thick, len, COL_PANEL);
}

static void render(Canvas *c, unsigned frame)
{
    static const char MAIN_LINE[] = "PS3 CHATGPT \xE2\x80\x94 SYSTEM ONLINE";
    static const char SUBTITLE[] = "PHASE 0 - BOOT VERIFICATION COMPLETE";
    static const char FOOTER_LEFT[] = "HEN 4.93 / HFW - PS3 SUPER SLIM";
    static const char FOOTER_RIGHT[] = "START PARA SAIR";

    int margin, small, sub_scale, main_scale, line_w, line_y, sub_y, foot_y;
    int blink;

    fill_background(c);
    draw_frame(c);

    margin = c->width / 40;
    if (margin < 8)
        margin = 8;

    /* Header row */
    small = c->height / 360;
    if (small < 1)
        small = 1;
    draw_text(c, margin, margin, small, COL_DIM, "PS3 CHATGPT // HOMEBREW");

    {
        const char *tag = "PHASE 0";
        int w = text_width(tag, small);
        draw_text(c, c->width - margin - w, margin, small, COL_AMBER, tag);
    }

    /* Main statement, sized so it always fits the screen width. */
    main_scale = (c->width * 88 / 100) / text_width(MAIN_LINE, 1);
    if (main_scale < 2)
        main_scale = 2;
    line_w = text_width(MAIN_LINE, main_scale);
    line_y = c->height / 2 - (GLYPH_H * main_scale) / 2 - c->height / 18;

    /* Soft glow pass, then the crisp pass on top. */
    draw_text(c, (c->width - line_w) / 2 + main_scale, line_y + main_scale,
              main_scale, COL_GLOW, MAIN_LINE);
    draw_text(c, (c->width - line_w) / 2, line_y, main_scale, COL_WHITE, MAIN_LINE);

    /* Separator */
    fill_rect(c, (c->width - line_w) / 2, line_y + GLYPH_H * main_scale + 3 * main_scale,
              line_w, main_scale / 2 > 0 ? main_scale / 2 : 1, COL_CYAN);

    /* Status row */
    sub_scale = main_scale / 3;
    if (sub_scale < 2)
        sub_scale = 2;
    sub_y = line_y + GLYPH_H * main_scale + 7 * main_scale;

    /* Status LED, immediately left of the centred subtitle. */
    {
        int sw = text_width(SUBTITLE, sub_scale);
        int sx = (c->width - sw) / 2;

        fill_rect(c, sx - 10 * sub_scale, sub_y + sub_scale, 4 * sub_scale,
                  4 * sub_scale, COL_GREEN);
        draw_text(c, sx, sub_y, sub_scale, COL_CYAN, SUBTITLE);
    }

    /* Blinking cursor under the status row. */
    blink = (int)((frame / 30) % 2);
    if (blink) {
        int cw = 4 * sub_scale;
        fill_rect(c, (c->width - cw) / 2, sub_y + 9 * sub_scale, cw, 2 * sub_scale,
                  COL_CYAN);
    }

    /* Footer */
    foot_y = c->height - margin - GLYPH_H * small;
    draw_text(c, margin, foot_y, small, COL_DIM, FOOTER_LEFT);
    {
        int w = text_width(FOOTER_RIGHT, small);
        draw_text(c, c->width - margin - w, foot_y, small, COL_DIM, FOOTER_RIGHT);
    }
}

/* ------------------------------------------------------------------------- */
/* Entry point                                                               */
/* ------------------------------------------------------------------------- */
static volatile int g_running = 1;

static s32 g_sysutil_slot = -1;

static void sysutil_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    if (status == SYSUTIL_EXIT_GAME)
        g_running = 0;
}

/* Without a registered callback a quit request from the XMB is not handled
 * and the application keeps running. Try the available slots, then give up. */
static int register_sysutil_callback(void)
{
    s32 slot;

    for (slot = SYSUTIL_EVENT_SLOT0; slot <= SYSUTIL_EVENT_SLOT3; slot++) {
        if (sysUtilRegisterCallback(slot, sysutil_callback, NULL) == 0) {
            g_sysutil_slot = slot;
            return 0;
        }
    }

    return -1;
}

static void poll_pad(void)
{
    padInfo info;
    padData data;
    unsigned i;

    memset(&info, 0, sizeof(info));
    memset(&data, 0, sizeof(data));

    if (ioPadGetInfo(&info) != 0)
        return;

    for (i = 0; i < PAD_PORTS; i++) {
        if (info.status[i] == 0)
            continue;
        if (ioPadGetData(i, &data) != 0)
            continue;
        if (data.BTN_START)
            g_running = 0;
    }
}

int main(void)
{
    u16 width = 0, height = 0;
    unsigned frame = 0;
    int current = 0;
    u64 credits_start = 0;
    int show_credits = 1;

    if (fb_init(&width, &height) != 0) {
        printf("PS3 CHATGPT: framebuffer init failed\n");
        return 1;
    }

    printf("PS3 CHATGPT - SYSTEM ONLINE (%ux%u)\n", width, height);
    int freetype_ok = (fb_freetype_test(
    "/dev_hdd0/game/CHATGPT01/USRDIR/fonts/Inter-Regular.ttf"
) == 0);
    credits_start = sysGetSystemTime();

    ioPadInit(PAD_PORTS);
    if (register_sysutil_callback() != 0)
        if (register_sysutil_callback() != 0) {
    printf("PS3 CHATGPT: sysutil callback unavailable, XMB quit will not be handled\n");
}

    {
        Canvas canvas = { fb_buffer_ptr(0), (int)width, (int)height };

if (show_credits)
    draw_credits(&canvas, frame++, freetype_ok);
else
    render(&canvas, frame++);

        }
    fb_present(0);
    current = 1;
    while (g_running) {
        Canvas canvas = { fb_buffer_ptr(current), (int)width, (int)height };

        sysUtilCheckCallback();
        poll_pad();

        if (!g_running)
            break;

fb_wait();

if (show_credits &&
    (u64)sysGetSystemTime() - credits_start >= 4000000ULL)
    show_credits = 0;

if (show_credits)
    draw_credits(&canvas, frame++, freetype_ok);
else
    render(&canvas, frame++);

fb_present(current);
        current ^= 1;
    }

    if (g_sysutil_slot >= 0)
        sysUtilUnregisterCallback(g_sysutil_slot);
    ioPadEnd();
    fb_shutdown();

    printf("PS3 CHATGPT: exiting\n");
    return 0;
}
