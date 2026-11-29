/*
 * PS3 CHATGPT - Fase 1
 *
 * Native PSL1GHT application for a PS3 Super Slim (HFW 4.93 + HEN).
 *
 * Screens: credits, main menu, chat and settings, all drawn directly into the
 * RSX XRGB framebuffer. Text uses the bundled Inter face through FreeType
 * (antialiased), with the built-in 5x7 bitmap font as a fallback when the font
 * file cannot be loaded.
 *
 * Everything is offline: no network, no AI service, no credentials. The
 * message box, history and suggestions are local; the AI bridge is a later
 * phase.
 *
 * Exit: hold Circle for 5 seconds. START is intentionally ignored.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>

#include <lv2/systime.h>

#include <ppu-types.h>
#include <sysutil/sysutil.h>

#include "fb.h"
#include "input.h"

/* ------------------------------------------------------------------------- */
/* Palette (XRGB)                                                            */
/* ------------------------------------------------------------------------- */
#define COL_BG_TOP     0x000B0618u
#define COL_BG_BOTTOM  0x00030108u
#define COL_WHITE      0x00F5F1FFu
#define COL_TEXT       0x00E4DCF5u
#define COL_DIM        0x008B7AABu
#define COL_PURPLE     0x00A855F7u
#define COL_PURPLE_HI  0x00C77DFFu
#define COL_PURPLE_DK  0x004B1F82u
#define COL_PURPLE_BG  0x00231340u
#define COL_PANEL      0x00160D28u
#define COL_PANEL_2    0x000F081Cu
#define COL_BORDER     0x004A2A78u
#define COL_CYAN       0x00B56CFFu
#define COL_GREEN      0x007BFFB0u
#define COL_AMBER      0x00D69AFFu
#define COL_GLOW       0x003A145Au

#define MAX_MESSAGES      64
#define MAX_INPUT_CHARS   512
#define MAX_INPUT_BYTES   (MAX_INPUT_CHARS * 4)
#define MAX_BUBBLE_LINES  24

/* FreeType pixel size used for one 5x7 bitmap scale step. The bitmap capitals
 * are 7 px tall and Inter's cap height is about 0.73 em, so ~10 px keeps the
 * bitmap fallback at the size the layout was designed for. */
#define FONT_UNIT 10

#define CODEPOINT_EM_DASH 0x2014

typedef struct {
    u32 *pixels;
    int width;
    int height;
    /* Repaint region, x1/y1 exclusive. Every primitive clips to it, so the UI
     * can be redrawn piecewise without touching the rest of the screen. */
    int clip_x0, clip_y0, clip_x1, clip_y1;
} Canvas;

/* Screen rectangle describing the part of the frame that changed. */
typedef struct {
    int x, y, w, h;
} Rect;

typedef struct {
    int start;
    int len;
} Span;

typedef struct {
    char text[MAX_INPUT_BYTES + 1];
    unsigned char role;      /* 0 = user, 1 = assistant/system */
    unsigned char used;
    int measured_gen;        /* layout generation the spans were built for */
    int span_count;
    int bubble_w;
    Span spans[MAX_BUBBLE_LINES];
} Message;

typedef enum {
    SCREEN_CREDITS = 0,
    SCREEN_MENU,
    SCREEN_CHAT,
    SCREEN_SETTINGS
} Screen;

typedef struct {
    int w, h;
    int margin;
    int header_h;
    int footer_h;
    int side_x, side_y, side_w;
    int item_h, item_gap;
    int panel_x, panel_y, panel_w;
    int input_y, input_h;
    int text_big, text_title, text_body, text_small, text_tiny;
} Layout;

typedef struct {
    Screen screen;
    int menu_index;
    int show_suggestions;
    int suggestion_index;
    Message messages[MAX_MESSAGES];
    int message_count;
    char input[MAX_INPUT_BYTES + 1];
    int input_len;
    int input_cursor;        /* byte offset of the caret, 0..input_len */
    int input_chars;
    int scroll;
    int exit_confirm;
    int exit_choice; /* 0 = SIM, 1 = NAO (safe default) */
} AppState;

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
/* Point the canvas at one display buffer and reset the clip to the whole
 * screen. */
static void canvas_begin(Canvas *c, int index, int w, int h)
{
    c->pixels = fb_buffer_ptr(index);
    c->width = w;
    c->height = h;
    c->clip_x0 = 0;
    c->clip_y0 = 0;
    c->clip_x1 = w;
    c->clip_y1 = h;
}

/* Shrink the current clip rectangle. */
static void canvas_clip(Canvas *c, int x, int y, int w, int h)
{
    int x1 = x + w;
    int y1 = y + h;

    if (x > c->clip_x0)
        c->clip_x0 = x;
    if (y > c->clip_y0)
        c->clip_y0 = y;
    if (x1 < c->clip_x1)
        c->clip_x1 = x1;
    if (y1 < c->clip_y1)
        c->clip_y1 = y1;

    if (c->clip_x0 < 0)
        c->clip_x0 = 0;
    if (c->clip_y0 < 0)
        c->clip_y0 = 0;
    if (c->clip_x1 > c->width)
        c->clip_x1 = c->width;
    if (c->clip_y1 > c->height)
        c->clip_y1 = c->height;
    if (c->clip_x1 < c->clip_x0)
        c->clip_x1 = c->clip_x0;
    if (c->clip_y1 < c->clip_y0)
        c->clip_y1 = c->clip_y0;
}

/* Avoid expensive component work when a dirty repaint cannot touch it.
 * Pixel clipping alone still runs text shaping and message layout. */
static int canvas_intersects(const Canvas *c, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0)
        return 0;
    return x < c->clip_x1 && x + w > c->clip_x0 &&
           y < c->clip_y1 && y + h > c->clip_y0;
}

static inline void put_pixel(Canvas *c, int x, int y, u32 color)
{
    if (x < c->clip_x0 || x >= c->clip_x1 || y < c->clip_y0 ||
        y >= c->clip_y1)
        return;
    c->pixels[y * c->width + x] = color;
}

static void fill_rect(Canvas *c, int x, int y, int w, int h, u32 color)
{
    int x0 = x;
    int x1 = x + w;
    int y0 = y;
    int y1 = y + h;
    int ix, iy;

    if (w <= 0 || h <= 0)
        return;

    if (x0 < c->clip_x0)
        x0 = c->clip_x0;
    if (y0 < c->clip_y0)
        y0 = c->clip_y0;
    if (x1 > c->clip_x1)
        x1 = c->clip_x1;
    if (y1 > c->clip_y1)
        y1 = c->clip_y1;
    if (x0 >= x1 || y0 >= y1)
        return;

    for (iy = y0; iy < y1; iy++) {
        u32 *row = c->pixels + (size_t)iy * c->width;

        for (ix = x0; ix < x1; ix++)
            row[ix] = color;
    }
}

/* Alpha blend one edge pixel. Used only on rounded-corner boundaries. */
static inline void blend_pixel(Canvas *c, int x, int y, u32 color, u8 alpha)
{
    u32 *dst;
    u32 old;
    unsigned int a = alpha;
    unsigned int inv = 255 - a;
    unsigned int r, g, b;

    if (a == 0 || x < c->clip_x0 || x >= c->clip_x1 ||
        y < c->clip_y0 || y >= c->clip_y1)
        return;

    dst = c->pixels + (size_t)y * c->width + x;
    old = *dst;
    r = ((((color >> 16) & 255) * a) +
         (((old >> 16) & 255) * inv) + 127) / 255;
    g = ((((color >> 8) & 255) * a) +
         (((old >> 8) & 255) * inv) + 127) / 255;
    b = (((color & 255) * a) + ((old & 255) * inv) + 127) / 255;
    *dst = (r << 16) | (g << 8) | b;
}

/* Cached sub-pixel coverage for rounded corners. The first draw of a radius
 * builds its scanline profile; later repaints reuse it without sqrt calls. */
#define ROUND_CACHE_COUNT 8
#define ROUND_CACHE_MAX_RADIUS 255

typedef struct {
    int radius;
    u16 inset[ROUND_CACHE_MAX_RADIUS + 1];
    u8 edge_alpha[ROUND_CACHE_MAX_RADIUS + 1];
} RoundCache;

static RoundCache g_round_cache[ROUND_CACHE_COUNT];
static unsigned g_round_cache_next;

static RoundCache *round_cache_get(int radius)
{
    unsigned i;
    RoundCache *entry;

    for (i = 0; i < ROUND_CACHE_COUNT; i++) {
        if (g_round_cache[i].radius == radius)
            return &g_round_cache[i];
    }

    entry = &g_round_cache[g_round_cache_next++ % ROUND_CACHE_COUNT];
    entry->radius = radius;
    for (i = 0; i < (unsigned)radius; i++) {
        double d = (double)radius - ((double)i + 0.5);
        double ideal = (double)radius -
            sqrt((double)radius * radius - d * d);
        int base = (int)ideal;
        double fraction = ideal - base;

        entry->inset[i] = (u16)base;
        entry->edge_alpha[i] = (u8)((1.0 - fraction) * 255.0 + 0.5);
    }
    return entry;
}

/* Filled rectangle with antialiased circular corners. */
static void fill_round_rect(Canvas *c, int x, int y, int w, int h, int radius,
                            u32 color)
{
    RoundCache *profile = NULL;
    int row;
    int first_row;
    int last_row;

    if (w <= 0 || h <= 0)
        return;

    /*
     * Dirty-region repaints often redraw a small cursor/caret rectangle while
     * the rounded panel itself is much taller. Iterate only rows touched by
     * the active clip instead of walking the panel's full height every time.
     */
    first_row = c->clip_y0 - y;
    last_row = c->clip_y1 - y;
    if (first_row < 0)
        first_row = 0;
    if (last_row > h)
        last_row = h;
    if (first_row >= last_row)
        return;

    if (radius > w / 2)
        radius = w / 2;
    if (radius > h / 2)
        radius = h / 2;

    if (radius <= 1) {
        fill_rect(c, x, y, w, h, color);
        return;
    }

    if (radius <= ROUND_CACHE_MAX_RADIUS)
        profile = round_cache_get(radius);

    for (row = first_row; row < last_row; row++) {
        int local = -1;
        int inset = 0;
        int full_start, full_width;

        if (row < radius)
            local = row;
        else if (row >= h - radius)
            local = h - 1 - row;

        if (local >= 0) {
            if (profile != NULL) {
                inset = profile->inset[local];
            } else {
                double d = (double)radius - ((double)local + 0.5);
                inset = radius - (int)sqrt((double)radius * radius - d * d);
            }
        }

        full_start = x + inset;
        full_width = w - inset * 2;

        if (local >= 0 && profile != NULL &&
            profile->edge_alpha[local] < 255) {
            u8 alpha = profile->edge_alpha[local];
            blend_pixel(c, x + inset, y + row, color, alpha);
            blend_pixel(c, x + w - inset - 1, y + row, color, alpha);
            full_start++;
            full_width -= 2;
        }

        if (full_width > 0)
            fill_rect(c, full_start, y + row, full_width, 1, color);
    }
}

/* One-pixel border around a filled panel. */
static void draw_panel(Canvas *c, int x, int y, int w, int h, int radius,
                       u32 fill, u32 border)
{
    if (w <= 0 || h <= 0)
        return;

    fill_round_rect(c, x, y, w, h, radius, border);
    fill_round_rect(c, x + 1, y + 1, w - 2, h - 2,
                    radius > 1 ? radius - 1 : 0, fill);
}

static void draw_segment(Canvas *c, int x0, int y0, int x1, int y1,
                         int thickness, u32 color)
{
    int dx = x1 - x0;
    int dy = y1 - y0;
    int steps = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
    int i;

    if (thickness < 1)
        thickness = 1;

    if (steps == 0) {
        fill_rect(c, x0, y0, thickness, thickness, color);
        return;
    }

    for (i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;

        fill_rect(c, x, y, thickness, thickness, color);
    }
}

