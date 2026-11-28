/*
 * PS3 CHATGPT - Fase 0
 * Direct framebuffer setup for PSL1GHT.
 *
 * The sequence below is the standard way to get pixels on screen without the
 * RSX 3D pipeline: create an RSX context over a block of host memory, ask the
 * video system for the current display mode, configure it for XRGB output,
 * register two display buffers and flip between them.
 */
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <stdint.h>
#include <unistd.h>

#include <ft2build.h>
#include FT_FREETYPE_H
/* FreeType persistent runtime */
static FT_Library g_ft_library = NULL;
static FT_Face g_ft_face = NULL;

#include <ppu-types.h>
#include <sysutil/video.h>
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>

#include "fb.h"

#define CB_SIZE   0x100000              /* 1 MiB command buffer            */
#define HOST_SIZE (32 * 1024 * 1024)    /* RSX shared IO memory            */

static gcmContextData *g_ctx;
static void *g_host;
static fbBuffer g_buffers[FB_MAX_BUFFERS];

/* Decode one UTF-8 sequence and advance *sp past it. Returns the code point,
 * or -1 for a malformed/truncated sequence (the caller skips it). */
static int ft_decode_utf8(const char **sp)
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

/* Initialize and keep the FreeType font loaded. */
int fb_freetype_test(const char *font_path)
{
    FT_Error error;

    if (g_ft_face != NULL) {
        FT_Done_Face(g_ft_face);
        g_ft_face = NULL;
    }

    if (g_ft_library == NULL) {
        error = FT_Init_FreeType(&g_ft_library);

        if (error != 0) {
            printf("freetype: initialization failed (%d)\n",
                   (int)error);
            return -1;
        }
    }

    error = FT_New_Face(g_ft_library, font_path, 0, &g_ft_face);

    if (error != 0) {
        printf("freetype: font load failed (%d)\n", (int)error);
        return -1;
    }

    printf("freetype: font loaded: %s\n",
           g_ft_face->family_name ?
           g_ft_face->family_name : "Unknown");

    return 0;
}

/* Draw anti-aliased text using the loaded FreeType font. */
int fb_freetype_draw_text(
    u32 *pixels,
    int width,
    int height,
    int x,
    int y,
    int pixel_size,
    u32 color,
    const char *text
)
{
    FT_GlyphSlot glyph;
    int cursor_x;
    int baseline;
    const char *p;

    if (pixels == NULL || text == NULL ||
        g_ft_face == NULL || width <= 0 ||
        height <= 0 || pixel_size <= 0)
        return -1;

    if (FT_Set_Pixel_Sizes(g_ft_face, 0, pixel_size) != 0)
        return -1;

    glyph = g_ft_face->glyph;
    cursor_x = x;
    baseline = y + (int)(g_ft_face->size->metrics.ascender >> 6);
    p = text;

    while (*p != '\0')
    {
        int codepoint = ft_decode_utf8(&p);
        FT_Bitmap *bitmap;
        int row, col;

        if (codepoint < 0)
            continue;
        /* Load by code point, not by byte: the screen text contains UTF-8
         * (e.g. the em dash), which would otherwise render as garbage. */
        if (FT_Load_Char(g_ft_face, (FT_ULong)codepoint, FT_LOAD_RENDER) != 0)
            continue;

        bitmap = &glyph->bitmap;

        for (row = 0; row < (int)bitmap->rows; row++)
        {
            int py = baseline - glyph->bitmap_top + row;
            const unsigned char *src;

            if (py < 0 || py >= height)
                continue;

            if (bitmap->pitch >= 0)
                src = bitmap->buffer + row * bitmap->pitch;
            else
                src = bitmap->buffer +
                    ((int)bitmap->rows - 1 - row) * (-bitmap->pitch);

            for (col = 0; col < (int)bitmap->width; col++)
            {
                int px = cursor_x + glyph->bitmap_left + col;
                unsigned int alpha;
                unsigned int dst;
                unsigned int sr, sg, sb;
                unsigned int dr, dg, db;

                if (px < 0 || px >= width)
                    continue;

                alpha = src[col];

                if (bitmap->num_grays > 1 && bitmap->num_grays != 256)
                    alpha = alpha * 255 / (bitmap->num_grays - 1);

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

                pixels[py * width + px] =
                    (dr << 16) | (dg << 8) | db;
            }
        }

        cursor_x += (int)(glyph->advance.x >> 6);
    }

    return cursor_x - x;
}

/* Measure text width without drawing it. */
int fb_freetype_text_width(int pixel_size, const char *text)
{
    int width = 0;
    const char *p;

    if (g_ft_face == NULL || text == NULL || pixel_size <= 0)
        return -1;

    if (FT_Set_Pixel_Sizes(g_ft_face, 0, pixel_size) != 0)
        return -1;

    p = text;
    while (*p != '\0')
    {
        int codepoint = ft_decode_utf8(&p);

        if (codepoint < 0)
            continue;
        if (FT_Load_Char(g_ft_face, (FT_ULong)codepoint, FT_LOAD_DEFAULT) != 0)
            continue;

        width += (int)(g_ft_face->glyph->advance.x >> 6);
    }

    return width;
}

