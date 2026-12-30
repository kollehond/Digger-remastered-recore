/* Digger Remastered - Xbox 360 (libxenon) port
   Copyright (c) 2026 the Digger Xbox 360 port contributors
   Based on Digger Remastered, Copyright (c) Andrew Jenner 1998-2004.

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2 of the License, or (at your
   option) any later version. It is distributed WITHOUT ANY WARRANTY; see
   the GNU General Public License (COPYING) for details. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "def.h"
#include "ini.h"
#include "xenon_png.h"
#include "xenon_assets.h"
#include "xenon_assetnames.h"
#include "xenon_pal.h"

extern Uint3 *vgatable[];
extern Uint3 *ascii2vga[];
extern const unsigned char vga_title_data[];

#ifdef XENON_DATA_DIR
#define DEFAULT_ROOT XENON_DATA_DIR "assets/"
#else
#define DEFAULT_ROOT "assets/"
#endif

static char root[256] = DEFAULT_ROOT;
static int inited = 0, enabled = 0, scale = 2, filter = 1;
static xa_img spr[XA_NSPRITES];
static int spr_done[XA_NSPRITES];
static xa_img glyph[4][XA_NGLYPHS];
static int glyph_done[4][XA_NGLYPHS];
static xa_img title;
static int title_done;
static xa_stats_t st;
static FILE *logf;

static void alog(const char *fmt, ...)
{
  va_list ap;
  if (!logf) return;
  va_start(ap, fmt); vfprintf(logf, fmt, ap); va_end(ap);
  fputc('\n', logf);
}

void xa_set_root(const char *dir)
{
  strncpy(root, dir, sizeof root - 2); root[sizeof root - 2] = 0;
  if (root[0] && root[strlen(root) - 1] != '/') strcat(root, "/");
  inited = 0;
}

int xa_scale(void) { return scale; }
int xa_filter(void) { return filter; }
xa_stats_t xa_stats(void) { return st; }

int xa_sprite_dims(int ch, int *w, int *h)
{
  if (ch < 0 || ch >= XA_NSPRITES) return 0;
  *w = xa_sprites[ch].w; *h = xa_sprites[ch].h;
  return 1;
}

/* ---------------------------------------------------------------- resampling */
static unsigned int pack(unsigned a, unsigned r, unsigned g, unsigned b) { return (a << 24) | (r << 16) | (g << 8) | b; }

/* Area average when shrinking, bilinear when enlarging; alpha-weighted so that
   transparent pixels do not darken edges. Same size = exact copy. 64-bit sums: the
   console's long is only 32 bits. */
unsigned int *xa_resize(const unsigned int *src, int sw, int sh, int dw, int dh)
{
  unsigned int *dst = (unsigned int *)malloc((size_t)dw * dh * 4);
  int x, y;
  if (!dst) return NULL;
  if (sw == dw && sh == dh) { memcpy(dst, src, (size_t)dw * dh * 4); return dst; }
  for (y = 0; y < dh; y++) {
    for (x = 0; x < dw; x++) {
      unsigned long long A = 0, R = 0, G = 0, B = 0, n = 0;
      if (sw >= dw && sh >= dh) {                       /* box filter */
        int x0 = (int)((long long)x * sw / dw), x1 = (int)(((long long)(x + 1) * sw + dw - 1) / dw);
        int y0 = (int)((long long)y * sh / dh), y1 = (int)(((long long)(y + 1) * sh + dh - 1) / dh), xx, yy;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        if (x1 > sw) x1 = sw;
        if (y1 > sh) y1 = sh;
        for (yy = y0; yy < y1; yy++) for (xx = x0; xx < x1; xx++) {
          unsigned int p = src[(size_t)yy * sw + xx], a = p >> 24;
          A += a; R += (unsigned long long)((p >> 16) & 255) * a; G += (unsigned long long)((p >> 8) & 255) * a; B += (unsigned long long)(p & 255) * a; n++;
        }
        if (A) dst[(size_t)y * dw + x] = pack((unsigned)((A + n / 2) / n), (unsigned)((R + A / 2) / A), (unsigned)((G + A / 2) / A), (unsigned)((B + A / 2) / A));
        else dst[(size_t)y * dw + x] = 0;
      } else {                                           /* bilinear (centres aligned) */
        long long fx = ((2LL * x + 1) * sw * 256) / (2LL * dw) - 128, fy = ((2LL * y + 1) * sh * 256) / (2LL * dh) - 128;
        int ix = (int)(fx >> 8), iy = (int)(fy >> 8), wx = (int)(fx & 255), wy = (int)(fy & 255), k;
        for (k = 0; k < 4; k++) {
          int sx = ix + (k & 1), sy = iy + (k >> 1), w;
          unsigned int p; unsigned a;
          if (sx < 0) sx = 0;
          if (sy < 0) sy = 0;
          if (sx >= sw) sx = sw - 1;
          if (sy >= sh) sy = sh - 1;
          w = ((k & 1) ? wx : 256 - wx) * ((k >> 1) ? wy : 256 - wy);
          p = src[(size_t)sy * sw + sx]; a = p >> 24;
          A += (unsigned long long)a * w; R += (unsigned long long)((p >> 16) & 255) * a * w; G += (unsigned long long)((p >> 8) & 255) * a * w; B += (unsigned long long)(p & 255) * a * w;
        }
        if (A) dst[(size_t)y * dw + x] = pack((unsigned)((A + 32768) >> 16), (unsigned)((R + A / 2) / A), (unsigned)((G + A / 2) / A), (unsigned)((B + A / 2) / A));
        else dst[(size_t)y * dw + x] = 0;
      }
    }
  }
  return dst;
}

