/* Digger Remastered - Xbox 360 (libxenon) port
   Copyright (c) 2026 the Digger Xbox 360 port contributors
   Based on Digger Remastered, Copyright (c) Andrew Jenner 1998-2004.

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2 of the License, or (at your
   option) any later version. It is distributed WITHOUT ANY WARRANTY; see
   the GNU General Public License (COPYING) for details. */

/* The game flashes by switching the VGA palette. With true-colour art there is no
   palette, so the same two effects are applied to the finished picture:

     intensity (ginten): dim colours double, bright colours lift by 0x80
     palette   (gpal)  : colour channels rotate (r,g,b) -> (g,b,r)

   Both reproduce the original palette entries EXACTLY (see tests/test_palfx.c),
   and give a sensible look for new art that uses other colours. */
#ifndef XENON_PALFX_H
#define XENON_PALFX_H

static unsigned xfx_intensity(unsigned c)
{
  unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, m = r > g ? r : g;
  if (b > m) m = b;
  if (r == 0x80 && g == 0x80 && b == 0x80) { r = g = b = 0xC0; }          /* the one special-case grey */
  else if (m >= 0xC0) { r += 0x80; g += 0x80; b += 0x80; }                 /* bright colours: lift */
  else { r *= 2; g *= 2; b *= 2; }                                         /* dim colours: double */
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  /* pure black stays black (tunnels) */
  if ((c & 0xFFFFFF) == 0) return c;
  return (c & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

static unsigned xfx_palette(unsigned c)
{
  unsigned rgb = c & 0xFFFFFF, r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
  if (rgb == 0x008080) return (c & 0xFF000000u) | 0x804000;                /* cyan  -> brown   */
  if (rgb == 0x804000) return (c & 0xFF000000u) | 0x800080;                /* brown -> magenta */
  return (c & 0xFF000000u) | (g << 16) | (b << 8) | r;
}

/* apply to a whole pixel (pal: 0/1, inten: 0/1) */
static unsigned xfx_apply(unsigned c, int pal, int inten)
{
  if (pal) c = xfx_palette(c);
  if (inten) c = xfx_intensity(c);
  return c;
}
#endif
