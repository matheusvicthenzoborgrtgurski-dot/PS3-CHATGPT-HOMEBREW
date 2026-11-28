/*
 * Host FreeType implementation of the fb.h text API (preview only).
 *
 * source/fb.c cannot be compiled on the host because it pulls in the RSX and
 * sysutil headers. Both files share the renderer in source/fb_text.h, so the
 * preview screenshots and the host benchmark use exactly the same glyph cache,
 * blending and clip logic as the PS3 build. This file only owns the face.
 */
#include <stdio.h>
#include <stdlib.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <ppu-types.h>
#include "fb.h"
#include "fb_text.h"

static FT_Library g_library;
FT_Face g_ft_face = NULL;

int fb_freetype_test(const char *font_path)
{
    const char *path = getenv("PREVIEW_FONT");

    (void)font_path;

    if (path == NULL)
        path = "data/fonts/Inter-Regular.ttf";

    if (g_library == NULL && FT_Init_FreeType(&g_library) != 0)
        return -1;

    if (g_ft_face != NULL) {
        FT_Done_Face(g_ft_face);
        g_ft_face = NULL;
    }

    if (FT_New_Face(g_library, path, 0, &g_ft_face) != 0) {
        fprintf(stderr, "preview: could not load %s\n", path);
        return -1;
    }

    fb_text_reset();
    return 0;
}