/* nearest-neighbour enlargement of a built-in image */
static unsigned int *upscale(const unsigned int *src, int sw, int sh)
{
  unsigned int *dst = (unsigned int *)malloc((size_t)sw * scale * sh * scale * 4);
  int x, y;
  if (!dst) return NULL;
  for (y = 0; y < sh * scale; y++) for (x = 0; x < sw * scale; x++) dst[(size_t)y * sw * scale + x] = src[(size_t)(y / scale) * sw + x / scale];
  return dst;
}

/* ---------------------------------------------------------------- built-in art */
static int builtin_sprite(int i, xa_img *out)
{
  const xa_sprinfo *si = &xa_sprites[i];
  int w = si->w, rows_phys = si->h * 2, have = si->rows, stride = have * w, pw = 8 * w, row, col, k, plane;
  const Uint3 *img = vgatable[i * 2], *mask = vgatable[i * 2 + 1];
  unsigned int *tmp = (unsigned int *)calloc((size_t)pw * rows_phys, 4);
  if (!tmp) return -1;
  for (row = 0; row < have; row++)
    for (col = 0; col < w; col++)
      for (k = 0; k < 8; k++) {
        int color = 0;
        if (mask[row * w + col] & (0x80 >> k)) continue;                 /* masked out = transparent */
        for (plane = 0; plane < 4; plane++)
          color |= (((img[plane * stride + row * w + col]) << k) & 0x80) >> (4 + plane);
        tmp[(size_t)row * pw + col * 8 + k] = vga16_pals[0][color];
      }
  out->w = pw * scale; out->h = rows_phys * scale; out->from_png = 0;
  out->px = upscale(tmp, pw, rows_phys);
  free(tmp);
  return out->px ? 0 : -1;
}

static int builtin_glyph(int cls, int slot, xa_img *out)
{
  int ch = (unsigned char)xa_glyph_chars[slot], x, y;
  const Uint3 *data = ascii2vga[ch - 32];
  unsigned int tmp[24 * 24];
  if (!data) return -1;
  for (y = 0; y < 24; y++)
    for (x = 0; x < 24; x++) {
      int b = data[y * 12 + (x >> 1)], color = (x & 1) ? (b & 15) : (b >> 4);
      if (color == 10) { if (cls == 2) color = 12; else if (cls == 3) color = 14; }
      else if (color == 12) { if (cls == 1) color = 2; else if (cls == 2) color = 4; else if (cls == 3) color = 6; }
      tmp[y * 24 + x] = color ? vga16_pals[0][color] : 0;
    }
  out->w = 24 * scale; out->h = 24 * scale; out->from_png = 0;
  out->px = upscale(tmp, 24, 24);
  return out->px ? 0 : -1;
}

static int builtin_title(xa_img *out)
{
  unsigned int *tmp = (unsigned int *)malloc(640 * 400 * 4);
  int i;
  if (!tmp) return -1;
  for (i = 0; i < 640 * 400 / 2; i++) {
    tmp[i * 2] = vga16_pals[0][vga_title_data[i] >> 4];
    tmp[i * 2 + 1] = vga16_pals[0][vga_title_data[i] & 15];
  }
  out->w = 640 * scale; out->h = 400 * scale; out->from_png = 0;
  out->px = upscale(tmp, 640, 400);
  free(tmp);
  return out->px ? 0 : -1;
}

/* ---------------------------------------------------------------- PNG loading */
/* returns 1 and fills *out if the PNG exists, decodes, and is resampled to dw x dh */
static int load_png(const char *rel, int dw, int dh, xa_img *out)
{
  char path[600];
  xpng_image im;
  FILE *probe;
  sprintf(path, "%s%s", root, rel);
  probe = fopen(path, "rb");
  if (!probe) return 0;                                   /* simply not there: silent fallback */
  fclose(probe);
  if (xpng_load_file(path, &im)) { alog("FAILED  %s: %s (using built-in art)", rel, xpng_error()); st.failed++; return 0; }
  out->px = xa_resize(im.px, im.w, im.h, dw, dh);
  if (im.w != dw || im.h != dh) alog("resized %s from %dx%d to %dx%d", rel, im.w, im.h, dw, dh);
  xpng_free(&im);
  if (!out->px) return 0;
  out->w = dw; out->h = dh; out->from_png = 1;
  return 1;
}