static int make_buffer(fbBuffer *b, u16 width, u16 height, s32 id)
{
    u32 pitch = (u32)width * sizeof(u32);
    u32 size = pitch * (u32)height;

    b->ptr = (u32 *)rsxMemalign(64, size);
    if (b->ptr == NULL)
        return -1;

    if (rsxAddressToOffset(b->ptr, &b->offset) != 0)
        goto fail;

    if (gcmSetDisplayBuffer((u8)id, b->offset, pitch, width, height) != 0)
        goto fail;

    b->width = width;
    b->height = height;
    b->id = id;
    return 0;

fail:
    rsxFree(b->ptr);
    b->ptr = NULL;
    return -1;
}

int fb_init(u16 *width, u16 *height)
{
    videoState state;
    videoConfiguration config;
    videoResolution resolution;
    int i;
    u8 original_resolution;

    memset(g_buffers, 0, sizeof(g_buffers));

    g_host = memalign(1024 * 1024, HOST_SIZE);
    if (g_host == NULL) {
        printf("fb: host memory allocation failed\n");
        return -1;
    }

    if (rsxInit(&g_ctx, CB_SIZE, HOST_SIZE, g_host) != 0 || g_ctx == NULL) {
        printf("fb: rsxInit failed\n");
        goto fail;
    }

    if (videoGetState(VIDEO_PRIMARY, 0, &state) != 0) {
        printf("fb: videoGetState failed\n");
        goto fail;
    }

    original_resolution = state.displayMode.resolution;
    
    if (videoGetResolution(state.displayMode.resolution, &resolution) != 0) {
        printf("fb: videoGetResolution failed\n");
        goto fail;
    }

    memset(&config, 0, sizeof(config));
    config.resolution = state.displayMode.resolution;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.pitch = (u32)resolution.width * sizeof(u32);
    config.aspect = state.displayMode.aspect;

    if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
        printf("fb: videoConfigure failed\n");
        goto fail;
    }

    /* Try 720p first. */
if (videoGetResolution(VIDEO_RESOLUTION_720, &resolution) == 0) {
    memset(&config, 0, sizeof(config));
    config.resolution = VIDEO_RESOLUTION_720;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.pitch = (u32)resolution.width * sizeof(u32);
    config.aspect = state.displayMode.aspect;

    if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
        printf("fb: 720p unavailable, restoring original mode\n");

        if (videoGetResolution(original_resolution, &resolution) != 0)
            goto fail;

        config.resolution = original_resolution;
        config.pitch = (u32)resolution.width * sizeof(u32);

        if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
            printf("fb: original video mode restore failed\n");
            goto fail;
        }
    }
} else {
    printf("fb: 720p lookup failed, keeping original mode\n");

    if (videoGetResolution(original_resolution, &resolution) != 0)
        goto fail;
}

    /* Re-read the actual video mode. */
if (videoGetState(VIDEO_PRIMARY, 0, &state) != 0 ||
    videoGetResolution(state.displayMode.resolution, &resolution) != 0) {
    printf("fb: video mode re-read failed\n");
    goto fail;
}

gcmSetFlipMode(GCM_FLIP_VSYNC);
gcmResetFlipStatus();

for (i = 0; i < FB_MAX_BUFFERS; i++) {
    if (make_buffer(&g_buffers[i], resolution.width, resolution.height, i) != 0) {
        printf("fb: display buffer %d allocation failed\n", i);
        goto fail;
    }
}
    if (width != NULL)
        *width = resolution.width;
    if (height != NULL)
        *height = resolution.height;

    printf("fb: %ux%u XRGB, %d buffers\n", resolution.width, resolution.height,
           FB_MAX_BUFFERS);
    return 0;

fail:
    fb_shutdown();
    return -1;
}

u32 *fb_buffer_ptr(int index)
{
    if (index < 0 || index >= FB_MAX_BUFFERS)
        return NULL;
    return g_buffers[index].ptr;
}

/* Wait until no flip is pending. max_us == 0 waits indefinitely; otherwise
 * returns -1 after max_us microseconds. */
static int wait_flip(u32 max_us)
{
    u32 waited = 0;

    while (gcmGetFlipStatus() != 0) {
        if (max_us != 0 && waited >= max_us)
            return -1;
        usleep(200);
        waited += 200;
    }

    gcmResetFlipStatus();
    return 0;
}

void fb_wait(void)
{
    (void)wait_flip(0);
}

void fb_present(int index)
{
    if (g_ctx == NULL || index < 0 || index >= FB_MAX_BUFFERS)
        return;

    if (gcmSetFlip(g_ctx, (u8)g_buffers[index].id) == 0) {
        rsxFlushBuffer(g_ctx);
        /* Keep the RSX busy until the flip completes so the buffer we are
         * about to draw into is not the one being scanned out. */
        gcmSetWaitFlip(g_ctx);
    }
}

void fb_shutdown(void)
{
    int i;

    /* The RSX may still be scanning out a buffer that was just flipped:
     * wait for it before releasing display memory, but never hang here. */
    if (g_ctx != NULL)
        (void)wait_flip(1000000);

    for (i = 0; i < FB_MAX_BUFFERS; i++) {
        if (g_buffers[i].ptr != NULL) {
            rsxFree(g_buffers[i].ptr);
            g_buffers[i].ptr = NULL;
        }
    }

    if (g_ctx != NULL) {
        rsxFinish(g_ctx, 1);
        g_ctx = NULL;
    }

    if (g_host != NULL) {
        free(g_host);
        g_host = NULL;
    }

    /* Release FreeType resources. */
    if (g_ft_face != NULL) {
        FT_Done_Face(g_ft_face);
        g_ft_face = NULL;
    }

    if (g_ft_library != NULL) {
        FT_Done_FreeType(g_ft_library);
        g_ft_library = NULL;
    }
}
