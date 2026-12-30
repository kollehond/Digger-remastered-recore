/* Digger Remastered - Xbox 360 (libxenon) port
   Copyright (c) 2026 the Digger Xbox 360 port contributors
   Based on Digger Remastered, Copyright (c) Andrew Jenner 1998-2004.

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2 of the License, or (at your
   option) any later version. It is distributed WITHOUT ANY WARRANTY; see
   the GNU General Public License (COPYING) for details. */

/* PNG art loader. Sprites, font glyphs and the title screen are read from PNG files
   in the assets folder (see assets/README.txt). Anything missing or unreadable falls
   back to the game's built-in art, rendered identically to the original. */
#ifndef XENON_ASSETS_H
#define XENON_ASSETS_H

typedef struct {
  int w, h;
  unsigned int *px;          /* ARGB, straight alpha */
  int from_png;              /* 1 = loaded from a PNG, 0 = built-in fallback */
} xa_img;

typedef struct {
  int sprites_png, sprites_builtin, glyphs_png, glyphs_builtin, title_png, failed;
} xa_stats_t;

void  xa_set_root(const char *dir);        /* default: XENON_DATA_DIR "assets/" (tests override) */
int   xa_init(void);                       /* 1 = PNG pipeline active, 0 = disabled (legacy rendering) */
int   xa_scale(void);                      /* visual pixels per original 640x400 pixel (1..4) */
int   xa_filter(void);                     /* 1 = smooth when scaling to the TV */
const xa_img *xa_sprite(int ch);           /* never NULL for 0 <= ch < 120 */
const xa_img *xa_glyph(int cls, int ch);   /* cls 0..3 (gwrite colour class); NULL if ch has no glyph */
const xa_img *xa_title(void);
int   xa_sprite_dims(int ch, int *w, int *h);   /* game draw size; 0 if unknown ch */
xa_stats_t xa_stats(void);
void  xa_shutdown(void);

/* exposed for tests */
unsigned int *xa_resize(const unsigned int *src, int sw, int sh, int dw, int dh);

#endif