#define RING_CACHE_COUNT 12

typedef struct {
    int radius;
    int x[360];
    int y[360];
} RingCache;

static RingCache g_ring_cache[RING_CACHE_COUNT];
static unsigned g_ring_cache_next;

static RingCache *ring_cache_get(int radius)
{
    unsigned i;
    RingCache *entry;

    for (i = 0; i < RING_CACHE_COUNT; i++) {
        if (g_ring_cache[i].radius == radius)
            return &g_ring_cache[i];
    }

    entry = &g_ring_cache[g_ring_cache_next++ % RING_CACHE_COUNT];
    entry->radius = radius;
    for (i = 0; i < 360; i++) {
        double a = (double)i * 3.14159265358979323846 / 180.0;
        entry->x[i] = (int)(cos(a) * radius);
        entry->y[i] = (int)(sin(a) * radius);
    }
    return entry;
}

static void draw_ring(Canvas *c, int cx, int cy, int radius, int thickness,
                      u32 color)
{
    RingCache *points;
    int deg;

    if (radius <= 0)
        return;

    points = ring_cache_get(radius);
    for (deg = 0; deg < 360; deg++) {
        int x = cx + points->x[deg];
        int y = cy + points->y[deg];
        fill_rect(c, x - thickness / 2, y - thickness / 2, thickness,
                  thickness, color);
    }
}

