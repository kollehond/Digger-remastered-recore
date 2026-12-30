/* Digger Remastered - Xbox 360 (libxenon) port
   Copyright (c) 2026 the Digger Xbox 360 port contributors
   Based on Digger Remastered, Copyright (c) Andrew Jenner 1998-2004.

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2 of the License, or (at your
   option) any later version. It is distributed WITHOUT ANY WARRANTY; see
   the GNU General Public License (COPYING) for details. */

/* Digger Remastered - Xbox 360 port: video.
   Drawing routines ported from win_vid.c.

   Two layers are kept in step:
     * LOGIC  - the original 640x400 8-bit indexed buffer ("back"). The game reads it
                back (vgagetpix) for collision/dig detection, so it is never altered
                by the PNG art: mods cannot change gameplay.
     * VISUAL - a true-colour buffer (640*S x 400*S, S from assets/config.ini) that
                receives every draw operation using the PNG art (xenon_assets.c).
   Only the visual layer is sent to the screen. If the PNG pipeline is disabled
   (config Enabled=0) or CGA mode is selected, the logic buffer is shown directly
   through the palette, exactly as before. */
#include <string.h>
#include <stdlib.h>
#include "def.h"
#include "hardware.h"
#include "sprite.h"
#include "xenon_plat.h"
#include "xenon_pal.h"
#include "xenon_palfx.h"
#include "xenon_assets.h"

extern Uint3 *ascii2vga[], *ascii2cga[], *vgatable[], *cgatable[];
extern const unsigned char vga_title_data[], cga_title_data[];
extern void (*ginit)(void), (*gpal)(Sint4), (*ginten)(Sint4), (*gclear)(void);

#define W 640
#define H 400
static unsigned char back[W * H];
static int cur_pal = 0, cur_int = 0, cga_mode = 0;
int xv_dirty = 1;

/* ---- visual layer ---- */
static unsigned int *vis = NULL, *vis_saved = NULL, *vis_tmp = NULL;
static int vs = 1, vw = W, vh = H, vis_on = 0, assets_on = 0, assets_tried = 0;
static int dim_mismatch = 0;

static void vis_setup(void)
{
  if (!assets_tried) { assets_tried = 1; assets_on = xa_init(); }
  vis_on = assets_on && !cga_mode;
  if (vis_on && !vis) {
    vs = xa_scale(); vw = W * vs; vh = H * vs;
    vis = (unsigned int *)malloc((size_t)vw * vh * 4);
    vis_tmp = (unsigned int *)malloc((size_t)vw * vh * 4);
    if (!vis || !vis_tmp) { free(vis); free(vis_tmp); vis = vis_tmp = NULL; vis_on = 0; assets_on = 0; return; }
    { size_t i; for (i = 0; i < (size_t)vw * vh; i++) vis[i] = 0xFF000000u; }
  }
}

static void vfill(int x, int y, int w, int h, unsigned int c)
{
  int r, k;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > vw) w = vw - x;
  if (y + h > vh) h = vh - y;
  for (r = 0; r < h; r++) for (k = 0; k < w; k++) vis[(size_t)(y + r) * vw + x + k] = c;
}

/* alpha-composite an image over the (opaque) visual buffer, clipped to the screen */
static void vblend(const xa_img *im, int dx, int dy)
{
  int x0 = 0, y0 = 0, x1 = im->w, y1 = im->h, x, y;
  if (dx < 0) x0 = -dx;
  if (dy < 0) y0 = -dy;
  if (dx + x1 > vw) x1 = vw - dx;
  if (dy + y1 > vh) y1 = vh - dy;
  for (y = y0; y < y1; y++) {
    const unsigned int *s = im->px + (size_t)y * im->w;
    unsigned int *d = vis + (size_t)(dy + y) * vw + dx;
    for (x = x0; x < x1; x++) {
      unsigned int p = s[x], a = p >> 24;
      if (a == 255) d[x] = p;
      else if (a) {
        unsigned int q = d[x], ia = 255 - a;
        d[x] = 0xFF000000u
             | ((((p >> 16 & 255) * a + (q >> 16 & 255) * ia + 127) / 255) << 16)
             | ((((p >> 8 & 255) * a + (q >> 8 & 255) * ia + 127) / 255) << 8)
             |  (((p & 255) * a + (q & 255) * ia + 127) / 255);
      }
    }
  }
}

