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
 * Text is drawn into the RSX framebuffer with the bundled Inter face through
 * FreeType (antialiased); the built-in 5x7 bitmap font remains as a fallback
 * for when the font file cannot be loaded.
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

/* Controller navigation and Circle hold-to-exit */
static int g_circle_was_pressed = 0;
static int g_circle_back_pending = 0;
static u64 g_circle_press_start = 0;
static int g_exit_countdown = 0;
/* Interface navigation */
static int g_screen = 0;       /* 0 = chat, 1 = menu */
static int g_selected_item = 0;
/* Previous controller state */
static int g_prev_up = 0;
static int g_prev_down = 0;
static int g_prev_left = 0;
static int g_prev_right = 0;
static int g_prev_x = 0;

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
static void draw_panel(Canvas *c, int x, int y, int w, int h,
                       u32 border_color, u32 fill_color)
{
    fill_rect(c, x, y, w, h, border_color);

    if (w > 4 && h > 4) {
        fill_rect(c, x + 2, y + 2, w - 4, h - 4, fill_color);
    }
}
static void draw_sidebar(Canvas *c)
{
    int margin = c->width / 50;
    int sidebar_w = c->width / 4;
    int small = c->height / 360;
    int text_size;

    if (margin < 10)
        margin = 10;

    if (small < 1)
        small = 1;

    text_size = FONT_UNIT * small;

    /* Sidebar background */
    fill_rect(c, 0, 0, sidebar_w, c->height, 0x000B0B18u);

    /* New Chat button */
    draw_panel(c, margin, c->height / 7,
               sidebar_w - margin * 2, c->height / 14,
               COL_GLOW, COL_PANEL);

    draw_line(c, margin * 2, c->height / 7 + c->height / 45,
              text_size, COL_WHITE, "NEW CHAT");

    /* Recent conversations */
    draw_line(c, margin * 2, c->height / 3,
              text_size, COL_CYAN, "RECENT");

    draw_line(c, margin * 2, c->height * 37 / 100,
              text_size, COL_DIM, "NEW CONVERSATION");

    /* Settings */
    draw_line(c, margin * 2, c->height * 78 / 100,
              text_size, COL_WHITE, "SETTINGS");

    draw_line(c, margin * 2, c->height * 84 / 100,
              text_size, COL_DIM, "HELP & UPDATES");
}
static void draw_chat_area(Canvas *c, unsigned frame)
{
    int sidebar_w = c->width / 4;
    int margin = c->width / 40;
    int x = sidebar_w + margin;
    int area_w = c->width - x - margin;
    int small = c->height / 360;
    int text_size;
    int panel_y;
    int input_y;

    if (small < 1)
        small = 1;

    text_size = FONT_UNIT * small;

    /* Main chat background */
    draw_panel(c, x, margin, area_w,
               c->height - margin * 2,
               COL_PANEL, COL_BG_B);

    /* Header */
    draw_line(c, x + margin, margin * 2,
              text_size, COL_WHITE, "PS3 CHATGPT");

    draw_line(c, x + margin, margin * 2 + text_size * 2,
              text_size / 2 + 1, COL_GREEN, "AI ASSISTANT READY");

    /* Welcome section */
    panel_y = c->height / 4;

    draw_line_centered(c, panel_y, text_size * 2,
                       COL_WHITE, "WELCOME TO PS3 CHATGPT");

    draw_line_centered(c, panel_y + text_size * 3,
                       text_size, COL_DIM,
                       "YOUR AI CONVERSATION SPACE");

    /* Suggestion cards */
    {
        int gap = margin / 2;
        int card_w = (area_w - margin * 2 - gap * 2) / 3;
        int card_y = c->height / 2;
        int card_h = c->height / 7;
        int i;

        for (i = 0; i < 3; i++) {
            int card_x = x + margin + i * (card_w + gap);

            draw_panel(c, card_x, card_y, card_w, card_h,
                       COL_GLOW, COL_PANEL);
        }

        draw_line(c, x + margin * 2, card_y + text_size,
                  text_size, COL_CYAN, "EXPLAIN CODE");

        draw_line(c, x + margin * 2 + card_w + gap,
                  card_y + text_size, text_size,
                  COL_CYAN, "PLAN A PROJECT");

        draw_line(c, x + margin * 2 + (card_w + gap) * 2,
                  card_y + text_size, text_size,
                  COL_CYAN, "ASK ANYTHING");
    }

    /* Message input panel */
    input_y = c->height - c->height / 5 - margin;

    draw_panel(c, x + margin, input_y,
               area_w - margin * 2, c->height / 7,
               COL_GLOW, COL_PANEL);

    draw_line(c, x + margin * 2,
              input_y + text_size, text_size,
              COL_DIM, "TYPE YOUR MESSAGE...");

    draw_line(c, x + margin * 2,
              input_y + c->height / 10, text_size,
              COL_CYAN, "X: SELECT");

    /* Animated cursor */
    if ((frame / 30) % 2 == 0) {
        fill_rect(c, x + margin * 2,
                  input_y + text_size * 2,
                  text_size / 2, 2, COL_CYAN);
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

/* ------------------------------------------------------------------------- */
/* UI text                                                                   */
/* ------------------------------------------------------------------------- */
/* FreeType pixel size used for one 5x7 bitmap scale step. The bitmap capitals
 * are 7 px tall and Inter's cap height is about 0.73 em, so ~10 px keeps the
 * text at the size the layout was designed for. */
#define FONT_UNIT 10

static int g_font_ready;

static int bitmap_scale_for(int size)
{
    int scale = size / FONT_UNIT;

    return scale < 1 ? 1 : scale;
}

/* Width of one line at the given pixel size, falling back to the bitmap font
 * when the FreeType face is not available. */
static int line_width(int size, const char *s)
{
    if (g_font_ready) {
        int w = fb_freetype_text_width(size, s);

        if (w > 0)
            return w;
    }

    return text_width(s, bitmap_scale_for(size));
}

/* Draw one line of text. Inter is used when it was loaded, so the glyphs are
 * antialiased; otherwise the bundled 5x7 bitmap font is used. */
static void draw_line(Canvas *c, int x, int y, int size, u32 color, const char *s)
{
    if (g_font_ready) {
        if (fb_freetype_draw_text(c->pixels, c->width, c->height, x, y, size,
                                  color, s) > 0)
            return;
    }

    draw_text(c, x, y, bitmap_scale_for(size), color, s);
}

static void draw_line_centered(Canvas *c, int y, int size, u32 color,
                               const char *s)
{
    int w = line_width(size, s);

    draw_line(c, (c->width - w) / 2, y, size, color, s);
}

static const char MAIN_LINE[] = "PS3 CHATGPT \xE2\x80\x94 SYSTEM ONLINE";

/* Largest pixel size at which the main line still fits the screen width. The
 * glyph metrics are measured once: the video mode never changes after init. */
static int main_line_size(int width)
{
    static int cached_width;
    static int cached_size;
    int limit = width * 88 / 100;
    int size, best;

    if (cached_size > 0 && cached_width == width)
        return cached_size;

    best = FONT_UNIT;
    for (size = FONT_UNIT; size <= 200; size += 2) {
        int w = line_width(size, MAIN_LINE);

        if (w <= 0 || w > limit)
            break;
        best = size;
    }

    cached_width = width;
    cached_size = best;
    return best;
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
    int size, title_size;
    int y = c->height / 5;
    int blink = (frame / 20) % 2;

    if (scale < 2)
        scale = 2;

    size = FONT_UNIT * scale;
    title_size = c->height / 20;

    fill_background(c);
    draw_frame(c);

    draw_line_centered(c, y, title_size, COL_CYAN, title);

    /* Inter is taller than the bitmap caps, so the line steps are derived
     * from the pixel size to keep the rows from touching. */
    y += title_size + size / 3;
    draw_line_centered(c, y, size, COL_WHITE, name);

    y += size * 5 / 4;
    draw_line_centered(c, y, size, COL_DIM, role);

    y += size * 5 / 4;
    draw_line_centered(c, y, size, COL_CYAN, assistant);

    y += size * 5 / 4;
    draw_line_centered(c, y, size, COL_DIM, credit);

    y += size * 3 / 2;
    draw_line_centered(c, y, size, COL_WHITE, tagline);

    {
        const char *ft_status = freetype_ok
            ? "FREETYPE RUNTIME OK"
            : "FREETYPE TEST FAILED";
        u32 ft_color = freetype_ok ? COL_GREEN : COL_AMBER;
        int ft_size = FONT_UNIT * (scale > 2 ? 2 : scale);

        y += size * 3 / 2;
        draw_line_centered(c, y, ft_size, ft_color, ft_status);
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
    static const char SUBTITLE[] = "PHASE 0 - BOOT VERIFICATION COMPLETE";
    static const char FOOTER_LEFT[] = "HEN 4.93 / HFW - PS3 SUPER SLIM";
    static const char FOOTER_RIGHT[] = "START PARA SAIR";

    int margin, small, header_size, main_size, sub_size;
    int line_w, line_y, sub_y, foot_y;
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
    header_size = FONT_UNIT * small;
    draw_line(c, margin, margin, header_size, COL_DIM, "PS3 CHATGPT // HOMEBREW");

    {
        const char *tag = "PHASE 0";
        int w = line_width(header_size, tag);

        draw_line(c, c->width - margin - w, margin, header_size, COL_AMBER, tag);
    }

    /* Main statement, sized so it always fits the screen width. */
    main_size = main_line_size(c->width);
    line_w = line_width(main_size, MAIN_LINE);
    line_y = c->height / 2 - main_size / 2 - c->height / 18;

    /* Soft glow pass, then the crisp pass on top. */
    draw_line(c, (c->width - line_w) / 2 + main_size / 12,
              line_y + main_size / 12, main_size, COL_GLOW, MAIN_LINE);
    draw_line(c, (c->width - line_w) / 2, line_y, main_size, COL_WHITE, MAIN_LINE);

    /* Separator, clear of the descenders of the line above. */
    fill_rect(c, (c->width - line_w) / 2, line_y + main_size + main_size / 4,
              line_w, main_size / 20 > 0 ? main_size / 20 : 1, COL_CYAN);

    /* Status row */
    sub_size = main_size / 3;
    if (sub_size < FONT_UNIT * 2)
        sub_size = FONT_UNIT * 2;
    sub_y = line_y + main_size * 17 / 10;

    /* Status LED, immediately left of the centred subtitle. */
    {
        int sw = line_width(sub_size, SUBTITLE);
        int sx = (c->width - sw) / 2;
        int led = sub_size * 2 / 5;

        fill_rect(c, sx - sub_size, sub_y + sub_size / 10, led, led, COL_GREEN);
        draw_line(c, sx, sub_y, sub_size, COL_CYAN, SUBTITLE);
    }

    /* Blinking cursor under the status row. */
    blink = (int)((frame / 30) % 2);
    if (blink) {
        int cw = sub_size * 2 / 5;

        fill_rect(c, (c->width - cw) / 2, sub_y + sub_size * 9 / 10, cw,
                  sub_size / 5 > 0 ? sub_size / 5 : 1, COL_CYAN);
    }

    /* Footer */
    foot_y = c->height - margin - FONT_UNIT * small;
    draw_line(c, margin, foot_y, header_size, COL_DIM, FOOTER_LEFT);
    {
        int w = line_width(header_size, FOOTER_RIGHT);

        draw_line(c, c->width - margin - w, foot_y, header_size, COL_DIM,
                  FOOTER_RIGHT);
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
    int circle_pressed = 0;
    int up_pressed = 0;
    int down_pressed = 0;
    int left_pressed = 0;
    int right_pressed = 0;
    int x_pressed = 0;

    memset(&info, 0, sizeof(info));
    memset(&data, 0, sizeof(data));

    if (ioPadGetInfo(&info) == 0) {
        for (i = 0; i < PAD_PORTS; i++) {
            if (info.status[i] == 0)
                continue;

            if (ioPadGetData(i, &data) != 0)
                continue;

            circle_pressed = data.BTN_CIRCLE ? 1 : 0;
            up_pressed = data.BTN_UP ? 1 : 0;
            down_pressed = data.BTN_DOWN ? 1 : 0;
            left_pressed = data.BTN_LEFT ? 1 : 0;
            right_pressed = data.BTN_RIGHT ? 1 : 0;
            x_pressed = data.BTN_CROSS ? 1 : 0;
break;
        }
    }

    if (circle_pressed) {
        if (!g_circle_was_pressed) {
            g_circle_press_start = sysGetSystemTime();
            g_circle_was_pressed = 1;
        }

        {
            u64 elapsed = sysGetSystemTime() - g_circle_press_start;

            g_exit_countdown = (int)((elapsed * 100ULL) / 5000000ULL);

            if (g_exit_countdown > 100)
                g_exit_countdown = 100;

            if (elapsed >= 5000000ULL)
                g_running = 0;
        }
    } else {
        if (g_circle_was_pressed && g_exit_countdown < 100)
            g_circle_back_pending = 1;

        g_circle_was_pressed = 0;
        g_exit_countdown = 0;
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

    /* Every screen goes through the FreeType path when the face loaded; the
     * bitmap font is only the fallback. */
    g_font_ready = freetype_ok;
    credits_start = sysGetSystemTime();

    ioPadInit(PAD_PORTS);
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

if (g_circle_back_pending) {
    g_circle_back_pending = 0;

    if (g_screen != 0) {
        g_screen = 0;
        g_selected_item = 0;
    }
}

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
        /* Navigate only on the initial button press */
    if (up_pressed && !g_prev_up) {
        g_selected_item--;
        if (g_selected_item < 0)
            g_selected_item = 3;
    }

    if (down_pressed && !g_prev_down) {
        g_selected_item++;
        if (g_selected_item > 3)
            g_selected_item = 0;
    }

    if (left_pressed && !g_prev_left) {
        g_selected_item = 0;
    }

    if (right_pressed && !g_prev_right) {
        g_selected_item = 3;
    }

    if (x_pressed && !g_prev_x) {
        g_screen = 1;
    }

    g_prev_up = up_pressed;
    g_prev_down = down_pressed;
    g_prev_left = left_pressed;
    g_prev_right = right_pressed;
    g_prev_x = x_pressed;
}