/* Progress is expressed in tenths of a percent (0..1000). */
static void draw_progress_ring(Canvas *c, int cx, int cy, int radius,
                               int thickness, int progress, u32 color)
{
    RingCache *points;
    int total;
    int deg;

    if (progress <= 0 || radius <= 0)
        return;
    if (progress > 1000)
        progress = 1000;

    points = ring_cache_get(radius);
    total = progress * 360 / 1000;
    for (deg = 0; deg <= total; deg++) {
        int index = deg == 360 ? 0 : deg;
        int x = cx + points->x[index];
        int y = cy + points->y[index];
        fill_rect(c, x - thickness / 2, y - thickness / 2, thickness,
                  thickness, color);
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
                fill_rect(c, x + col * scale, y + row * scale, scale, scale,
                          color);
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
        if (s[1] == 0) {
            *sp += 1;
            return -1;
        }
        cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *sp += 2;
        return cp;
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
    if ((s[0] & 0xF8) == 0xF0) {
        if (s[1] == 0 || s[2] == 0 || s[3] == 0) {
            *sp += 1;
            return -1;
        }
        cp = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
             ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        *sp += 4;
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
 * The em dash is drawn as a wider bar so it reads as a dash rather than a
 * hyphen; everything else goes through the 5x7 bitmap font.
 */
static int draw_text(Canvas *c, int x, int y, int scale, u32 color,
                     const char *s)
{
    int cx = x;

    while (*s != '\0') {
        int cp = decode_char(&s);

        if (cp == CODEPOINT_EM_DASH)
            fill_rect(c, cx, y + 3 * scale, (GLYPH_ADV + 3) * scale, scale,
                      color);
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
static void draw_line(Canvas *c, int x, int y, int size, u32 color,
                      const char *s)
{
    /* A line that cannot touch the repaint region is skipped outright, so a
     * partial repaint costs only what is actually visible. */
    if (y + size * 2 < c->clip_y0 || y > c->clip_y1 || x > c->clip_x1)
        return;

    if (g_font_ready) {
        fb_set_clip(c->clip_x0, c->clip_y0, c->clip_x1, c->clip_y1);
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

static void draw_line_right(Canvas *c, int right, int y, int size, u32 color,
                            const char *s)
{
    draw_line(c, right - line_width(size, s), y, size, color, s);
}

static void draw_line_in(Canvas *c, int x, int y, int w, int h, int size,
                         u32 color, const char *s, int align)
{
    int tw = line_width(size, s);
    int tx = x;

    if (align == 1)
        tx = x + (w - tw) / 2;
    else if (align == 2)
        tx = x + w - tw;

    draw_line(c, tx, y + (h - size) / 2, size, color, s);
}

static int utf8_char_len(const char *s)
{
    unsigned char b = (unsigned char)s[0];

    if (b < 0x80)
        return 1;
    if ((b & 0xE0) == 0xC0)
        return 2;
    if ((b & 0xF0) == 0xE0)
        return 3;
    if ((b & 0xF8) == 0xF0)
        return 4;
    return 1;
}

static int utf8_encode(u32 cp, char *out)
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static int utf8_count(const char *s)
{
    int count = 0;

    while (*s != '\0') {
        if (decode_char(&s) >= 0)
            count++;
    }

    return count;
}

/* ------------------------------------------------------------------------- */
/* Background                                                                */
/* ------------------------------------------------------------------------- */
/* Solid black background: fill only the clipped repaint region. */
static void fill_background(Canvas *c)
{
    int y;
    for (y = c->clip_y0; y < c->clip_y1; y++) {
        u32 *row = c->pixels + (size_t)y * c->width;
        int x;
        for (x = c->clip_x0; x < c->clip_x1; x++)
            row[x] = 0x00000000u;
    }
}

/* ------------------------------------------------------------------------- */
/* Layout                                                                    */
/* ------------------------------------------------------------------------- */
static int clamp_int(int v, int lo, int hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void compute_layout(Layout *l, int w, int h)
{
    memset(l, 0, sizeof(*l));
    l->w = w;
    l->h = h;

    l->margin = h * 28 / 720;
    if (l->margin < 10)
        l->margin = 10;

    /* Full-width, clean ChatGPT-style composition. */
    l->header_h = h * 82 / 720;
    l->footer_h = h * 12 / 720;
    l->side_x = 0;
    l->side_y = l->header_h;
    l->side_w = 0;
    l->item_h = h * 54 / 720;
    l->item_gap = h * 10 / 720;
    l->panel_x = l->margin;
    l->panel_y = l->header_h + h * 18 / 720;
    l->panel_w = w - 2 * l->margin;
    l->input_h = h * 112 / 720;
    if (l->input_h < 68)
        l->input_h = 68;
    l->input_y = h - l->footer_h - l->margin - l->input_h;

    l->text_big = h * 44 / 720;
    l->text_title = h * 30 / 720;
    l->text_body = h * 19 / 720;
    l->text_small = h * 15 / 720;
    l->text_tiny = h * 12 / 720;

    if (l->text_big < 20)
        l->text_big = 20;
    if (l->text_title < 16)
        l->text_title = 16;
    if (l->text_body < 12)
        l->text_body = 12;
    if (l->text_small < 10)
        l->text_small = 10;
    if (l->text_tiny < 9)
        l->text_tiny = 9;
}

/* ------------------------------------------------------------------------- */
/* Text wrapping                                                             */
/* ------------------------------------------------------------------------- */
/* Greedy word wrap. Line breaks are recorded as spans so the same layout can
 * be measured once and painted many times. */
static int wrap_text(const char *text, int size, int max_w, Span *spans,
                     int max_spans)
{
    static char tmp[MAX_INPUT_BYTES + 1];
    int n = 0;
    const char *p = text;

    while (*p != '\0' && n < max_spans) {
        const char *line_start = p;
        const char *best_break = NULL;
        const char *scan = p;
        int best_len = 0;

        while (*scan != '\0' && *scan != '\n') {
            const char *word_end = scan;
            int cand;

            while (*word_end != '\0' && *word_end != '\n' && *word_end != ' ')
                word_end++;

            cand = (int)(word_end - line_start);
            if (cand > MAX_INPUT_BYTES)
                cand = MAX_INPUT_BYTES;

            memcpy(tmp, line_start, (size_t)cand);
            tmp[cand] = '\0';

            if (line_width(size, tmp) > max_w && best_break != NULL)
                break;

            best_break = word_end;
            best_len = cand;
            scan = word_end;

            while (*scan == ' ')
                scan++;

            if (scan == word_end)
                break;
        }

        if (best_break == NULL || best_len == 0) {
            /* A single token wider than the box: break it by character. */
            const char *q = line_start;
            int fit = 0;

            while (*q != '\0' && *q != '\n' && *q != ' ') {
                const char *next = q + utf8_char_len(q);
                int cand = (int)(next - line_start);

                if (cand > MAX_INPUT_BYTES)
                    cand = MAX_INPUT_BYTES;

                memcpy(tmp, line_start, (size_t)cand);
                tmp[cand] = '\0';

                if (line_width(size, tmp) > max_w && fit > 0)
                    break;

                fit = cand;
                q = next;
            }

            if (fit == 0)
                fit = utf8_char_len(line_start) > 0 ? utf8_char_len(line_start) : 1;

            best_break = line_start + fit;
            best_len = fit;
        }

        spans[n].start = (int)(line_start - text);
        spans[n].len = best_len;
        n++;

        p = best_break;
        while (*p == ' ')
            p++;
        if (*p == '\n')
            p++;
    }

    if (n == 0) {
        spans[0].start = 0;
        spans[0].len = 0;
        n = 1;
    }

    return n;
}

static void draw_span(Canvas *c, int x, int y, int size, u32 color,
                      const char *text, Span span)
{
    static char tmp[MAX_INPUT_BYTES + 1];
    int len = span.len;

    if (len > MAX_INPUT_BYTES)
        len = MAX_INPUT_BYTES;

    memcpy(tmp, text + span.start, (size_t)len);
    tmp[len] = '\0';

    draw_line(c, x, y, size, color, tmp);
}

/* Draw a short block of text wrapped to 'max_w' pixels. */
static int draw_wrapped_text(Canvas *c, int x, int y, int size, u32 color,
                             int max_w, const char *text, int max_lines)
{
    Span spans[8];
    int lines = wrap_text(text, size, max_w, spans,
                          max_lines < 8 ? max_lines : 8);
    int line_h = size + size / 3;
    int i;

    for (i = 0; i < lines; i++)
        draw_span(c, x, y + i * line_h, size, color, text, spans[i]);

    return lines * line_h;
}

/* Width of one byte range of a string, without copying the whole line. */
static int slice_width(const char *s, int len, int size)
{
    static char tmp[MAX_INPUT_BYTES + 1];

    if (len < 0)
        len = 0;
    if (len > MAX_INPUT_BYTES)
        len = MAX_INPUT_BYTES;

    memcpy(tmp, s, (size_t)len);
    tmp[len] = '\0';

    return line_width(size, tmp);
}

/* First offset whose suffix up to the caret still fits 'avail' pixels, so the
 * caret stays visible while a long line is typed. */
static int fit_prefix(const char *line, int caret, int size, int avail)
{
    int start = 0;
    int total;
    int space_width;
    
    if (caret <= 0)
        return 0;

    /*
     * Measure the visible prefix once, then remove glyph advances from the
     * left until the caret fits. The previous loop re-measured the entire
     * remaining suffix for every character (quadratic work on each keypress).
     */
    total = slice_width(line, caret, size);
    space_width = line_width(size, " ");

    while (start < caret && total > avail) {
        char glyph[6];
        int bytes = utf8_char_len(line + start);
        int advance;

        if (bytes < 1 || start + bytes > caret)
            bytes = 1;

        memcpy(glyph, line + start, (size_t)bytes);
        glyph[bytes] = ' ';
        glyph[bytes + 1] = '\0';

        /* Appending a space exposes this glyph's advance even in the
         * bitmap fallback, whose width helper omits the final glyph gap. */
        advance = line_width(size, glyph) - space_width;
        if (advance < 0)
            advance = 0;

        total -= advance;
        start += bytes;
    }

    return start;
}

/* ------------------------------------------------------------------------- */
/* Application state                                                         */
/* ------------------------------------------------------------------------- */
static int g_layout_gen = 1;
static int g_freetype_ok;
/* Set only after the future bridge completes a real connection handshake. */
static int g_ai_connected = 0;

static const char *const MENU_LABELS_ACCENTED[4] = {
    "Novo Chat",
    "Hist\u00f3rico",
    "Sugest\u00f5es",
    "Configura\u00e7\u00f5es"
};

static const char *const SUGGESTIONS[4] = {
    "O que voc\u00ea pode fazer?",
    "Explique como o PS3 CHATGPT funciona",
    "Me d\u00ea ideias de jogos para jogar hoje",
    "Escreva um resumo sobre o PlayStation 3"
};

static void message_add(AppState *app, int role, const char *text)
{
    Message *m;
    size_t len;

    if (app->message_count >= MAX_MESSAGES) {
        memmove(&app->messages[0], &app->messages[1],
                sizeof(Message) * (MAX_MESSAGES - 1));
        app->message_count = MAX_MESSAGES - 1;
    }

    m = &app->messages[app->message_count];
    memset(m, 0, sizeof(*m));

    len = strlen(text);
    if (len > MAX_INPUT_BYTES)
        len = MAX_INPUT_BYTES;

    memcpy(m->text, text, len);
    m->text[len] = '\0';
    m->role = (unsigned char)(role != 0);
    m->used = 1;
    m->measured_gen = 0;

    app->message_count++;
}

/* The caret is a byte offset, but every edit below works on whole UTF-8
 * characters so accents are never split in half. */
static int input_prev_offset(const AppState *app, int pos)
{
    int i;

    if (pos <= 0)
        return 0;

    i = pos - 1;
    while (i > 0 && ((unsigned char)app->input[i] & 0xC0) == 0x80)
        i--;

    return i;
}

static int input_next_offset(const AppState *app, int pos)
{
    int len;

    if (pos >= app->input_len)
        return app->input_len;

    len = utf8_char_len(app->input + pos);
    if (pos + len > app->input_len)
        len = app->input_len - pos;

    return pos + len;
}

static void input_clear(AppState *app)
{
    app->input[0] = '\0';
    app->input_len = 0;
    app->input_cursor = 0;
    app->input_chars = 0;
}

/* Insert one code point at the caret and leave the caret after it. */
static void input_append(AppState *app, u32 codepoint)
{
    char bytes[4];
    int n;

    if (app->input_cursor < 0)
        app->input_cursor = 0;
    if (app->input_cursor > app->input_len)
        app->input_cursor = app->input_len;

    if (app->input_chars >= MAX_INPUT_CHARS)
        return;

    if (codepoint < 0x20 && codepoint != '\n')
        return;

    n = utf8_encode(codepoint, bytes);
    if (n <= 0 || app->input_len + n > MAX_INPUT_BYTES)
        return;

    memmove(app->input + app->input_cursor + n,
            app->input + app->input_cursor,
            (size_t)(app->input_len - app->input_cursor + 1));
    memcpy(app->input + app->input_cursor, bytes, (size_t)n);

    app->input_len += n;
    app->input_cursor += n;
    app->input_chars++;
}

static void input_backspace(AppState *app)
{
    int start;

    if (app->input_cursor <= 0)
        return;

    start = input_prev_offset(app, app->input_cursor);
    memmove(app->input + start, app->input + app->input_cursor,
            (size_t)(app->input_len - app->input_cursor + 1));

    app->input_len -= app->input_cursor - start;
    app->input_cursor = start;
    app->input_chars = utf8_count(app->input);
}

/* Delete key: remove the character under the caret. */
static void input_delete(AppState *app)
{
    int end;

    if (app->input_cursor >= app->input_len)
        return;

    end = input_next_offset(app, app->input_cursor);
    memmove(app->input + app->input_cursor, app->input + end,
            (size_t)(app->input_len - end + 1));

    app->input_len -= end - app->input_cursor;
    app->input_chars = utf8_count(app->input);
}

static void input_move_left(AppState *app)
{
    app->input_cursor = input_prev_offset(app, app->input_cursor);
}

static void input_move_right(AppState *app)
{
    app->input_cursor = input_next_offset(app, app->input_cursor);
}

/* Home: beginning of the line the caret is on. */
static void input_home(AppState *app)
{
    int i = app->input_cursor;

    while (i > 0 && app->input[i - 1] != '\n')
        i--;

    app->input_cursor = i;
}

/* End: end of the line the caret is on. */
static void input_end(AppState *app)
{
    int i = app->input_cursor;

    while (i < app->input_len && app->input[i] != '\n')
        i++;

    app->input_cursor = i;
}

static void chat_send(AppState *app)
{
    if (app->input_len <= 0)
        return;

    message_add(app, 0, app->input);
    input_clear(app);
    app->scroll = 0;
}

static void app_init(AppState *app)
{
    memset(app, 0, sizeof(*app));
    app->screen = SCREEN_CREDITS;
    app->menu_index = 0;
    /* The new home screen starts empty, like the approved reference. */
    app->message_count = 0;
}

/* ------------------------------------------------------------------------- */
/* Screen chrome                                                             */
/* ------------------------------------------------------------------------- */
static void draw_corner_ticks(Canvas *c, const Layout *l, u32 color)
{
    int m = l->margin;
    int len = c->width / 22;
    int thick = c->height > 700 ? 2 : 1;

    fill_rect(c, m, m, len, thick, color);
    fill_rect(c, m, m, thick, len, color);
    fill_rect(c, c->width - m - len, m, len, thick, color);
    fill_rect(c, c->width - m - thick, m, thick, len, color);
    fill_rect(c, m, c->height - m - thick, len, thick, color);
    fill_rect(c, m, c->height - m - len, thick, len, color);
    fill_rect(c, c->width - m - len, c->height - m - thick, len, thick, color);
    fill_rect(c, c->width - m - thick, c->height - m - len, thick, len, color);
}

/* Header: wordmark, subtitle and the Circle hold indicator. */
static void draw_header(Canvas *c, const Layout *l, const char *subtitle,
                        int circle_progress)
{
    int m = l->margin;
    int box_w = c->width * 300 / 1280;
    int box_h = l->header_h - m;
    int box_x = c->width - m - box_w;
    int box_y = m;
    int ring_r, ring_cx, ring_cy;

    draw_line(c, m, m + l->text_tiny / 2, l->text_title, COL_WHITE,
              "PS3 CHATGPT");
    draw_line(c, m, m + l->text_title + l->text_tiny / 2, l->text_small,
              COL_DIM, subtitle);

    fill_rect(c, m, l->header_h - 1, c->width - 2 * m, 1, COL_BORDER);

    if (box_h < box_w / 4)
        box_h = box_w / 4;

    draw_panel(c, box_x, box_y, box_w, box_h, box_h / 2, COL_PANEL,
               COL_BORDER);

    ring_r = box_h / 2 - box_h / 10;
    if (ring_r < 6)
        ring_r = 6;
    ring_cx = box_x + box_h / 2;
    ring_cy = box_y + box_h / 2;

    draw_ring(c, ring_cx, ring_cy, ring_r + 3, 1, COL_GLOW);
    draw_ring(c, ring_cx, ring_cy, ring_r, 7, COL_PURPLE_DK);
    draw_progress_ring(c, ring_cx, ring_cy, ring_r, 9, circle_progress,
                       COL_GLOW);
    draw_progress_ring(c, ring_cx, ring_cy, ring_r, 4, circle_progress,
                       COL_PURPLE_HI);

    /* Clean central core: no percentage or numeric label. */
    draw_ring(c, ring_cx, ring_cy, ring_r / 3, 2,
              circle_progress > 0 ? COL_PURPLE_HI : COL_PURPLE_DK);
    fill_rect(c, ring_cx - 2, ring_cy - 2, 4, 4,
              circle_progress > 0 ? COL_WHITE : COL_DIM);

    {
        int tx = ring_cx + ring_r + box_h / 6;
        int right = box_x + box_w - box_h / 5;
        int tw = right - tx;

        if (tw > 10) {
            draw_line_in(c, tx, box_y + box_h / 4, tw, l->text_small,
                         l->text_small, COL_TEXT, "SEGURE O C\u00cdRCULO POR",
                         0);
            draw_line_in(c, tx, box_y + box_h / 2, tw, l->text_small,
                         l->text_small, COL_TEXT, "5 SEGUNDOS PARA SAIR", 0);
        }
    }
}

typedef struct {
    char button;      /* 'X', 'O', 'S' (square), 'T' (triangle) */
    u32 color;
    const char *label;
} Hint;

static void draw_button_glyph(Canvas *c, int x, int y, int size, char button,
                              u32 color)
{
    int cx = x + size / 2;
    int cy = y + size / 2;
    int r = size / 2 - 1;

    if (button == 'O') {
        draw_ring(c, cx, cy, r, 2, color);
    } else if (button == 'X') {
        draw_segment(c, x + 2, y + 2, x + size - 2, y + size - 2, 2, color);
        draw_segment(c, x + size - 2, y + 2, x + 2, y + size - 2, 2, color);
    } else if (button == 'S') {
        draw_segment(c, x + 2, y + 2, x + size - 2, y + 2, 2, color);
        draw_segment(c, x + 2, y + size - 2, x + size - 2, y + size - 2, 2,
                     color);
        draw_segment(c, x + 2, y + 2, x + 2, y + size - 2, 2, color);
        draw_segment(c, x + size - 2, y + 2, x + size - 2, y + size - 2, 2,
                     color);
    } else {
        draw_segment(c, cx, y + 2, x + 2, y + size - 2, 2, color);
        draw_segment(c, cx, y + 2, x + size - 2, y + size - 2, 2, color);
        draw_segment(c, x + 2, y + size - 2, x + size - 2, y + size - 2, 2,
                     color);
    }
}

static void draw_footer(Canvas *c, const Layout *l, const Hint *hints,
                        int hint_count, const char *right_text, int right_led)
{
    int y = c->height - l->footer_h;
    int x = l->margin;
    int i;
    int glyph = l->text_small;
    int gap = l->text_small;

    fill_rect(c, l->margin, y, c->width - 2 * l->margin, 1, COL_BORDER);

    for (i = 0; i < hint_count; i++) {
        int label_w = line_width(l->text_small, hints[i].label);

        draw_button_glyph(c, x, y + (l->footer_h - glyph) / 2, glyph,
                          hints[i].button, hints[i].color);
        x += glyph + glyph / 3;
        draw_line(c, x, y + (l->footer_h - l->text_small) / 2, l->text_small,
                  COL_TEXT, hints[i].label);
        x += label_w + gap * 2;
    }

    if (right_text != NULL) {
        int tw = line_width(l->text_small, right_text);
        int tx = c->width - l->margin - tw;
        int ty = y + (l->footer_h - l->text_small) / 2;

        if (right_led >= 0) {
            int led = l->text_small / 2;
            int lx = tx - led - l->text_small / 2;

            fill_rect(c, lx, ty + l->text_small / 2 - led / 2, led, led,
                      right_led ? COL_GREEN : COL_AMBER);
        }

        draw_line(c, tx, ty, l->text_small,
                  right_led == 0 ? COL_AMBER : COL_DIM, right_text);
    }
}

/* ------------------------------------------------------------------------- */
/* Sidebar                                                                   */
/* ------------------------------------------------------------------------- */
#define UI_ICON_W 12
#define UI_ICON_H 12
#define UI_ICON_COUNT 4

/* Small monochrome icon atlas loaded once from USRDIR. Each row is a 12-bit
 * mask; drawing scales horizontal runs, avoiding per-frame image decoding. */
static unsigned short g_ui_icon_bits[UI_ICON_COUNT][UI_ICON_H];
static int g_ui_icons_loaded;

static int load_ui_icon_atlas(void)
{
    FILE *fp;
    char line[32];
    int width, height, count;
    int i, y, x;

    fp = fopen("/dev_hdd0/game/CHATGPT01/USRDIR/ui/icons.txt", "r");
    if (fp == NULL)
        return -1;

    if (fgets(line, sizeof(line), fp) == NULL ||
        strncmp(line, "PS3UI1", 6) != 0 ||
        fscanf(fp, "%d %d %d", &width, &height, &count) != 3 ||
        width != UI_ICON_W || height != UI_ICON_H ||
        count != UI_ICON_COUNT) {
        fclose(fp);
        return -1;
    }
    (void)fgetc(fp); /* consume the header newline */

    for (i = 0; i < UI_ICON_COUNT; i++) {
        for (y = 0; y < UI_ICON_H; y++) {
            if (fgets(line, sizeof(line), fp) == NULL) {
                fclose(fp);
                return -1;
            }
            for (x = 0; x < UI_ICON_W; x++) {
                if (line[x] != '0' && line[x] != '1') {
                    fclose(fp);
                    return -1;
                }
                if (line[x] == '1')
                    g_ui_icon_bits[i][y] |=
                        (unsigned short)(1u << (UI_ICON_W - 1 - x));
            }
        }
    }

    fclose(fp);
    g_ui_icons_loaded = 1;
    return 0;
}

static void draw_icon(Canvas *c, int x, int y, int size, int index,
                      u32 color)
{
    int cx = x + size / 2;
    int cy = y + size / 2;

    if (g_ui_icons_loaded && index >= 0 && index < UI_ICON_COUNT &&
        size >= UI_ICON_W) {
        int sy;
        for (sy = 0; sy < UI_ICON_H; sy++) {
            unsigned short bits = g_ui_icon_bits[index][sy];
            int dy0 = y + (sy * size) / UI_ICON_H;
            int dy1 = y + ((sy + 1) * size) / UI_ICON_H;
            int sx = 0;

            while (sx < UI_ICON_W) {
                int run_start;
                int dx0, dx1;
                while (sx < UI_ICON_W &&
                       !(bits & (1u << (UI_ICON_W - 1 - sx))))
                    sx++;
                run_start = sx;
                while (sx < UI_ICON_W &&
                       (bits & (1u << (UI_ICON_W - 1 - sx))))
                    sx++;
                if (sx > run_start) {
                    dx0 = x + (run_start * size) / UI_ICON_W;
                    dx1 = x + (sx * size) / UI_ICON_W;
                    fill_rect(c, dx0, dy0, dx1 - dx0, dy1 - dy0, color);
                }
            }
        }
        return;
    }

    if (index == 0) {
        /* chat bubble: outline with a tail */
        int t = 2;
        int bx = x + 1;
        int by = y + size / 5;
        int bw = size - 2;
        int bh = size * 3 / 5;

        draw_segment(c, bx, by, bx + bw, by, t, color);
        draw_segment(c, bx, by + bh, bx + bw, by + bh, t, color);
        draw_segment(c, bx, by, bx, by + bh, t, color);
        draw_segment(c, bx + bw, by, bx + bw, by + bh, t, color);
        draw_segment(c, bx + bw / 5, by + bh, bx + bw / 5, by + bh + size / 6,
                     t, color);
        draw_segment(c, bx + bw / 5, by + bh + size / 6, bx + bw / 3,
                     by + bh, t, color);
    } else if (index == 1) {
        /* clock */
        draw_ring(c, cx, cy, size / 2 - 1, 2, color);
        draw_segment(c, cx, cy, cx, cy - size / 3, 2, color);
        draw_segment(c, cx, cy, cx + size / 4, cy + size / 8, 2, color);
    } else if (index == 2) {
        /* five-point star */
        int outer = size / 2 - 1;
        int inner = outer * 9 / 20;
        int px[10], py[10];
        int i;

        for (i = 0; i < 10; i++) {
            double a = ((double)i * 36.0 - 90.0) *
                       3.14159265358979323846 / 180.0;
            double r = (i % 2 == 0) ? (double)outer : (double)inner;

            px[i] = cx + (int)(cos(a) * r);
            py[i] = cy + (int)(sin(a) * r);
        }

        for (i = 0; i < 10; i++)
            draw_segment(c, px[i], py[i], px[(i + 1) % 10],
                         py[(i + 1) % 10], 2, color);
    } else {
        /* gear */
        draw_ring(c, cx, cy, size / 3, 3, color);
        fill_rect(c, cx - 2, y, 4, size / 5, color);
        fill_rect(c, cx - 2, y + size - size / 5, 4, size / 5, color);
        fill_rect(c, x, cy - 2, size / 5, 4, color);
        fill_rect(c, x + size - size / 5, cy - 2, size / 5, 4, color);
    }
}

static void draw_sidebar(Canvas *c, const Layout *l, const AppState *app)
{
    int i;
    int pad = l->item_h / 5;

    for (i = 0; i < 4; i++) {
        int y = l->side_y + i * (l->item_h + l->item_gap);
        int selected = (i == app->menu_index);
        int icon = l->item_h - pad;
        u32 fill = selected ? COL_PURPLE_BG : COL_PANEL_2;
        u32 border = selected ? COL_PURPLE : COL_BORDER;

        if (selected) {
            /* soft glow behind the selected row */
            fill_round_rect(c, l->side_x - 2, y - 2, l->side_w + 4,
                            l->item_h + 4, l->item_h / 4, COL_GLOW);
        }

        draw_panel(c, l->side_x, y, l->side_w, l->item_h, l->item_h / 4,
                   fill, border);

        if (selected)
            fill_rect(c, l->side_x + 2, y + l->item_h / 4, 3,
                      l->item_h / 2, COL_PURPLE_HI);

        draw_icon(c, l->side_x + pad, y + (l->item_h - icon) / 2, icon,
                  i, selected ? COL_WHITE : COL_DIM);

        draw_line(c, l->side_x + pad + icon + pad,
                  y + (l->item_h - l->text_body) / 2, l->text_body,
                  selected ? COL_WHITE : COL_TEXT, MENU_LABELS_ACCENTED[i]);

        /* chevron */
        {
            int cxx = l->side_x + l->side_w - pad;
            int cyy = y + l->item_h / 2;
            int s = l->item_h / 7;

            draw_segment(c, cxx - s, cyy - s, cxx, cyy, 2,
                         selected ? COL_PURPLE_HI : COL_BORDER);
            draw_segment(c, cxx, cyy, cxx - s, cyy + s, 2,
                         selected ? COL_PURPLE_HI : COL_BORDER);
        }
    }
}

static void draw_welcome_box(Canvas *c, const Layout *l)
{
    int h = l->item_h * 3 / 2;
    int y = l->h - l->footer_h - l->margin - h;
    int pad = l->item_h / 5;
    int icon = l->text_body * 2;

    /* Keep clear of the last sidebar entry. */
    if (y < l->side_y + 4 * (l->item_h + l->item_gap))
        return;

    draw_panel(c, l->side_x, y, l->side_w, h, l->item_h / 4, COL_PANEL_2,
               COL_BORDER);

    draw_ring(c, l->side_x + pad + icon / 2, y + pad + icon / 2, icon / 2, 2,
              COL_PURPLE);
    draw_line(c, l->side_x + pad + icon / 2 - 1, y + pad + icon / 4, l->text_small,
              COL_PURPLE_HI, "i");

    draw_line(c, l->side_x + pad + icon + pad / 2, y + pad, l->text_small,
              COL_WHITE, "Bem-vindo ao PS3 CHATGPT!");

    draw_wrapped_text(c, l->side_x + pad + icon + pad / 2,
                      y + pad + l->text_small * 3 / 2, l->text_tiny, COL_DIM,
                      l->side_w - (pad * 3 + icon),
                      "Fa\u00e7a perguntas, explore ideias e muito mais.", 3);
}

/* ------------------------------------------------------------------------- */
/* Chat                                                                      */
/* ------------------------------------------------------------------------- */
static int bubble_measure(Message *m, const Layout *l, int max_w, int size,
                          int pad)
{
    int avail = max_w - 2 * pad;
    int i;

    (void)l;

    if (avail < size * 2)
        avail = size * 2;

    if (m->measured_gen == g_layout_gen)
        return m->span_count;

    m->span_count = wrap_text(m->text, size, avail, m->spans,
                              MAX_BUBBLE_LINES);

    m->bubble_w = 0;
    for (i = 0; i < m->span_count; i++) {
        static char tmp[MAX_INPUT_BYTES + 1];
        int len = m->spans[i].len;

        if (len > MAX_INPUT_BYTES)
            len = MAX_INPUT_BYTES;
        memcpy(tmp, m->text + m->spans[i].start, (size_t)len);
        tmp[len] = '\0';

        {
            int w = line_width(size, tmp);

            if (w > m->bubble_w)
                m->bubble_w = w;
        }
    }

    m->measured_gen = g_layout_gen;
    return m->span_count;
}

static int message_height(Message *m, const Layout *l, int max_w)
{
    int pad = l->text_body / 2;
    int line_h = l->text_body + l->text_body * 2 / 5;
    int lines = bubble_measure(m, l, max_w, l->text_body, pad);

    return lines * line_h + pad * 2;
}

static void draw_avatar(Canvas *c, int cx, int cy, int radius, int user)
{
    draw_ring(c, cx, cy, radius, 2, user ? COL_PURPLE : COL_PURPLE_DK);

    if (user) {
        int head = radius / 2;

        fill_rect(c, cx - head / 2, cy - radius / 2, head, head, COL_PURPLE_HI);
        fill_rect(c, cx - radius / 2, cy + 1, radius, head, COL_PURPLE_HI);
    } else {
        int size = radius;
        int w = line_width(size, "AI");

        draw_line(c, cx - w / 2, cy - size / 2, size, COL_WHITE, "AI");
    }
}

static void draw_message(Canvas *c, const Layout *l, Message *m, int y,
                         int content_x, int content_w)
{
    int align_right = (m->role == 0);
    int pad = l->text_body / 2;
    int line_h = l->text_body + l->text_body * 2 / 5;
    int lines = bubble_measure(m, l, content_w, l->text_body, pad);
    int bw = m->bubble_w + pad * 2;
    int bh = lines * line_h + pad * 2;
    int avatar_r = l->text_body * 3 / 4;
    int bx;
    int i;
    u32 fill = align_right ? COL_PURPLE_BG : COL_PANEL;
    u32 border = align_right ? COL_PURPLE : COL_BORDER;

    if (bw > content_w)
        bw = content_w;

    bx = align_right ? (content_x + content_w - bw) : content_x;

    if (align_right)
        fill_round_rect(c, bx - 2, y - 2, bw + 4, bh + 4, l->item_h / 6,
                        COL_GLOW);

    draw_panel(c, bx, y, bw, bh, l->item_h / 6, fill, border);

    for (i = 0; i < lines; i++)
        draw_span(c, bx + pad, y + pad + i * line_h, l->text_body, COL_WHITE,
                  m->text, m->spans[i]);

    if (align_right)
        draw_avatar(c, content_x + content_w + l->text_body + avatar_r,
                    y + bh / 2, avatar_r, 1);
    else
        draw_avatar(c, content_x - l->text_body - avatar_r,
                    y + bh / 2, avatar_r, 0);
}

static void draw_history(Canvas *c, const Layout *l, AppState *app,
                         int x, int y, int w, int h)
{
    int inner_pad = l->text_body;
    int avatar_r = l->text_body * 3 / 4;
    int avatar_col = l->text_body + 2 * avatar_r;
    int content_x = x + inner_pad + avatar_col;
    int content_w = w - inner_pad * 2 - avatar_col * 2;
    int max_w = content_w;
    int gap = l->text_small;
    int total = 0;
    int i, yy;
    int viewport;
    int top, bottom;

    draw_panel(c, x, y, w, h, l->item_h / 3, COL_PANEL_2, COL_BORDER);

    viewport = h - inner_pad * 2;
    top = y + inner_pad;
    bottom = y + h - inner_pad;

    for (i = 0; i < app->message_count; i++)
        total += message_height(&app->messages[i], l, max_w) + gap;
    if (total > 0)
        total -= gap;

    app->scroll = clamp_int(app->scroll, 0, total > viewport ? total - viewport : 0);

    yy = bottom - total + app->scroll;

    for (i = 0; i < app->message_count; i++) {
        Message *m = &app->messages[i];
        int mh = message_height(m, l, max_w);

        if (yy + mh >= top && yy <= bottom)
            draw_message(c, l, m, yy, content_x, content_w);

        yy += mh + gap;
    }

    if (app->message_count == 0) {
        draw_line_in(c, x + inner_pad, y, w - inner_pad * 2, h, l->text_body,
                     COL_DIM, "Nenhuma mensagem ainda.", 1);
    }

    /* scroll indicator */
    if (total > viewport) {
        int track_h = h - inner_pad * 2;
        int thumb_h = track_h * viewport / total;
        int max_scroll = total - viewport;
        int pos = track_h - thumb_h -
                  (track_h - thumb_h) * app->scroll / (max_scroll ? max_scroll : 1);

        if (thumb_h < l->text_small)
            thumb_h = l->text_small;

        fill_rect(c, x + w - inner_pad / 2 - 2, y + inner_pad + pos, 3,
                  thumb_h, COL_PURPLE_DK);
    }
}

static void draw_input(Canvas *c, const Layout *l, const AppState *app,
                       int cursor_on)
{
    int x = l->panel_x;
    int y = l->input_y;
    int w = l->panel_w;
    int h = l->input_h;
    int btn_w = w * 190 / 1000;
    int pad = l->text_body;
    int field_x = x + pad;
    int field_w = w - pad * 3 - btn_w;
    int field_h = h - pad * 2;
    int avail;
    int counter_w;
    char counter[16];
    int line_h;
    int max_lines;
    int lines;
    int caret_line = 0;
    int caret_start = 0;
    int caret_col = 0;
    int caret_x = field_x;
    int caret_y = y + pad;
    int first_line;
    int block_y;
    int i;
    static Span input_spans[MAX_INPUT_CHARS + 1];
    Canvas saved;

    /* Glow + panel: the box is the visual focus of the screen. */
    fill_round_rect(c, x - 3, y - 3, w + 6, h + 6, l->item_h / 4, COL_GLOW);
    draw_panel(c, x, y, w, h, l->item_h / 4, COL_PANEL, COL_PURPLE);

    avail = field_w - pad / 2;

    /* Wrap automatically at the available field width. Explicit newlines
     * remain respected, while long words are split at UTF-8 boundaries. */
    line_h = l->text_body + l->text_body / 3;
    max_lines = field_h / line_h;
    if (max_lines < 1)
        max_lines = 1;
    lines = wrap_text(app->input, l->text_body, avail, input_spans,
                      MAX_INPUT_CHARS + 1);
    for (i = 0; i < lines; i++) {
        int end = input_spans[i].start + input_spans[i].len;
        if (app->input_cursor < input_spans[i].start) {
            caret_line = i;
            caret_col = 0;
            break;
        }
        if (app->input_cursor <= end) {
            caret_line = i;
            caret_col = app->input_cursor - input_spans[i].start;
            break;
        }
        if (i == lines - 1) {
            caret_line = i;
            caret_col = input_spans[i].len;
        }
    }

    first_line = caret_line - max_lines + 1;
    if (first_line < 0)
        first_line = 0;
    if (first_line > lines - max_lines)
        first_line = lines - max_lines;
    if (first_line < 0)
        first_line = 0;

    block_y = y + pad;
    if (lines <= max_lines)
        block_y += (field_h - lines * line_h) / 2;

    /* Text is painted inside the field only: a long line is cut at the field
     * edge instead of running under the counter or the send button. */
    saved = *c;
    canvas_clip(c, field_x, y + pad, avail, field_h);

    if (app->input_len == 0) {
        draw_line(c, field_x, y + pad + (field_h - l->text_body) / 2,
                  l->text_body, COL_DIM, "Digite sua mensagem aqui...");
        caret_x = field_x;
        caret_y = y + pad + (field_h - l->text_body) / 2;
    } else {
        static char linebuf[MAX_INPUT_BYTES + 1];

        for (i = first_line; i < first_line + max_lines && i < lines; i++) {
            int len = input_spans[i].len;
            int ty = block_y + (i - first_line) * line_h;

            if (len > MAX_INPUT_BYTES)
                len = MAX_INPUT_BYTES;
            memcpy(linebuf, app->input + input_spans[i].start, (size_t)len);
            linebuf[len] = '\0';
            draw_line(c, field_x, ty, l->text_body, COL_WHITE, linebuf);

            if (i == caret_line) {
                int col = caret_col;
                if (col < 0) col = 0;
                if (col > len) col = len;
                caret_x = field_x + slice_width(linebuf, col, l->text_body);
                caret_y = ty;
            }
        }
    }

    *c = saved;

    if (cursor_on) {
        int cursor_h = l->text_body + l->text_body / 3;

        fill_rect(c, caret_x + 1, caret_y - l->text_body / 4, 2, cursor_h,
                  COL_PURPLE_HI);
    }

    snprintf(counter, sizeof(counter), "%d/%d", app->input_chars,
             MAX_INPUT_CHARS);
    counter_w = line_width(l->text_tiny, counter);
    draw_line(c, field_x + field_w - counter_w - pad / 2,
              y + h - l->text_tiny - pad / 2, l->text_tiny,
              app->input_chars >= MAX_INPUT_CHARS ? COL_AMBER : COL_DIM,
              counter);

    /* Send button */
    {
        int bx = x + w - pad - btn_w;
        int by = y + pad;
        int bh = h - pad * 2;
        int label_y = by + (bh - l->text_body) / 2;
        int icon_x = bx + pad;
        int icon_y = by + bh / 2;

        fill_round_rect(c, bx, by, btn_w, bh, bh / 4, COL_PURPLE);
        /* paper plane */
        draw_segment(c, icon_x, icon_y - l->text_body / 2,
                     icon_x + l->text_body, icon_y, 2, COL_WHITE);
        draw_segment(c, icon_x + l->text_body, icon_y, icon_x,
                     icon_y + l->text_body / 2, 2, COL_WHITE);
        draw_segment(c, icon_x, icon_y - l->text_body / 2, icon_x,
                     icon_y + l->text_body / 2, 2, COL_WHITE);

        draw_line(c, icon_x + l->text_body + pad / 2, label_y, l->text_body,
                  COL_WHITE, "Enviar");
    }
}

static void draw_suggestions(Canvas *c, const Layout *l, const AppState *app)
{
    int x = l->panel_x;
    int y = l->input_y - l->input_h - 8;
    int card_h = l->text_body * 2 + l->text_small;
    int count = 4;
    int i;
    int h = count * (card_h + l->text_small) + l->text_title +
            l->text_small * 3;

    y = clamp_int(y - h, l->panel_y, y - h);
    if (y + h > l->input_y - 8)
        h = l->input_y - 8 - y;

    draw_panel(c, x, y, l->panel_w, h, l->item_h / 3, COL_PANEL, COL_PURPLE);

    draw_line(c, x + l->text_body, y + l->text_small, l->text_body,
              COL_WHITE, "Sugest\u00f5es");
    draw_line_right(c, x + l->panel_w - l->text_body, y + l->text_small,
                    l->text_tiny, COL_DIM, "\u25b3 FECHAR");

    for (i = 0; i < count; i++) {
        int cy = y + l->text_title + l->text_small +
                 i * (card_h + l->text_small);
        int cx = x + l->text_body;
        int cw = l->panel_w - l->text_body * 2;
        int selected = (i == app->suggestion_index);

        if (cy + card_h > y + h)
            break;

        draw_panel(c, cx, cy, cw, card_h, l->item_h / 6,
                   selected ? COL_PURPLE_BG : COL_PANEL_2,
                   selected ? COL_PURPLE : COL_BORDER);

        draw_line(c, cx + l->text_body, cy + l->text_small / 2,
                  l->text_body, selected ? COL_WHITE : COL_TEXT,
                  SUGGESTIONS[i]);
        draw_line(c, cx + l->text_body,
                  cy + l->text_small / 2 + l->text_body + l->text_tiny / 2,
                  l->text_tiny, COL_DIM,
                  "X para usar esta sugest\u00e3o");
    }
}

/* ------------------------------------------------------------------------- */
/* Menu                                                                      */
/* ------------------------------------------------------------------------- */
static void draw_menu_hero(Canvas *c, const Layout *l)
{
    int x = l->panel_x;
    int y = l->panel_y;
    int w = l->panel_w;
    int h = l->h - l->footer_h - l->margin - y;
    int cx = x + w / 2;
    int cy = y + h * 42 / 100;
    int r = h / 5;

    draw_panel(c, x, y, w, h, l->item_h / 3, COL_PANEL_2, COL_BORDER);

    /* Orbit rings around the mark. */
    draw_ring(c, cx, cy, r + h / 16, 2, COL_PURPLE_DK);
    draw_progress_ring(c, cx, cy, r + h / 16, 3, 620, COL_PURPLE);
    draw_progress_ring(c, cx, cy, r + h / 16, 3, 120, COL_PURPLE_HI);

    /* Stylised mark: three interlocking rings around a core. */
    {
        int i;
        int lobe = r / 3;

        for (i = 0; i < 3; i++) {
            double a = ((double)i * 120.0 - 90.0) *
                       3.14159265358979323846 / 180.0;
            int lx = cx + (int)(cos(a) * (double)lobe);
            int ly = cy + (int)(sin(a) * (double)lobe);

            draw_ring(c, lx, ly, lobe, 3, i == 0 ? COL_PURPLE_HI : COL_PURPLE);
        }

        fill_rect(c, cx - r / 12, cy - r / 12, r / 6, r / 6, COL_WHITE);
    }

    draw_line_centered(c, cy + r + h / 12, l->text_big, COL_WHITE, "ChatGPT");
    draw_line_centered(c, cy + r + h / 12 + l->text_big * 3 / 2, l->text_small,
                       COL_DIM, "SEU ASSISTENTE DE IA NO PS3");

    draw_line_centered(c, y + h - l->text_body * 3, l->text_small, COL_AMBER,
                       "MODO LOCAL - NENHUMA IA CONECTADA");
    draw_line_centered(c, y + h - l->text_body * 3 + l->text_small * 3 / 2,
                       l->text_tiny, COL_DIM,
                       "A ponte com o servi\u00e7o de IA entra na pr\u00f3xima etapa");
}

/* ------------------------------------------------------------------------- */
/* Settings                                                                  */
/* ------------------------------------------------------------------------- */
static void draw_setting_row(Canvas *c, const Layout *l, int x, int y, int w,
                             const char *label, const char *value, u32 color)
{
    int h = l->text_body * 2;

    draw_line(c, x, y, l->text_small, COL_DIM, label);
    draw_line_right(c, x + w, y, l->text_small, color, value);
    fill_rect(c, x, y + h, w, 1, COL_BORDER);
}

static void draw_settings(Canvas *c, const Layout *l, int freetype_ok,
                          u16 width, u16 height)
{
    int x = l->panel_x;
    int y = l->panel_y;
    int w = l->panel_w;
    int h = l->h - l->footer_h - l->margin - y;
    int pad = l->text_body * 2;
    int row = y + pad + l->text_title + l->text_body + l->text_small * 2;
    int iw = w - pad * 2;
    char resolution[32];
    char kb[32];

    draw_panel(c, x, y, w, h, l->item_h / 3, COL_PANEL_2, COL_BORDER);

    draw_line(c, x + pad, y + pad, l->text_title, COL_WHITE, "Configura\u00e7\u00f5es");
    draw_line(c, x + pad, y + pad + l->text_title + l->text_tiny,
              l->text_small, COL_DIM,
              "Informa\u00e7\u00f5es locais desta compila\u00e7\u00e3o");

    snprintf(resolution, sizeof(resolution), "%ux%u XRGB", width, height);
    snprintf(kb, sizeof(kb), "%s", input_keyboard_connected()
             ? "CONECTADO" : "AUSENTE");

    draw_setting_row(c, l, x + pad, row, iw, "RESOLU\u00c7\u00c3O", resolution,
                     COL_TEXT);
    row += l->text_body * 2 + l->text_small;
    draw_setting_row(c, l, x + pad, row, iw, "TECLADO USB", kb,
                     input_keyboard_connected() ? COL_GREEN : COL_AMBER);
    row += l->text_body * 2 + l->text_small;
    draw_setting_row(c, l, x + pad, row, iw, "CONTROLE",
                     input_pad_connected() ? "CONECTADO" : "AUSENTE",
                     input_pad_connected() ? COL_GREEN : COL_AMBER);
    row += l->text_body * 2 + l->text_small;
    draw_setting_row(c, l, x + pad, row, iw, "FONTE INTER / FREETYPE",
                     freetype_ok ? "CARREGADA" : "FALLBACK BITMAP",
                     freetype_ok ? COL_GREEN : COL_AMBER);
    row += l->text_body * 2 + l->text_small;
    draw_setting_row(c, l, x + pad, row, iw, "MODO", "LOCAL / OFFLINE",
                     COL_TEXT);
    row += l->text_body * 2 + l->text_small;
    draw_setting_row(c, l, x + pad, row, iw, "SA\u00cdDA",
                     "SEGURE O C\u00cdRCULO POR 5 SEGUNDOS", COL_TEXT);

    row += l->text_body * 3;

    draw_line(c, x + pad, row, l->text_small, COL_DIM,
              "Os cr\u00e9ditos aparecem na inicializa\u00e7\u00e3o.");
}

/* ------------------------------------------------------------------------- */
/* Credits                                                                   */
/* ------------------------------------------------------------------------- */
static void draw_credits(Canvas *c, const Layout *l, unsigned frame,
                         int freetype_ok)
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

    /* Same pixel sizes the first phase used: one bitmap scale step == one
     * FONT_UNIT of Inter, so the credits keep their proven proportions. */
    size = FONT_UNIT * scale;
    title_size = c->height / 20;

    fill_background(c);
    draw_corner_ticks(c, l, COL_PANEL);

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
        int ft_size = l->text_small;

        y += size * 3 / 2;
        draw_line_centered(c, y, ft_size, ft_color, ft_status);
    }

    if (blink)
        fill_rect(c, center - 3 * scale, c->height - 70, 6 * scale,
                  3 * scale, COL_CYAN);
}

static void draw_mouse_cursor(Canvas *c, int x, int y)
{
    int row;

    /* White arrow with a dark outline and a small purple edge. */
    for (row = 0; row <= 12; row++)
        fill_rect(c, x, y + row, row + 1, 1, COL_WHITE);
    for (row = 13; row <= 20; row++)
        fill_rect(c, x + 5, y + row, 5, 1, COL_WHITE);

    draw_segment(c, x, y, x + 13, y + 13, 2, COL_PURPLE_DK);
    draw_segment(c, x + 13, y + 13, x + 9, y + 14, 2, COL_PURPLE_DK);
    draw_segment(c, x + 9, y + 14, x + 13, y + 21, 2, COL_PURPLE_DK);
    draw_segment(c, x + 13, y + 21, x + 8, y + 23, 2, COL_PURPLE_DK);
    draw_segment(c, x + 8, y + 23, x + 4, y + 15, 2, COL_PURPLE_DK);
    draw_segment(c, x + 4, y + 15, x, y + 12, 2, COL_PURPLE_DK);
    draw_segment(c, x, y + 12, x, y, 2, COL_PURPLE_HI);
}


/* Exit confirmation shown from the home/chat screen. */
static void exit_dialog_bounds(const Layout *l, int *x, int *y, int *w,
                               int *h, int *button_w, int *button_y)
{
    *w = l->w * 46 / 100;
    if (*w > 560) *w = 560;
    if (*w < 300) *w = 300;
    *h = l->h * 30 / 100;
    if (*h < 150) *h = 150;
    *x = (l->w - *w) / 2;
    *y = (l->h - *h) / 2;
    *button_w = *w / 3;
    *button_y = *y + *h - l->text_body * 3;
}

static void draw_exit_dialog(Canvas *c, const Layout *l,
                             const AppState *app)
{
    int x, y, w, h, bw, by, gap, bx;
    exit_dialog_bounds(l, &x, &y, &w, &h, &bw, &by);
    fill_rect(c, 0, 0, c->width, c->height, 0x00070410u);
    draw_panel(c, x, y, w, h, l->item_h / 3, COL_PANEL_2, COL_PURPLE);
    draw_line_centered(c, y + l->text_body * 2, l->text_title,
                       COL_WHITE, "Deseja sair do app?");
    draw_line_centered(c, y + l->text_body * 4, l->text_small,
                       COL_DIM, "Voce voltara para o XMB do PS3");
    gap = l->text_body;
    bx = x + (w - (bw * 2 + gap)) / 2;
    fill_round_rect(c, bx, by, bw, l->text_body * 2,
                    l->text_body / 2,
                    app->exit_choice == 0 ? COL_PURPLE : COL_PANEL);
    draw_line(c, bx + (bw - line_width(l->text_small, "SIM")) / 2,
              by + (l->text_body * 2 - l->text_small) / 2,
              l->text_small, COL_WHITE, "SIM");
    fill_round_rect(c, bx + bw + gap, by, bw, l->text_body * 2,
                    l->text_body / 2,
                    app->exit_choice == 1 ? COL_PURPLE : COL_PANEL);
    draw_line(c, bx + bw + gap +
              (bw - line_width(l->text_small, "NAO")) / 2,
              by + (l->text_body * 2 - l->text_small) / 2,
              l->text_small, COL_WHITE, "NAO");
}

/* ------------------------------------------------------------------------- */
/* Scene                                                                     */
/* ------------------------------------------------------------------------- */
/* Minimal header and centered welcome message for the rebuilt home screen. */
static void draw_new_header(Canvas *c, const Layout *l, int circle_progress)
{
    int x = l->margin;
    int cy = l->header_h / 2;
    int icon = l->text_title + 8;
    int title_x = x + icon + l->text_small;

    draw_ring(c, x + icon / 2, cy, icon / 2, 3, COL_PURPLE_HI);
    draw_ring(c, x + icon / 2, cy, icon / 3, 2, COL_PURPLE);
    draw_line(c, title_x, cy - l->text_title / 2, l->text_title,
              COL_WHITE, "PS3");
    title_x += line_width(l->text_title, "PS3") + l->text_small / 2;
    draw_line(c, title_x, cy - l->text_title / 2, l->text_title,
              COL_PURPLE_HI, "ChatGPT");
    if (circle_progress > 0)
        draw_progress_ring(c, c->width - l->margin - l->text_small,
                           cy, l->text_small, 3, circle_progress,
                           COL_PURPLE_HI);
    fill_rect(c, 0, l->header_h - 1, c->width, 1, COL_BORDER);
}

static void draw_welcome_message(Canvas *c, const Layout *l)
{
    const char *msg = "Pronto quando voce quiser.";
    int size = l->text_big;
    int x = (l->w - line_width(size, msg)) / 2;
    int y = l->panel_y + (l->input_y - l->panel_y) / 2 - size / 2;
    draw_line(c, x, y, size, COL_WHITE, msg);
}

static void render_scene(Canvas *c, const Layout *l, AppState *app,
                         unsigned frame, int cursor_on, int circle_progress,
                         u16 width, u16 height)
{
    if (g_layout_gen != width * 4096 + height) {
        g_layout_gen = width * 4096 + height;
        {
            int i;
            for (i = 0; i < app->message_count; i++)
                app->messages[i].measured_gen = 0;
        }
    }

    if (app->screen == SCREEN_CREDITS) {
        draw_credits(c, l, frame, g_freetype_ok);
        return;
    }

    fill_background(c);
    if (canvas_intersects(c, 0, 0, l->w, l->header_h + 2))
        draw_new_header(c, l, circle_progress);

    if (app->screen == SCREEN_SETTINGS) {
        if (canvas_intersects(c, l->panel_x, l->panel_y,
                              l->panel_w, l->input_y - l->panel_y))
            draw_settings(c, l, g_freetype_ok, width, height);
        return;
    }

    if (app->message_count == 0) {
        if (canvas_intersects(c, l->panel_x, l->panel_y,
                              l->panel_w, l->input_y - l->panel_y))
            draw_welcome_message(c, l);
    } else if (canvas_intersects(c, l->panel_x, l->panel_y,
                                 l->panel_w, l->input_y - l->panel_y)) {
        draw_history(c, l, app, l->panel_x, l->panel_y, l->panel_w,
                     l->input_y - l->panel_y - l->text_small);
    }

    if (canvas_intersects(c, l->panel_x - 6, l->input_y - 6,
                          l->panel_w + 12, l->input_h + 12))
        draw_input(c, l, app, cursor_on);

    if (app->show_suggestions) {
        int sy = l->input_y - l->input_h - 8;
        int card_h = l->text_body * 2 + l->text_small;
        int sh = 4 * (card_h + l->text_small) + l->text_title +
                 l->text_small * 3;
        sy = clamp_int(sy - sh, l->panel_y, sy - sh);
        if (sy + sh > l->input_y - 8)
            sh = l->input_y - 8 - sy;
        if (canvas_intersects(c, l->panel_x - 4, sy - 4,
                              l->panel_w + 8, sh + 8))
            draw_suggestions(c, l, app);
    }
    if (app->exit_confirm)
        draw_exit_dialog(c, l, app);
}

/* ------------------------------------------------------------------------- */
/* Input handling                                                            */
/* ------------------------------------------------------------------------- */
static void open_chat(AppState *app, int scroll_top)
{
    app->screen = SCREEN_CHAT;
    app->show_suggestions = 0;
    app->menu_index = scroll_top ? 1 : 0;
    app->input_cursor = app->input_len;

    /* The history view clamps the offset to the real content height. */
    app->scroll = scroll_top ? (1 << 28) : 0;
}

/* Start a genuinely new conversation instead of reopening the old history. */
static void start_new_chat(AppState *app)
{
    app->message_count = 0;
    input_clear(app);
    app->scroll = 0;
    app->show_suggestions = 0;
    app->suggestion_index = 0;
    open_chat(app, 0);
}

static void handle_event(AppState *app, const InputEvent *ev)
{
    if (app->exit_confirm) {
        if (ev->type == EV_LEFT || ev->type == EV_RIGHT ||
            ev->type == EV_UP || ev->type == EV_DOWN) {
            app->exit_choice = 1 - app->exit_choice;
        } else if (ev->type == EV_CONFIRM) {
            if (app->exit_choice == 0)
                input_request_quit();
            else
                app->exit_confirm = 0;
        } else if (ev->type == EV_CANCEL) {
            app->exit_confirm = 0;
        }
        return;
    }

    switch (app->screen) {
    case SCREEN_CREDITS:
        if (ev->type != EV_NONE)
            app->screen = SCREEN_MENU;
        break;

    case SCREEN_MENU:
        switch (ev->type) {
        case EV_UP:
        case EV_SCROLL_UP:
            app->menu_index = (app->menu_index + 3) % 4;
            break;
        case EV_DOWN:
        case EV_SCROLL_DOWN:
        case EV_PAGE_DOWN:
            app->menu_index = (app->menu_index + 1) % 4;
            break;
        case EV_PAGE_UP:
            app->menu_index = (app->menu_index + 3) % 4;
            break;
        case EV_CONFIRM:
            switch (app->menu_index) {
            case 0:
                start_new_chat(app);
                break;
            case 1:
                /* Never expose a fake/offline conversation history. The bridge
                 * will set g_ai_connected after a successful handshake. */
                if (g_ai_connected)
                    open_chat(app, 1);
                break;
            case 2:
                open_chat(app, 0);
                app->show_suggestions = 1;
                app->suggestion_index = 0;
                break;
            default:
                app->screen = SCREEN_SETTINGS;
                break;
            }
            break;
        case EV_SQUARE:
            open_chat(app, 0);
            app->show_suggestions = 1;
            app->suggestion_index = 0;
            break;
        case EV_TRIANGLE:
            app->screen = SCREEN_SETTINGS;
            break;
        default:
            break;
        }
        break;

    case SCREEN_SETTINGS:
        if (ev->type == EV_CANCEL || ev->type == EV_CONFIRM ||
            ev->type == EV_TRIANGLE)
            app->screen = SCREEN_MENU;
        break;

    case SCREEN_CHAT:
        if (app->show_suggestions) {
            switch (ev->type) {
            case EV_UP:
                app->suggestion_index = (app->suggestion_index + 3) % 4;
                break;
            case EV_DOWN:
                app->suggestion_index = (app->suggestion_index + 1) % 4;
                break;
            case EV_CONFIRM:
                {
                    const char *p = SUGGESTIONS[app->suggestion_index];

                    input_clear(app);
                    while (*p != '\0') {
                        int cp = decode_char(&p);

                        if (cp > 0)
                            input_append(app, (u32)cp);
                    }
                }
                app->show_suggestions = 0;
                app->input_cursor = app->input_len;
                break;
            case EV_CANCEL:
            case EV_TRIANGLE:
                app->show_suggestions = 0;
                break;
            default:
                break;
            }
            break;
        }

        switch (ev->type) {
        case EV_TEXT:
            input_append(app, ev->codepoint);
            break;
        case EV_BACKSPACE:
            input_backspace(app);
            break;
        case EV_DELETE:
            input_delete(app);
            break;
        case EV_LEFT:
            input_move_left(app);
            break;
        case EV_RIGHT:
            input_move_right(app);
            break;
        case EV_HOME:
            input_home(app);
            break;
        case EV_END:
            input_end(app);
            break;
        case EV_NEWLINE:
            input_append(app, '\n');
            break;
        case EV_SUBMIT:
        case EV_CONFIRM:
            chat_send(app);
            break;
        case EV_SQUARE:
            input_clear(app);
            break;
        case EV_TRIANGLE:
            app->show_suggestions = 1;
            app->suggestion_index = 0;
            break;
        case EV_CANCEL:
            app->exit_confirm = 1;
            app->exit_choice = 1;
            break;
        case EV_UP:
        case EV_SCROLL_UP:
            app->scroll += 40;
            break;
        case EV_DOWN:
        case EV_SCROLL_DOWN:
            app->scroll -= 40;
            if (app->scroll < 0)
                app->scroll = 0;
            break;
        case EV_PAGE_UP:
            app->scroll += 300;
            break;
        case EV_PAGE_DOWN:
            app->scroll -= 300;
            if (app->scroll < 0)
                app->scroll = 0;
            break;
        default:
            break;
        }
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* Repaint regions                                                           */
/* ------------------------------------------------------------------------- */
/* The scene is always drawn with the same code, but clipped to the rectangle
 * a change can actually touch. A caret blink or a menu move then costs a few
 * thousand pixels instead of a full 1280x720 repaint, which is what keeps the
 * pad responsive while the UI is otherwise idle. */

static int g_current_buffer;
static int g_have_presented;      /* display buffer that is not on screen */
static int g_need_repaint;        /* the whole frame must be rebuilt */
static volatile int g_menu_open;  /* XMB overlay is on top of the application */

static Rect rect_make(int x, int y, int w, int h)
{
    Rect r;

    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

static Rect rect_union(Rect a, Rect b)
{
    int x0, y0, x1, y1;

    if (a.w <= 0 || a.h <= 0)
        return b;
    if (b.w <= 0 || b.h <= 0)
        return a;

    x0 = a.x < b.x ? a.x : b.x;
    y0 = a.y < b.y ? a.y : b.y;
    x1 = (a.x + a.w) > (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    y1 = (a.y + a.h) > (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);

    return rect_make(x0, y0, x1 - x0, y1 - y0);
}

static Rect region_full(int w, int h)
{
    return rect_make(0, 0, w, h);
}

static Rect region_header(const Layout *l)
{
    return rect_make(0, 0, l->w, l->header_h + 2);
}

static Rect region_sidebar(const Layout *l)
{
    int h = 3 * (l->item_h + l->item_gap) + l->item_h + 8;

    return rect_make(l->side_x - 4, l->side_y - 4, l->side_w + 8, h);
}

static Rect region_history(const Layout *l)
{
    int h = l->input_y - l->panel_y - l->text_small;

    return rect_make(l->panel_x - 4, l->panel_y - 4, l->panel_w + 8, h + 8);
}

static Rect region_input(const Layout *l)
{
    return rect_make(l->panel_x - 6, l->input_y - 6, l->panel_w + 12,
                     l->input_h + 12);
}

static Rect region_suggestions(const Layout *l)
{
    int y = l->input_y - l->input_h - 8;
    int card_h = l->text_body * 2 + l->text_small;
    int h = 4 * (card_h + l->text_small) + l->text_title +
            l->text_small * 3;

    y = clamp_int(y - h, l->panel_y, y - h);
    if (y + h > l->input_y - 8)
        h = l->input_y - 8 - y;

    return rect_make(l->panel_x - 4, y - 4, l->panel_w + 8, h + 8);
}

static Rect region_mouse_cursor(int x, int y)
{
    return rect_make(x - 3, y - 3, 22, 28);
}

/* Which part of the screen an event can change. Anything not listed here
 * falls back to a full repaint, which is always correct, just slower. */
static Rect dirty_for_event(const AppState *app, const InputEvent *ev,
                            const Layout *l, int width, int height)
{
    Rect full = region_full(width, height);

    if (app->screen == SCREEN_MENU) {
        switch (ev->type) {
        case EV_UP:
        case EV_DOWN:
        case EV_SCROLL_UP:
        case EV_SCROLL_DOWN:
        case EV_PAGE_UP:
        case EV_PAGE_DOWN:
            return region_sidebar(l);
        default:
            return full;
        }
    }

    if (app->screen != SCREEN_CHAT)
        return full;

    if (app->show_suggestions) {
        if (ev->type == EV_UP || ev->type == EV_DOWN)
            return region_suggestions(l);
        return full;
    }

    switch (ev->type) {
    case EV_TEXT:
    case EV_BACKSPACE:
    case EV_DELETE:
    case EV_LEFT:
    case EV_RIGHT:
    case EV_HOME:
    case EV_END:
    case EV_NEWLINE:
    case EV_SQUARE:
        return region_input(l);
    case EV_UP:
    case EV_DOWN:
    case EV_SCROLL_UP:
    case EV_SCROLL_DOWN:
    case EV_PAGE_UP:
    case EV_PAGE_DOWN:
        return region_history(l);
    default:
        return full;
    }
}

/* Paint independent dirty regions and perform one framebuffer flip. */
static void paint_regions(AppState *app, const Layout *l, Rect *areas,
                          int area_count, unsigned frame, int cursor_on,
                          int circle_progress, int mouse_x, int mouse_y,
                          int mouse_visible, int width, int height)
{
    Canvas c;
    int back = g_current_buffer, i;
    u32 *src, *dst;
    if (areas == NULL || area_count <= 0) return;
    for (i = 0; i < area_count; i++) {
        Rect *a = &areas[i];
        if (a->x < 0) { a->w += a->x; a->x = 0; }
        if (a->y < 0) { a->h += a->y; a->y = 0; }
        if (a->x + a->w > width) a->w = width - a->x;
        if (a->y + a->h > height) a->h = height - a->y;
    }
    if (g_have_presented) fb_wait();
    for (i = 0; i < area_count; i++) {
        Rect *a = &areas[i];
        if (a->w <= 0 || a->h <= 0) continue;
        canvas_begin(&c, back, width, height);
        canvas_clip(&c, a->x, a->y, a->w, a->h);
        render_scene(&c, l, app, frame, cursor_on, circle_progress,
                     (u16)width, (u16)height);
        if (mouse_visible) draw_mouse_cursor(&c, mouse_x, mouse_y);
    }
    fb_present(back);
    g_have_presented = 1;
    src = fb_buffer_ptr(back);
    dst = fb_buffer_ptr(back ^ 1);
    if (src != NULL && dst != NULL) {
        for (i = 0; i < area_count; i++) {
            Rect *a = &areas[i];
            int row;
            if (a->w <= 0 || a->h <= 0) continue;
            for (row = a->y; row < a->y + a->h; row++)
                memcpy(dst + (size_t)row * width + a->x,
                       src + (size_t)row * width + a->x,
                       (size_t)a->w * sizeof(u32));
        }
    }
    g_current_buffer = back ^ 1;
}
static void paint(AppState *app, const Layout *l, Rect area, unsigned frame,
                  int cursor_on, int circle_progress, int mouse_x, int mouse_y,
                  int mouse_visible, int width, int height)
{
    paint_regions(app, l, &area, 1, frame, cursor_on, circle_progress,
                  mouse_x, mouse_y, mouse_visible, width, height);
}

/* ------------------------------------------------------------------------- */
/* Entry point                                                               */
/* ------------------------------------------------------------------------- */
static s32 g_sysutil_slot = -1;

static void sysutil_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    /* XMB quit request. The controller path is the Circle hold in input.c. */
    if (status == SYSUTIL_EXIT_GAME) {
        input_request_quit();
    } else if (status == SYSUTIL_MENU_OPEN) {
        /* The XMB overlay takes the display: stop drawing and flipping until
         * it closes, otherwise the overlay crawls. */
        g_menu_open = 1;
    } else if (status == SYSUTIL_MENU_CLOSE) {
        g_menu_open = 0;
        g_need_repaint = 1;
    }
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

/* Preview hooks: only present when the host harness sets them, so a real PS3
 * always starts with the credits and the menu. */
static void apply_preview_hooks(AppState *app, int *hold_credits)
{
    const char *screen = getenv("PS3CHAT_PREVIEW");
    const char *seed = getenv("PS3CHAT_PREVIEW_MESSAGE");
    const char *text = getenv("PS3CHAT_PREVIEW_INPUT");

    if (screen == NULL)
        return;

    *hold_credits = 1;

    if (strcmp(screen, "menu") == 0) {
        app->screen = SCREEN_MENU;
    } else if (strcmp(screen, "chat") == 0) {
        app->screen = SCREEN_CHAT;
    } else if (strcmp(screen, "suggestions") == 0) {
        app->screen = SCREEN_CHAT;
        app->show_suggestions = 1;
    } else if (strcmp(screen, "settings") == 0) {
        app->screen = SCREEN_SETTINGS;
    }

    if (seed != NULL)
        message_add(app, 0, seed);

    if (text != NULL) {
        const char *p = text;

        while (*p != '\0') {
            int cp = decode_char(&p);

            if (cp > 0)
                input_append(app, (u32)cp);
        }
    }
}

/* Every startup step is logged before and after the call, so a failure on
 * hardware leaves a trace of the last step that ran. */
static void boot_log(const char *step)
{
    printf("PS3 CHATGPT: %s\n", step);
    fflush(stdout);
}

int main(void)
{
    u16 width = 0, height = 0;
    unsigned frame = 0;
    u64 credits_start = 0;
    int hold_credits = 0;
    int cursor_on = 0;
    int last_circle = -1;
    u64 last_circle_draw = 0;
    int last_mouse_x = -1;
    int last_mouse_y = -1;
    int last_mouse_visible = 0;
    int last_kb = -1;
    int last_pad = -1;
    int rc;
    /* Static, not automatic: the message history is ~145 KB and the PPU thread
     * stack is small. Keeping it in .bss leaves main() with a frame of a few
     * hundred bytes, like the first phase that booted on hardware. */
    static AppState app;
    Layout layout;

    boot_log("boot: fb_init");
    rc = fb_init(&width, &height);
    printf("PS3 CHATGPT: fb_init rc=%d (%ux%u)\n", rc, width, height);
    fflush(stdout);
    if (rc != 0) {
        printf("PS3 CHATGPT: framebuffer init failed, exiting\n");
        fflush(stdout);
        return 1;
    }

    boot_log("boot: framebuffer ready");

    rc = fb_freetype_test(
        "/dev_hdd0/game/CHATGPT01/USRDIR/fonts/Inter-Regular.ttf");
    g_freetype_ok = (rc == 0);
    g_font_ready = g_freetype_ok;
    printf("PS3 CHATGPT: freetype rc=%d (%s)\n", rc,
           g_freetype_ok ? "Inter loaded" : "bitmap fallback");
    fflush(stdout);

    rc = load_ui_icon_atlas();
    printf("PS3 CHATGPT: UI icon atlas %s\n",
           rc == 0 ? "loaded" : "not found - vector fallback");
    fflush(stdout);

    compute_layout(&layout, (int)width, (int)height);
    g_layout_gen = (int)width * 4096 + (int)height;
    boot_log("boot: layout ready");

    app_init(&app);
    apply_preview_hooks(&app, &hold_credits);
    boot_log("boot: state ready");

    rc = register_sysutil_callback();
    printf("PS3 CHATGPT: sysutil callback rc=%d (slot=%d)\n", rc,
           (int)g_sysutil_slot);
    fflush(stdout);

    input_init();
    boot_log("boot: pad ready");

    credits_start = (u64)sysGetSystemTime();

    /* First frame: the whole screen, and both display buffers end up with the
     * same picture because paint() mirrors the rectangle it drew. */
    g_current_buffer = 0;
    paint(&app, &layout, region_full((int)width, (int)height), frame, 0, 0,
          0, 0, 0, (int)width, (int)height);
    frame++;
    boot_log("boot: first frame presented");

    /* The keyboard comes up only after the UI is on screen, and never aborts
     * startup: without a keyboard the application stays usable with the pad. */
    input_init_keyboard();
    input_init_mouse((int)width, (int)height);
    boot_log("boot: keyboard and mouse steps complete");

    last_circle = input_circle_progress();
    last_circle_draw = (u64)sysGetSystemTime();
    last_kb = input_keyboard_connected();
    last_pad = input_pad_connected();

    while (!input_quit_requested()) {
        InputEvent events[32];
        int count;
        int i;
        Rect dirty = rect_make(0, 0, 0, 0);
        Screen screen_before;
        u64 now;
        int blink;
        int progress;
    int mouse_x;
    int mouse_y;
    int mouse_visible;
    int keyboard_activity = 0;
        int cursor_dirty = 0;
        Rect cursor_old = rect_make(0, 0, 0, 0);
        Rect cursor_new = rect_make(0, 0, 0, 0);

        sysUtilCheckCallback();

        if (g_menu_open) {
            /* Input is paused and nothing is drawn while the overlay is up. */
            input_pause();
            g_need_repaint = 1;
            usleep(10000);
            continue;
        }

        if (g_need_repaint) {
            g_need_repaint = 0;
            input_pause();
            dirty = region_full((int)width, (int)height);
        }

        screen_before = app.screen;

        count = input_poll(events, 32);
        for (i = 0; i < count; i++) {
            if (events[i].type == EV_MOUSE_CLICK) {
                int mx = events[i].x;
                int my = events[i].y;
                if (app.exit_confirm) {
                    int dx, dy, dw, dh, dbw, dby, gap, bx;
                    exit_dialog_bounds(&layout, &dx, &dy, &dw, &dh,
                                       &dbw, &dby);
                    gap = layout.text_body;
                    bx = dx + (dw - (dbw * 2 + gap)) / 2;
                    if (my >= dby && my < dby + layout.text_body * 2) {
                        if (mx >= bx && mx < bx + dbw) {
                            app.exit_choice = 0;
                            events[i].type = EV_CONFIRM;
                        } else if (mx >= bx + dbw + gap &&
                                   mx < bx + dbw * 2 + gap) {
                            app.exit_choice = 1;
                            events[i].type = EV_CONFIRM;
                        } else {
                            events[i].type = EV_NONE;
                        }
                    } else {
                        events[i].type = EV_NONE;
                    }
                } else {
                int step = layout.item_h + layout.item_gap;

                /*
                 * The sidebar stays visible on menu, chat and settings.
                 * Route its four rows through the same menu activation path
                 * as the controller, regardless of the current screen.
                 */
                if (mx >= layout.side_x &&
                    mx < layout.side_x + layout.side_w &&
                    my >= layout.side_y && step > 0) {
                    int row = my - layout.side_y;
                    int index = row / step;

                    if (index >= 0 && index < 4 &&
                        row % step < layout.item_h) {
                        app.menu_index = index;
                        app.screen = SCREEN_MENU;
                        events[i].type = EV_CONFIRM;
                    } else {
                        events[i].type = EV_NONE;
                    }
                } else if (app.screen == SCREEN_CHAT &&
                           app.show_suggestions) {
                    int sy = layout.input_y - layout.input_h - 8;
                    int card_h = layout.text_body * 2 + layout.text_small;
                    int sh = 4 * (card_h + layout.text_small) +
                             layout.text_title + layout.text_small * 3;
                    int first_y;
                    int panel_bottom;

                    sy = clamp_int(sy - sh, layout.panel_y, sy - sh);
                    if (sy + sh > layout.input_y - 8)
                        sh = layout.input_y - 8 - sy;
                    first_y = sy + layout.text_title + layout.text_small;
                    panel_bottom = sy + sh;

                    if (mx >= layout.panel_x &&
                        mx < layout.panel_x + layout.panel_w &&
                        my >= sy && my < first_y) {
                        /* Close affordance in the suggestions panel header. */
                        app.show_suggestions = 0;
                        dirty = rect_union(dirty,
                                           region_full((int)width,
                                                       (int)height));
                        events[i].type = EV_NONE;
                    } else if (mx >= layout.panel_x &&
                               mx < layout.panel_x + layout.panel_w &&
                               my >= first_y && my < panel_bottom) {
                        int row = my - first_y;
                        int index = row / (card_h + layout.text_small);
                        if (index >= 0 && index < 4 &&
                            row % (card_h + layout.text_small) < card_h) {
                            app.suggestion_index = index;
                            events[i].type = EV_CONFIRM;
                        } else {
                            events[i].type = EV_NONE;
                        }
                    } else {
                        events[i].type = EV_NONE;
                    }
                } else if (app.screen == SCREEN_CHAT) {
                    int pad = layout.text_body;
                    int btn_w = layout.panel_w * 190 / 1000;
                    int bx = layout.panel_x + layout.panel_w - pad - btn_w;
                    int by = layout.input_y + pad;
                    int bh = layout.input_h - pad * 2;
                    int field_x = layout.panel_x + pad;
                    int field_w = layout.panel_w - pad * 3 - btn_w;
                    int field_y = layout.input_y + pad;
                    int field_h = layout.input_h - pad * 2;

                    if (mx >= bx && mx < bx + btn_w &&
                        my >= by && my < by + bh) {
                        events[i].type = EV_SUBMIT;
                    } else if (mx >= field_x &&
                               mx < field_x + field_w &&
                               my >= field_y && my < field_y + field_h) {
                        /* Focus the editor; typing continues at the caret. */
                        app.input_cursor = app.input_len;
                        dirty = rect_union(dirty, region_input(&layout));
                        events[i].type = EV_NONE;
                    } else {
                        events[i].type = EV_NONE;
                    }
                } else {
                    /* Non-interactive settings/info panels do not dismiss. */
                    events[i].type = EV_NONE;
                }
                }
            }

            if (events[i].type == EV_TEXT ||
                events[i].type == EV_BACKSPACE ||
                events[i].type == EV_DELETE ||
                events[i].type == EV_LEFT ||
                events[i].type == EV_RIGHT ||
                events[i].type == EV_HOME ||
                events[i].type == EV_END ||
                events[i].type == EV_NEWLINE)
                keyboard_activity = 1;

            if (events[i].type != EV_NONE) {
                dirty = rect_union(dirty,
                                   dirty_for_event(&app, &events[i], &layout,
                                                   (int)width, (int)height));
                handle_event(&app, &events[i]);
            }
        }

        if (app.screen != screen_before)
            dirty = region_full((int)width, (int)height);

        now = (u64)sysGetSystemTime();

        if (app.screen == SCREEN_CREDITS) {
            if (!hold_credits && now - credits_start >= 4000000ULL) {
                app.screen = SCREEN_CHAT;
                dirty = region_full((int)width, (int)height);
            }
            frame++;
        }

        blink = (int)((now / 500000ULL) & 1ULL);
        if (blink != cursor_on) {
            cursor_on = blink;

            if (app.screen == SCREEN_CREDITS)
                dirty = rect_union(dirty,
                                   region_full((int)width, (int)height));
            else if (app.screen == SCREEN_CHAT && !app.show_suggestions)
                dirty = rect_union(dirty, region_input(&layout));
        }

        progress = input_circle_progress();
        if (progress != last_circle &&
            (progress == 0 || now - last_circle_draw >= 16667ULL)) {
            last_circle = progress;
            last_circle_draw = now;
            dirty = rect_union(dirty, region_header(&layout));
        }

        mouse_visible = input_mouse_connected();
        mouse_x = input_mouse_x();
        mouse_y = input_mouse_y();
        /* Keep old/new cursor rectangles separate: rect_union() between
         * distant positions forces an expensive large repaint. */
        {
            int moved = input_mouse_take_moved();
            if (!keyboard_activity &&
                (moved || mouse_visible != last_mouse_visible ||
                 mouse_x != last_mouse_x || mouse_y != last_mouse_y)) {
                cursor_dirty = 1;
                if (last_mouse_visible)
                    cursor_old = region_mouse_cursor(last_mouse_x, last_mouse_y);
                if (mouse_visible)
                    cursor_new = region_mouse_cursor(mouse_x, mouse_y);
                last_mouse_visible = mouse_visible;
                last_mouse_x = mouse_x;
                last_mouse_y = mouse_y;
            }
        }

        if (input_keyboard_connected() != last_kb ||
            input_pad_connected() != last_pad) {
            last_kb = input_keyboard_connected();
            last_pad = input_pad_connected();
            dirty = region_full((int)width, (int)height);
        }

        if (dirty.w > 0 && dirty.h > 0) {
            Rect areas[3];
            int nareas = 0;
            if ((long)dirty.w * dirty.h > (long)width * height / 2) {
                dirty = region_full((int)width, (int)height);
                cursor_dirty = 0;
            }
            areas[nareas++] = dirty;
            if (cursor_dirty) {
                if (cursor_old.w > 0 && cursor_old.h > 0) areas[nareas++] = cursor_old;
                if (cursor_new.w > 0 && cursor_new.h > 0) areas[nareas++] = cursor_new;
            }
            paint_regions(&app, &layout, areas, nareas, frame, cursor_on,
                          progress, mouse_x, mouse_y, mouse_visible,
                          (int)width, (int)height);
            frame++;
        } else if (cursor_dirty) {
            Rect areas[2];
            int nareas = 0;
            if (cursor_old.w > 0 && cursor_old.h > 0) areas[nareas++] = cursor_old;
            if (cursor_new.w > 0 && cursor_new.h > 0) areas[nareas++] = cursor_new;
            if (nareas > 0) {
                paint_regions(&app, &layout, areas, nareas, frame, cursor_on,
                              progress, mouse_x, mouse_y, mouse_visible,
                              (int)width, (int)height);
                frame++;
            }
        } else {
            /* Idle: no drawing, no flip and a short sleep instead of a busy
             * wait. Input is still polled about 100 times per second. */
            usleep(4000);
        }
    }

    if (g_sysutil_slot >= 0)
        sysUtilUnregisterCallback(g_sysutil_slot);

    printf("PS3 CHATGPT: exit requested (circle %d%%, keyboard %s)\n",
           input_circle_percent(),
           input_keyboard_connected() ? "connected" : "absent");
    fflush(stdout);

    input_shutdown();
    fb_shutdown();

    printf("PS3 CHATGPT: exiting\n");
    fflush(stdout);
    return 0;
}
