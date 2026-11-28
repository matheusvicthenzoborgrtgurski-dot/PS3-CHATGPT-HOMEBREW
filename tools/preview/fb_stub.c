/*
 * Host framebuffer stub for previewing source/main.c on a PC.
 *
 * It reproduces the fb.h contract with two plain malloc'd buffers, renders a
 * couple of frames and writes the pixels to a PPM for visual inspection.
 * This is never part of the PS3 build.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ppu-types.h>
#include "fb.h"

#define PREVIEW_W 1280
#define PREVIEW_H 720

static u32 *g_buf[2];
static int g_presents;

int fb_init(u16 *width, u16 *height)
{
    int i;

    for (i = 0; i < 2; i++) {
        g_buf[i] = malloc((size_t)PREVIEW_W * PREVIEW_H * sizeof(u32));
        if (g_buf[i] == NULL)
            return -1;
        memset(g_buf[i], 0, (size_t)PREVIEW_W * PREVIEW_H * sizeof(u32));
    }

    *width = PREVIEW_W;
    *height = PREVIEW_H;
    return 0;
}

u32 *fb_buffer_ptr(int index)
{
    return g_buf[index & 1];
}

/* No FreeType in the host preview: report failure so main.c exercises its
 * bitmap fallback instead of calling into the PS3 renderer. */
int fb_freetype_test(const char *font_path)
{
    (void)font_path;
    return -1;
}

int fb_freetype_draw_text(u32 *pixels, int width, int height, int x, int y,
                          int pixel_size, u32 color, const char *text)
{
    (void)pixels; (void)width; (void)height; (void)x; (void)y;
    (void)pixel_size; (void)color; (void)text;
    return -1;
}

int fb_freetype_text_width(int pixel_size, const char *text)
{
    (void)pixel_size; (void)text;
    return -1;
}

void fb_wait(void) {}

void fb_present(int index)
{
    char path[256];
    FILE *fh;
    int y, x;

    g_presents++;
    if (g_presents < 2)
        return;

    snprintf(path, sizeof(path), "%s/preview.ppm",
             getenv("PREVIEW_OUT") != NULL ? getenv("PREVIEW_OUT") : ".");

    fh = fopen(path, "wb");
    if (fh == NULL)
        return;

    fprintf(fh, "P6\n%d %d\n255\n", PREVIEW_W, PREVIEW_H);
    for (y = 0; y < PREVIEW_H; y++) {
        for (x = 0; x < PREVIEW_W; x++) {
            u32 p = g_buf[index & 1][y * PREVIEW_W + x];
            unsigned char rgb[3] = {
                (unsigned char)((p >> 16) & 0xFF),
                (unsigned char)((p >> 8) & 0xFF),
                (unsigned char)(p & 0xFF)
            };
            fwrite(rgb, 1, 3, fh);
        }
    }
    fclose(fh);
    printf("preview written to %s\n", path);
    exit(0);
}

void fb_shutdown(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        free(g_buf[i]);
        g_buf[i] = NULL;
    }
}
