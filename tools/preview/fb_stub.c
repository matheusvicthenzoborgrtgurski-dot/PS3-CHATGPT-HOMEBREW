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
#include <time.h>

#include <ppu-types.h>
#include "fb.h"

#define PREVIEW_W 1280
#define PREVIEW_H 720

static u32 *g_buf[2];
static int g_presents;
static struct timespec g_started;

static double elapsed_seconds(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);

    return (double)(now.tv_sec - g_started.tv_sec) +
           (double)(now.tv_nsec - g_started.tv_nsec) / 1e9;
}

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

#ifdef PREVIEW_FREETYPE
/* fb_freetype_host.c provides the real implementation for Inter screenshots. */
#else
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

void fb_set_clip(int x0, int y0, int x1, int y1)
{
    (void)x0; (void)y0; (void)x1; (void)y1;
}
#endif /* PREVIEW_FREETYPE */

void fb_wait(void) {}

void fb_present(int index)
{
    char path[256];
    FILE *fh;
    int y, x;
    static struct timespec last;
    static int have_last;

    g_presents++;

    /* PREVIEW_TIMING=1 prints how long the application spent between two
     * presentations, i.e. the cost of rendering a frame on the host. */
    if (getenv("PREVIEW_TIMING") != NULL) {
        struct timespec now;

        clock_gettime(CLOCK_MONOTONIC, &now);
        if (have_last) {
            double delta = (double)(now.tv_sec - last.tv_sec) +
                           (double)(now.tv_nsec - last.tv_nsec) / 1e9;

            printf("present %d render %.3f ms\n", g_presents,
                   delta * 1000.0);
        }
        last = now;
        have_last = 1;
    }

    /* PREVIEW_SECONDS=N runs for N seconds and reports how many frames the
     * application actually presented, which shows the idle redraw rate. */
    {
        const char *seconds = getenv("PREVIEW_SECONDS");

        if (seconds != NULL) {
            double limit = atof(seconds);

            if (g_presents == 1) {
                clock_gettime(CLOCK_MONOTONIC, &g_started);
                return;
            }

            if (elapsed_seconds() >= limit) {
                printf("presents=%d in %.2fs (%.1f per second)\n",
                       g_presents, elapsed_seconds(),
                       g_presents / elapsed_seconds());
                exit(0);
            }

            return;
        }
    }

    /* The first complete frame is what the preview shows. */
    if (g_presents < 1)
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