/* background-under-sprite buffers for the visual layer, keyed by the game's buffer pointer */
typedef struct { Uint3 *key; int w, h; unsigned int *px; } vslot_t;
static vslot_t vslots[128];

static vslot_t *vslot_find(Uint3 *p, int create, int pw, int ph)
{
  int i, free_i = -1;
  for (i = 0; i < 128; i++) {
    if (vslots[i].key == p) {
      if (vslots[i].w != pw || vslots[i].h != ph) {
        free(vslots[i].px); vslots[i].px = (unsigned int *)malloc((size_t)pw * ph * 4);
        vslots[i].w = pw; vslots[i].h = ph;
      }
      return vslots[i].px ? &vslots[i] : NULL;
    }
    if (!vslots[i].key && free_i < 0) free_i = i;
  }
  if (!create || free_i < 0) return NULL;
  vslots[free_i].key = p; vslots[free_i].w = pw; vslots[free_i].h = ph;
  vslots[free_i].px = (unsigned int *)malloc((size_t)pw * ph * 4);
  return vslots[free_i].px ? &vslots[free_i] : NULL;
}

/* send the current picture to the screen (called from xenon_pump) */
void xv_present_if_dirty(void)
{
  static unsigned int frame[W * H];
  const unsigned int *pal;
  int i;
  if (!xv_dirty) return;
  xv_dirty = 0;
  if (vis_on) {
    if (!cur_pal && !cur_int) {
      xp_present(vis, vw, vh, xa_filter());
    } else {                                   /* palette/intensity flash on true-colour art */
      size_t n = (size_t)vw * vh, k;
      for (k = 0; k < n; k++) vis_tmp[k] = xfx_apply(vis[k], cur_pal, cur_int);
      xp_present(vis_tmp, vw, vh, xa_filter());
    }
    return;
  }
  pal = (cga_mode ? cga16_pals : vga16_pals)[cur_pal * 2 + cur_int];
  for (i = 0; i < W * H; i++) frame[i] = pal[back[i] & 15];
  xp_present(frame, W, H, 0);
}

static void blit_title(const unsigned char *d)
{
  int i;
  for (i = 0; i < W * H / 2; i++) {
    back[i * 2]     = d[i] >> 4;
    back[i * 2 + 1] = d[i] & 15;
  }
  xv_dirty = 1;
}

void vgainit(void) { cga_mode = 0; vis_setup(); xv_dirty = 1; }
void cgainit(void) { cga_mode = 1; vis_on = 0; xv_dirty = 1; }
void vgaclear(void)
{
  memset(back, 0, sizeof back);
  if (vis_on) vfill(0, 0, vw, vh, 0xFF000000u);
  xv_dirty = 1;
}
void cgaclear(void) { vgaclear(); }
void vgapal(Sint4 pal) { cur_pal = pal & 1; xv_dirty = 1; }
void cgapal(Sint4 pal) { vgapal(pal); }
void vgainten(Sint4 inten) { cur_int = inten & 1; xv_dirty = 1; }
void cgainten(Sint4 inten) { vgainten(inten); }
void vgatitle(void)
{
  blit_title(vga_title_data);
  if (vis_on) {
    const xa_img *t = xa_title();
    vfill(0, 0, vw, vh, 0xFF000000u);
    if (t) vblend(t, 0, 0);
  }
}
void cgatitle(void) { blit_title(cga_title_data); }

Sint4 vgagetpix(Sint4 x, Sint4 y)
{
  Sint4 rval = 0;
  Uint4 xi, yi;
  if (x > 319 || y > 199) return 0xff;
  for (yi = 0; yi < 2; yi++)
    for (xi = 0; xi < 8; xi++)
      if (back[(y * 2 + yi) * W + x * 2 + xi]) rval |= 0x80 >> xi;
  return rval & 0xee;
}
Sint4 cgagetpix(Sint4 x, Sint4 y) { return vgagetpix(x, y); }

