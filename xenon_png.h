/* Digger Remastered - Xbox 360 (libxenon) port
   Copyright (c) 2026 the Digger Xbox 360 port contributors
   Based on Digger Remastered, Copyright (c) Andrew Jenner 1998-2004.

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2 of the License, or (at your
   option) any later version. It is distributed WITHOUT ANY WARRANTY; see
   the GNU General Public License (COPYING) for details. */

/* Small self-contained PNG decoder (own inflate, no external library).
   Supports: all colour types (gray, RGB, palette, gray+alpha, RGBA), bit depths
   1/2/4/8/16, tRNS transparency, all five scanline filters, multiple IDAT chunks.
   Not supported: interlaced (Adam7) images - re-save without interlacing.
   Output is 32-bit ARGB (0xAARRGGBB), straight (non-premultiplied) alpha. */
#ifndef XENON_PNG_H
#define XENON_PNG_H
#include <stddef.h>

typedef struct {
  int w, h;
  unsigned int *px;          /* w*h ARGB pixels, malloc'd */
} xpng_image;

int  xpng_decode(const unsigned char *data, size_t len, xpng_image *out);  /* 0 = ok */
int  xpng_load_file(const char *path, xpng_image *out);                    /* 0 = ok */
void xpng_free(xpng_image *im);
const char *xpng_error(void);           /* reason for the last failure */

/* Encoder (uncompressed "stored" deflate): used by tests and tools, not the game. */
int  xpng_encode(const xpng_image *im, unsigned char **out, size_t *len);

#endif
