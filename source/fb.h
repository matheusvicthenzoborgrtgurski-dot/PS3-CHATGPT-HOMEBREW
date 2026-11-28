/*
 * PS3 CHATGPT - Fase 0
 * Minimal double-buffered XRGB framebuffer on top of the RSX / sysutil video
 * APIs. No 3D pipeline, no shaders: the PPU writes pixels straight into the
 * display buffers.
 */
#ifndef PS3_CHATGPT_FB_H
#define PS3_CHATGPT_FB_H

#include <ppu-types.h>

#define FB_MAX_BUFFERS 2

typedef struct {
    u32 *ptr;      /* CPU-visible pixels (XRGB, one u32 per pixel) */
    u16 width;
    u16 height;
    s32 id;        /* display buffer id registered with gcm */
    u32 offset;    /* RSX offset of ptr */
} fbBuffer;

/* Initialise the RSX, configure XRGB output and allocate both display
 * buffers. Returns 0 on success and reports the active resolution. */
int fb_init(u16 *width, u16 *height);
/* Verify that FreeType initializes correctly at runtime. */
int fb_freetype_test(const char *font_path);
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
);
int fb_freetype_text_width(
    int pixel_size,
    const char *text
);
/* Restrict text drawing to a rectangle (x1/y1 exclusive). Used when only a
 * region of the screen is repainted, so glyphs never bleed outside it. */
void fb_set_clip(int x0, int y0, int x1, int y1);
/* Pixels of one of the two buffers (index 0 or 1). */
u32 *fb_buffer_ptr(int index);

/* Queue a flip of the given buffer and block until the RSX consumed it. */
void fb_present(int index);

/* Wait for the previous flip to finish. */
void fb_wait(void);

/* Release RSX memory and shut the context down. */
void fb_shutdown(void);

#endif /* PS3_CHATGPT_FB_H */