void vgawrite(Sint4 x, Sint4 y, Sint4 ch, Sint4 c)
{
  int yi, xi, color;
  ch -= 32;
  if (ch < 0x5f) {
    if (ascii2vga[ch]) {
      for (yi = 0; yi < 24; yi++)
        for (xi = 0; xi < 24; xi++) {
          if (xi & 1) color = ascii2vga[ch][yi * 12 + (xi >> 1)] & 0x0F;
          else        color = ascii2vga[ch][yi * 12 + (xi >> 1)] >> 4;
          if (color == 10) {
            if (c == 2) color = 12;
            else if (c == 3) color = 14;
          } else if (color == 12) {
            if (c == 1) color = 2;
            else if (c == 2) color = 4;
            else if (c == 3) color = 6;
          }
          back[(y * 2 + yi) * W + x * 2 + xi] = (unsigned char)color;
        }
    } else
      for (yi = 0; yi < 24; yi++) memset(&back[(y * 2 + yi) * W + x * 2], 0, 24);
  }
  if (vis_on && ch >= 0 && ch < 0x5f) {
    const xa_img *g = xa_glyph(c & 3, ch + 32);
    vfill(x * 2 * vs, y * 2 * vs, 24 * vs, 24 * vs, 0xFF000000u);
    if (g) vblend(g, x * 2 * vs, y * 2 * vs);
  }
  xv_dirty = 1;
}

void cgawrite(Sint4 x, Sint4 y, Sint4 ch, Sint4 c)
{
  int yi, xi, color;
  ch -= 32;
  if (ch < 0x5f) {
    if (ascii2cga[ch]) {
      for (yi = 0; yi < 12; yi++)
        for (xi = 0; xi < 12; xi++) {
          unsigned char *d = &back[(y * 2 + yi * 2) * W + x * 2 + xi * 2];
          if (xi & 1) color = ascii2cga[ch][yi * 6 + (xi >> 1)] & 0x0F;
          else        color = ascii2cga[ch][yi * 6 + (xi >> 1)] >> 4;
          color &= c;
          d[0] = d[1] = d[W] = d[W + 1] = (unsigned char)color;
        }
    } else
      for (yi = 0; yi < 24; yi++) memset(&back[(y * 2 + yi) * W + x * 2], 0, 24);
  }
  xv_dirty = 1;
}

void vgaputim(Sint4 x, Sint4 y, Sint4 ch, Sint4 w, Sint4 h)
{
  unsigned char *src = vgatable[ch * 2], *mask = vgatable[ch * 2 + 1];
  unsigned char *dst = &back[y * 2 * W + x * 2], *end = back + W * H;
  long plane_off = (long)w * h * 2;
  int row, col, i, plane, color;
  for (row = 0; row < h * 2; row++) {
    for (col = 0; col < w; col++) {
      for (i = 0; i < 8; i++) {
        if (!((*mask) & (0x80 >> i))) {
          color = 0;
          for (plane = 0; plane < 4; plane++)
            color |= (((*(src + plane * plane_off)) << i) & 0x80) >> (4 + plane);
          if (dst < end) *dst = (unsigned char)color;
        }
        dst++;
      }
      src++; mask++;
    }
    dst += W - w * 8;
  }
  if (vis_on) {
    int tw, th;
    if (xa_sprite_dims(ch, &tw, &th) && tw == w && th == h) {
      const xa_img *im = xa_sprite(ch);
      if (im) vblend(im, x * 2 * vs, y * 2 * vs);
    } else
      dim_mismatch++;                      /* unknown draw size: logic layer only */
  }
  xv_dirty = 1;
}

void cgaputim(Sint4 x, Sint4 y, Sint4 ch, Sint4 w, Sint4 h)
{
  unsigned char *src = cgatable[ch * 2], *mask = cgatable[ch * 2 + 1];
  unsigned char *dst = &back[y * 2 * W + x * 2], *end = back + W * H;
  int row, col, i, color;
  for (row = 0; row < h; row++) {
    for (col = 0; col < w; col++) {
      for (i = 0; i < 4; i++) {
        if (!((*mask) & (0xC0 >> (i * 2)))) {
          color = ((*src) >> (6 - i * 2)) & 3;
          if (dst < end) dst[0] = dst[1] = dst[W] = dst[W + 1] = (unsigned char)color;
        }
        dst += 2;
      }
      src++; mask++;
    }
    dst += W * 2 - w * 8;
  }
  xv_dirty = 1;
}

