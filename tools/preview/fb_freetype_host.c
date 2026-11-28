/*
 * Host FreeType implementation of the fb.h text API (preview only).
 *
 * source/fb.c cannot be compiled on the host because it pulls in the RSX and
 * sysutil headers. This file mirrors its text renderer closely enough that
 * the preview screenshots show the same antialiased Inter output the PS3
 * build produces. It is never part of the PS3 build.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <ppu-types.h>
#include "fb.h"

static FT_Library g_library;
static FT_Face g_face;

static int host_decode_utf8(const char **sp)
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

int fb_freetype_test(const char *font_path)
{
    const char *path = getenv("PREVIEW_FONT");

    (void)font_path;

    if (path == NULL)
        path = "data/fonts/Inter-Regular.ttf";

    if (g_library == NULL && FT_Init_FreeType(&g_library) != 0)
        return -1;

    if (g_face != NULL) {
        FT_Done_Face(g_face);
        g_face = NULL;
    }

    if (FT_New_Face(g_library, path, 0, &g_face) != 0) {
        fprintf(stderr, "preview: could not load %s\n", path);
        return -1;
    }

    return 0;
}

int fb_freetype_draw_text(u32 *pixels, int width, int height, int x, int y,
                          int pixel_size, u32 color, const char *text)
{
    FT_GlyphSlot glyph;
    int cursor_x;
    int baseline;
    const char *p;

    if (pixels == NULL || text == NULL || g_face == NULL || width <= 0 ||
        height <= 0 || pixel_size <= 0)
        return -1;

    if (FT_Set_Pixel_Sizes(g_face, 0, (FT_UInt)pixel_size) != 0)
        return -1;

    glyph = g_face->glyph;
    cursor_x = x;
    baseline = y + (int)(g_face->size->metrics.ascender >> 6);
    p = text;

    while (*p != '\0') {
        int codepoint = host_decode_utf8(&p);
        FT_Bitmap *bitmap;
        int row, col;

        if (codepoint < 0)
            continue;

        if (FT_Load_Char(g_face, (FT_ULong)codepoint, FT_LOAD_RENDER) != 0)
            continue;

        bitmap = &glyph->bitmap;

        for (row = 0; row < (int)bitmap->rows; row++) {
            int py = baseline - glyph->bitmap_top + row;
            const unsigned char *src;

            if (py < 0 || py >= height)
                continue;

            src = bitmap->buffer + row * bitmap->pitch;

            for (col = 0; col < (int)bitmap->width; col++) {
                int px = cursor_x + glyph->bitmap_left + col;
                unsigned int alpha;
                unsigned int dst;
                unsigned int sr, sg, sb, dr, dg, db;

                if (px < 0 || px >= width)
                    continue;

                alpha = src[col];
                if (alpha == 0)
                    continue;

                dst = pixels[py * width + px];

                sr = (color >> 16) & 255;
                sg = (color >> 8) & 255;
                sb = color & 255;

                dr = (dst >> 16) & 255;
                dg = (dst >> 8) & 255;
                db = dst & 255;

                dr = (sr * alpha + dr * (255 - alpha) + 127) / 255;
                dg = (sg * alpha + dg * (255 - alpha) + 127) / 255;
                db = (sb * alpha + db * (255 - alpha) + 127) / 255;

                pixels[py * width + px] = (dr << 16) | (dg << 8) | db;
            }
        }

        cursor_x += (int)(glyph->advance.x >> 6);
    }

    return cursor_x - x;
}

int fb_freetype_text_width(int pixel_size, const char *text)
{
    int width = 0;
    const char *p;

    if (g_face == NULL || text == NULL || pixel_size <= 0)
        return -1;

    if (FT_Set_Pixel_Sizes(g_face, 0, (FT_UInt)pixel_size) != 0)
        return -1;

    p = text;
    while (*p != '\0') {
        int codepoint = host_decode_utf8(&p);

        if (codepoint < 0)
            continue;

        if (FT_Load_Char(g_face, (FT_ULong)codepoint, FT_LOAD_DEFAULT) != 0)
            continue;

        width += (int)(g_face->glyph->advance.x >> 6);
    }

    return width;
}