static void need_sprite(int i)
{
  const xa_sprinfo *si = &xa_sprites[i];
  int canon = si->alias >= 0 ? si->alias : i;
  if (spr_done[i]) return;
  if (canon != i) {                                       /* shares the canonical sprite's art */
    need_sprite(canon);
    spr[i] = spr[canon]; spr_done[i] = 2; return;
  }
  if (load_png(si->path, 8 * si->w * scale, 2 * si->h * scale, &spr[i])) st.sprites_png++;
  else if (builtin_sprite(i, &spr[i]) == 0) st.sprites_builtin++;
  spr_done[i] = 1;
}

static void need_glyph(int cls, int slot)
{
  char rel[128];
  if (glyph_done[cls][slot]) return;
  sprintf(rel, "font/%s/%s.png", xa_class_dirs[cls], xa_glyph_files[slot]);
  if (load_png(rel, 24 * scale, 24 * scale, &glyph[cls][slot])) st.glyphs_png++;
  else if (builtin_glyph(cls, slot, &glyph[cls][slot]) == 0) st.glyphs_builtin++;
  glyph_done[cls][slot] = 1;
}

static void need_title(void)
{
  if (title_done) return;
  if (load_png("title/title.png", 640 * scale, 400 * scale, &title)) st.title_png = 1;
  else builtin_title(&title);
  title_done = 1;
}

const xa_img *xa_sprite(int ch)
{
  if (ch < 0 || ch >= XA_NSPRITES) return NULL;
  need_sprite(ch);
  return spr[ch].px ? &spr[ch] : NULL;
}

const xa_img *xa_glyph(int cls, int ch)
{
  int slot;
  const char *p;
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (cls < 0 || cls > 3 || ch < 32 || ch > 126 || !ascii2vga[ch - 32]) return NULL;
  p = strchr(xa_glyph_chars, ch);
  if (!p || !ch) return NULL;
  slot = (int)(p - xa_glyph_chars);
  need_glyph(cls, slot);
  return glyph[cls][slot].px ? &glyph[cls][slot] : NULL;
}

const xa_img *xa_title(void) { need_title(); return title.px ? &title : NULL; }

void xa_shutdown(void)
{
  int i, c;
  for (i = 0; i < XA_NSPRITES; i++) if (spr_done[i] == 1) free(spr[i].px);
  for (c = 0; c < 4; c++) for (i = 0; i < XA_NGLYPHS; i++) if (glyph_done[c][i]) free(glyph[c][i].px);
  if (title_done) free(title.px);
  memset(spr, 0, sizeof spr); memset(spr_done, 0, sizeof spr_done);
  memset(glyph, 0, sizeof glyph); memset(glyph_done, 0, sizeof glyph_done);
  memset(&title, 0, sizeof title); title_done = 0;
  memset(&st, 0, sizeof st);
  inited = 0; enabled = 0;
}

/* ---------------------------------------------------------------- init */
int xa_init(void)
{
  char cfg[600];
  int i, c;
  if (inited) return enabled;
  xa_shutdown();
  inited = 1;
  sprintf(cfg, "%sassets_log.txt", root);
  logf = fopen(cfg, "w");
  sprintf(cfg, "%sconfig.ini", root);
  enabled = (int)GetINIInt("Assets", "Enabled", 1, cfg);
  scale = (int)GetINIInt("Assets", "Scale", 2, cfg);
  filter = (int)GetINIInt("Assets", "Filter", 1, cfg);
  if (scale < 1) scale = 1;
  if (scale > 4) scale = 4;
  alog("asset root: %s", root);
  alog("Enabled=%d Scale=%d Filter=%d", enabled, scale, filter);
  if (enabled) {
    if ((int)GetINIInt("Assets", "Preload", 1, cfg)) {
      for (i = 0; i < XA_NSPRITES; i++) need_sprite(i);
      for (c = 0; c < 4; c++) for (i = 0; i < XA_NGLYPHS; i++) need_glyph(c, i);
      need_title();
    }
    alog("sprites: %d from PNG, %d built-in; glyphs: %d from PNG, %d built-in; title from PNG: %d; failed files: %d",
         st.sprites_png, st.sprites_builtin, st.glyphs_png, st.glyphs_builtin, st.title_png, st.failed);
  }
  if (logf) { fclose(logf); logf = NULL; }
  return enabled;
}