void vgaputi(Sint4 x, Sint4 y, Uint3 *p, Sint4 w, Sint4 h)
{
  int i;
  for (i = 0; i < h * 2; i++)
    if (y * 2 + i < H) memcpy(&back[(y * 2 + i) * W + x * 2], p + (long)i * w * 8, (size_t)w * 8);
  if (vis_on) {
    int pw = 8 * w * vs, ph = 2 * h * vs, r, c, dx = x * 2 * vs, dy = y * 2 * vs;
    vslot_t *sl = vslot_find(p, 0, pw, ph);
    if (sl) {                                         /* restore what ggeti saved */
      for (r = 0; r < ph; r++)
        if (dy + r >= 0 && dy + r < vh)
          for (c = 0; c < pw; c++)
            if (dx + c >= 0 && dx + c < vw) vis[(size_t)(dy + r) * vw + dx + c] = sl->px[(size_t)r * pw + c];
    } else {                                          /* no saved copy: rebuild from the logic data */
      const unsigned int *pal0 = vga16_pals[0];
      for (r = 0; r < ph; r++)
        if (dy + r >= 0 && dy + r < vh)
          for (c = 0; c < pw; c++)
            if (dx + c >= 0 && dx + c < vw)
              vis[(size_t)(dy + r) * vw + dx + c] = pal0[p[(size_t)(r / vs) * w * 8 + c / vs] & 15];
    }
  }
  xv_dirty = 1;
}
void vgageti(Sint4 x, Sint4 y, Uint3 *p, Sint4 w, Sint4 h)
{
  int i;
  for (i = 0; i < h * 2; i++)
    if (y * 2 + i < H) memcpy(p + (long)i * w * 8, &back[(y * 2 + i) * W + x * 2], (size_t)w * 8);
  if (vis_on) {
    int pw = 8 * w * vs, ph = 2 * h * vs, r, c, dx = x * 2 * vs, dy = y * 2 * vs;
    vslot_t *sl = vslot_find(p, 1, pw, ph);
    if (sl) {
      for (r = 0; r < ph; r++)
        for (c = 0; c < pw; c++)
          sl->px[(size_t)r * pw + c] = (dy + r >= 0 && dy + r < vh && dx + c >= 0 && dx + c < vw)
                                       ? vis[(size_t)(dy + r) * vw + dx + c] : 0xFF000000u;
    }
  }
}
void cgaputi(Sint4 x, Sint4 y, Uint3 *p, Sint4 w, Sint4 h) { vgaputi(x, y, p, w, h); }
void cgageti(Sint4 x, Sint4 y, Uint3 *p, Sint4 w, Sint4 h) { vgageti(x, y, p, w, h); }

/* ---- helpers for the in-game menu overlay ---- */
static unsigned char saved[W * H];
void xv_save(void)
{
  memcpy(saved, back, sizeof back);
  if (vis_on) {
    if (!vis_saved) vis_saved = (unsigned int *)malloc((size_t)vw * vh * 4);
    if (vis_saved) memcpy(vis_saved, vis, (size_t)vw * vh * 4);
  }
}
void xv_restore(void)
{
  memcpy(back, saved, sizeof back);
  if (vis_on && vis_saved) memcpy(vis, vis_saved, (size_t)vw * vh * 4);
  xv_dirty = 1;
}
void xv_fillrect(int x, int y, int w, int h, int color)   /* 640x400 coords */
{
  int r;
  for (r = 0; r < h; r++)
    if (y + r >= 0 && y + r < H) memset(&back[(y + r) * W + x], color, (size_t)w);
  if (vis_on) vfill(x * vs, y * vs, w * vs, h * vs, vga16_pals[0][color & 15]);
  xv_dirty = 1;
}
void xv_flush_now(void) { xv_dirty = 1; xv_present_if_dirty(); }

/* Digger text colour class (1 green, 2 red, 3 yellow) -> palette index for fills */
int xv_cidx(int c)
{
  static const int vga[4] = {0, 10, 12, 14};
  return cga_mode ? (c & 3) : vga[c & 3];
}

/* ---- accessors for tests and diagnostics ---- */
const unsigned char *xv_debug_back(void) { return back; }
const unsigned int *xv_debug_vis(int *w, int *h) { if (w) *w = vw; if (h) *h = vh; return vis_on ? vis : NULL; }
int xv_debug_mismatches(void) { return dim_mismatch; }
int xv_visual_active(void) { return vis_on; }
/* tests: forget all visual state so the next vgainit() re-reads the asset config */
void xv_debug_reset(void)
{
  int i;
  for (i = 0; i < 128; i++) { free(vslots[i].px); vslots[i].px = NULL; vslots[i].key = NULL; }
  free(vis); free(vis_tmp); free(vis_saved);
  vis = vis_tmp = vis_saved = NULL; vis_on = assets_on = assets_tried = 0; dim_mismatch = 0;
}
