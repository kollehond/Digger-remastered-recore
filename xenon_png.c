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
#include "xenon_png.h"

static const char *err_msg = "";
const char *xpng_error(void) { return err_msg; }
static int fail(const char *m) { err_msg = m; return -1; }

/* ------------------------------------------------------------------ inflate */
typedef struct {
  unsigned short *tab;      /* (symbol << 4) | length, indexed by bit-reversed code */
  int bits;                 /* table index width = longest code */
} huff_t;

typedef struct {
  const unsigned char *in, *end;
  unsigned long bitbuf;
  int bitcnt;
  int overrun;
  unsigned char *out;
  size_t outlen, outcap;
} inf_t;

static void refill(inf_t *s)
{
  while (s->bitcnt <= 24) {
    unsigned long b = 0;
    if (s->in < s->end) b = *s->in++; else s->overrun++;
    s->bitbuf |= b << s->bitcnt;
    s->bitcnt += 8;
  }
}
static unsigned getbits(inf_t *s, int n)
{
  unsigned v;
  if (n == 0) return 0;
  if (s->bitcnt < n) refill(s);
  v = (unsigned)(s->bitbuf & ((1UL << n) - 1));
  s->bitbuf >>= n; s->bitcnt -= n;
  return v;
}

static int huff_build(huff_t *h, const unsigned char *lens, int n)
{
  int count[16], next[16], i, maxb = 0, code = 0;
  memset(count, 0, sizeof count);
  for (i = 0; i < n; i++) { count[lens[i]]++; if (lens[i] > maxb) maxb = lens[i]; }
  count[0] = 0;
  h->bits = maxb ? maxb : 1;
  h->tab = (unsigned short *)calloc((size_t)1 << h->bits, sizeof(unsigned short));
  if (!h->tab) return -1;
  for (i = 1; i <= 15; i++) { code = (code + count[i - 1]) << 1; next[i] = code; }
  for (i = 0; i < n; i++) {
    int L = lens[i];
    if (L) {
      int c = next[L]++, rev = 0, k;
      for (k = 0; k < L; k++) { rev = (rev << 1) | (c & 1); c >>= 1; }
      for (k = rev; k < (1 << h->bits); k += (1 << L))
        h->tab[k] = (unsigned short)((i << 4) | L);
    }
  }
  return 0;
}
static void huff_free(huff_t *h) { free(h->tab); h->tab = NULL; }

static int decode_sym(inf_t *s, const huff_t *h)
{
  unsigned short e;
  if (s->bitcnt < h->bits) refill(s);
  e = h->tab[s->bitbuf & ((1UL << h->bits) - 1)];
  if ((e & 15) == 0) return -1;
  s->bitbuf >>= (e & 15); s->bitcnt -= (e & 15);
  return e >> 4;
}

static const unsigned short len_base[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const unsigned char  len_extra[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const unsigned short dist_base[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const unsigned char  dist_extra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

static int inflate_codes(inf_t *s, const huff_t *lit, const huff_t *dist)
{
  for (;;) {
    int sym = decode_sym(s, lit);
    if (sym < 0) return fail("bad Huffman code");
    if (sym < 256) {
      if (s->outlen >= s->outcap) return fail("image data larger than expected");
      s->out[s->outlen++] = (unsigned char)sym;
    } else if (sym == 256) {
      return 0;
    } else {
      int li = sym - 257, d, length;
      size_t dd, i;
      if (li >= 29) return fail("bad length symbol");
      length = len_base[li] + (int)getbits(s, len_extra[li]);
      d = decode_sym(s, dist);
      if (d < 0 || d >= 30) return fail("bad distance symbol");
      dd = dist_base[d] + getbits(s, dist_extra[d]);
      if (dd > s->outlen) return fail("distance too far back");
      if (s->outlen + (size_t)length > s->outcap) return fail("image data larger than expected");
      for (i = 0; i < (size_t)length; i++) { s->out[s->outlen] = s->out[s->outlen - dd]; s->outlen++; }
    }
    if (s->overrun > 8) return fail("compressed data truncated");
  }
}

static int inflate_block_fixed(inf_t *s)
{
  unsigned char l[288]; huff_t lit, dist; int i, r;
  for (i = 0; i < 144; i++) l[i] = 8;
  for (; i < 256; i++) l[i] = 9;
  for (; i < 280; i++) l[i] = 7;
  for (; i < 288; i++) l[i] = 8;
  if (huff_build(&lit, l, 288)) return fail("out of memory");
  for (i = 0; i < 30; i++) l[i] = 5;
  if (huff_build(&dist, l, 30)) { huff_free(&lit); return fail("out of memory"); }
  r = inflate_codes(s, &lit, &dist);
  huff_free(&lit); huff_free(&dist);
  return r;
}

static int inflate_block_dynamic(inf_t *s)
{
  static const unsigned char order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
  unsigned char lens[320]; huff_t cl, lit, dist;
  int nlen = (int)getbits(s, 5) + 257, ndist = (int)getbits(s, 5) + 1, ncode = (int)getbits(s, 4) + 4;
  int i, r;
  if (nlen > 286 || ndist > 30) return fail("bad dynamic block header");
  memset(lens, 0, sizeof lens);
  for (i = 0; i < ncode; i++) lens[order[i]] = (unsigned char)getbits(s, 3);
  if (huff_build(&cl, lens, 19)) return fail("out of memory");
  memset(lens, 0, sizeof lens);
  for (i = 0; i < nlen + ndist;) {
    int sym = decode_sym(s, &cl), rep, val = 0;
    if (sym < 0) { huff_free(&cl); return fail("bad code-length code"); }
    if (sym < 16) { lens[i++] = (unsigned char)sym; continue; }
    if (sym == 16) { if (i == 0) { huff_free(&cl); return fail("bad repeat"); } val = lens[i - 1]; rep = 3 + (int)getbits(s, 2); }
    else if (sym == 17) rep = 3 + (int)getbits(s, 3);
    else rep = 11 + (int)getbits(s, 7);
    if (i + rep > nlen + ndist) { huff_free(&cl); return fail("code lengths overflow"); }
    while (rep--) lens[i++] = (unsigned char)val;
  }
  huff_free(&cl);
  if (huff_build(&lit, lens, nlen)) return fail("out of memory");
  if (huff_build(&dist, lens + nlen, ndist)) { huff_free(&lit); return fail("out of memory"); }
  r = inflate_codes(s, &lit, &dist);
  huff_free(&lit); huff_free(&dist);
  return r;
}

/* zlib stream -> exactly 'outcap' bytes (or fewer; returns length in *outlen) */
static int zlib_inflate(const unsigned char *in, size_t inlen, unsigned char *out, size_t outcap, size_t *outlen)
{
  inf_t s; int last;
  if (inlen < 2 || (in[0] & 15) != 8 || ((in[0] << 8) | in[1]) % 31) return fail("not a zlib stream");
  if (in[1] & 0x20) return fail("zlib preset dictionary not supported");
  memset(&s, 0, sizeof s);
  s.in = in + 2; s.end = in + inlen; s.out = out; s.outcap = outcap;
  do {
    int type;
    last = (int)getbits(&s, 1);
    type = (int)getbits(&s, 2);
    if (type == 0) {
      unsigned len, nlen;
      s.bitbuf >>= (s.bitcnt & 7); s.bitcnt -= (s.bitcnt & 7);   /* align to a byte */
      len = getbits(&s, 16); nlen = getbits(&s, 16);
      if ((len ^ 0xffff) != nlen) return fail("bad stored block");
      while (len--) {
        if (s.outlen >= s.outcap) return fail("image data larger than expected");
        s.out[s.outlen++] = (unsigned char)getbits(&s, 8);
      }
    } else if (type == 1) { if (inflate_block_fixed(&s)) return -1; }
    else if (type == 2) { if (inflate_block_dynamic(&s)) return -1; }
    else return fail("bad block type");
    if (s.overrun > 8) return fail("compressed data truncated");
  } while (!last);
  *outlen = s.outlen;
  return 0;
}

/* ------------------------------------------------------------------ PNG */
static unsigned be32(const unsigned char *p) { return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static int paeth(int a, int b, int c)
{
  int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
  return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

void xpng_free(xpng_image *im) { if (im) { free(im->px); im->px = NULL; im->w = im->h = 0; } }

int xpng_decode(const unsigned char *d, size_t n, xpng_image *out)
{
  static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  size_t pos = 8, idatlen = 0, rawcap, rawlen = 0, rb, i;
  unsigned w = 0, h = 0; int depth = 0, ctype = -1, interlace = 0, channels, bpp_bits, bpp, x, y;
  unsigned char pal[256][3], palA[256]; int npal = 0, haveTrns = 0;
  unsigned trnsKey[3] = {0, 0, 0};
  unsigned char *idat = NULL, *raw = NULL;
  int rc = -1;
  out->px = NULL; out->w = out->h = 0;
  if (n < 8 || memcmp(d, sig, 8)) return fail("not a PNG file");
  memset(palA, 255, sizeof palA);

  /* pass 1: sizes */
  while (pos + 12 <= n) {
    unsigned len = be32(d + pos);
    const unsigned char *t = d + pos + 4, *body = d + pos + 8;
    if (pos + 12 + (size_t)len > n) return fail("PNG chunk runs past end of file");
    if (!memcmp(t, "IHDR", 4)) {
      if (len < 13) return fail("bad IHDR");
      w = be32(body); h = be32(body + 4); depth = body[8]; ctype = body[9]; interlace = body[12];
    } else if (!memcmp(t, "IDAT", 4)) idatlen += len;
    else if (!memcmp(t, "IEND", 4)) break;
    pos += 12 + len;
  }
  if (ctype < 0 || !w || !h || w > 16384 || h > 16384) return fail("bad or missing IHDR");
  if ((unsigned long long)w * h > 16777216ULL) return fail("image too large (limit 16 megapixels)");
  if (interlace) return fail("interlaced PNG not supported (save without interlacing)");
  switch (ctype) {
    case 0: channels = 1; if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) return fail("bad depth"); break;
    case 2: channels = 3; if (depth != 8 && depth != 16) return fail("bad depth"); break;
    case 3: channels = 1; if (depth != 1 && depth != 2 && depth != 4 && depth != 8) return fail("bad depth"); break;
    case 4: channels = 2; if (depth != 8 && depth != 16) return fail("bad depth"); break;
    case 6: channels = 4; if (depth != 8 && depth != 16) return fail("bad depth"); break;
    default: return fail("bad colour type");
  }
  bpp_bits = channels * depth; bpp = bpp_bits >= 8 ? bpp_bits / 8 : 1;
  rb = ((size_t)w * bpp_bits + 7) / 8;
  rawcap = (rb + 1) * h;
  if (!idatlen) return fail("PNG has no image data");
  idat = (unsigned char *)malloc(idatlen);
  raw = (unsigned char *)malloc(rawcap);
  if (!idat || !raw) { free(idat); free(raw); return fail("out of memory"); }

  /* pass 2: collect IDAT, palette, transparency */
  pos = 8; idatlen = 0;
  while (pos + 12 <= n) {
    unsigned len = be32(d + pos);
    const unsigned char *t = d + pos + 4, *body = d + pos + 8;
    if (!memcmp(t, "IDAT", 4)) { memcpy(idat + idatlen, body, len); idatlen += len; }
    else if (!memcmp(t, "PLTE", 4)) { npal = (int)(len / 3); if (npal > 256) npal = 256; for (i = 0; i < (size_t)npal; i++) { pal[i][0] = body[3*i]; pal[i][1] = body[3*i+1]; pal[i][2] = body[3*i+2]; } }
    else if (!memcmp(t, "tRNS", 4)) {
      haveTrns = 1;
      if (ctype == 3) { for (i = 0; i < len && i < 256; i++) palA[i] = body[i]; }
      else if (ctype == 0 && len >= 2) trnsKey[0] = (body[0] << 8) | body[1];
      else if (ctype == 2 && len >= 6) { trnsKey[0] = (body[0] << 8) | body[1]; trnsKey[1] = (body[2] << 8) | body[3]; trnsKey[2] = (body[4] << 8) | body[5]; }
    } else if (!memcmp(t, "IEND", 4)) break;
    pos += 12 + len;
  }
  if (zlib_inflate(idat, idatlen, raw, rawcap, &rawlen)) goto done;
  if (rawlen < rawcap) { fail("image data shorter than expected"); goto done; }

  /* unfilter in place */
  for (y = 0; y < (int)h; y++) {
    unsigned char *row = raw + (size_t)y * (rb + 1) + 1, *prev = y ? row - (rb + 1) : NULL, f = row[-1];
    if (f > 4) { fail("bad scanline filter"); goto done; }
    for (i = 0; i < rb; i++) {
      int a = i >= (size_t)bpp ? row[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= (size_t)bpp) ? prev[i - bpp] : 0, v = row[i];
      switch (f) { case 1: v += a; break; case 2: v += b; break; case 3: v += (a + b) >> 1; break; case 4: v += paeth(a, b, c); break; }
      row[i] = (unsigned char)v;
    }
  }

  out->px = (unsigned int *)malloc((size_t)w * h * 4);
  if (!out->px) { fail("out of memory"); goto done; }
  out->w = (int)w; out->h = (int)h;
  for (y = 0; y < (int)h; y++) {
    const unsigned char *row = raw + (size_t)y * (rb + 1) + 1;
    unsigned int *dst = out->px + (size_t)y * w;
    for (x = 0; x < (int)w; x++) {
      unsigned r, g, b, a = 255, v;
      switch (ctype) {
        case 0: case 3: {
          if (depth == 8) v = row[x];
          else if (depth == 16) v = (row[2*x] << 8) | row[2*x+1];
          else { int per = 8 / depth, sh = 8 - depth * (x % per + 1); v = (row[x / per] >> sh) & ((1 << depth) - 1); }
          if (ctype == 3) { if ((int)v >= npal) { v = 0; r = g = b = 0; } else { r = pal[v][0]; g = pal[v][1]; b = pal[v][2]; } a = palA[v & 255]; }
          else {
            unsigned maxv = (1u << depth) - 1;
            r = g = b = depth == 16 ? (v >> 8) : (v * 255 / maxv);
            if (haveTrns && v == trnsKey[0]) a = 0;
          }
          break; }
        case 2: {
          unsigned rv, gv, bv;
          if (depth == 8) { rv = row[3*x]; gv = row[3*x+1]; bv = row[3*x+2]; r = rv; g = gv; b = bv; }
          else { rv = (row[6*x] << 8) | row[6*x+1]; gv = (row[6*x+2] << 8) | row[6*x+3]; bv = (row[6*x+4] << 8) | row[6*x+5]; r = rv >> 8; g = gv >> 8; b = bv >> 8; }
          if (haveTrns && rv == trnsKey[0] && gv == trnsKey[1] && bv == trnsKey[2]) a = 0;
          break; }
        case 4:
          if (depth == 8) { r = g = b = row[2*x]; a = row[2*x+1]; }
          else { r = g = b = row[4*x]; a = row[4*x+2]; }
          break;
        default:
          if (depth == 8) { r = row[4*x]; g = row[4*x+1]; b = row[4*x+2]; a = row[4*x+3]; }
          else { r = row[8*x]; g = row[8*x+2]; b = row[8*x+4]; a = row[8*x+6]; }
      }
      dst[x] = (a << 24) | (r << 16) | (g << 8) | b;
    }
  }
  rc = 0;
done:
  free(idat); free(raw);
  if (rc && out->px) { free(out->px); out->px = NULL; out->w = out->h = 0; }
  return rc;
}

int xpng_load_file(const char *path, xpng_image *out)
{
  FILE *f = fopen(path, "rb");
  unsigned char *buf; long sz; int rc;
  out->px = NULL; out->w = out->h = 0;
  if (!f) return fail("cannot open file");
  fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
  if (sz <= 0) { fclose(f); return fail("empty file"); }
  buf = (unsigned char *)malloc((size_t)sz);
  if (!buf) { fclose(f); return fail("out of memory"); }
  if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(buf); return fail("read error"); }
  fclose(f);
  rc = xpng_decode(buf, (size_t)sz, out);
  free(buf);
  return rc;
}

/* ------------------------------------------------------------------ encoder (tests/tools) */
static unsigned crc_table[256]; static int crc_init = 0;
static unsigned crc32_update(unsigned c, const unsigned char *p, size_t n)
{
  size_t i;
  if (!crc_init) { unsigned k, j; for (k = 0; k < 256; k++) { unsigned v = k; for (j = 0; j < 8; j++) v = (v & 1) ? 0xedb88320u ^ (v >> 1) : v >> 1; crc_table[k] = v; } crc_init = 1; }
  c = ~c; for (i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 255] ^ (c >> 8); return ~c;
}
static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static unsigned char *chunk(unsigned char *p, const char *type, const unsigned char *body, size_t len)
{
  unsigned c;
  put32(p, (unsigned)len); memcpy(p + 4, type, 4); if (len) memcpy(p + 8, body, len);
  c = crc32_update(0, p + 4, len + 4); put32(p + 8 + len, c);
  return p + 12 + len;
}
int xpng_encode(const xpng_image *im, unsigned char **out, size_t *outlen)
{
  size_t rb = (size_t)im->w * 4, rawlen = (rb + 1) * im->h, nblk = (rawlen + 65534) / 65535, zlen = 2 + rawlen + nblk * 5 + 4;
  unsigned char *raw = (unsigned char *)malloc(rawlen), *z = (unsigned char *)malloc(zlen), *buf, *p, hdr[13];
  size_t y, off = 0, zp = 2, i; unsigned a = 1, b = 0;
  if (!raw || !z) { free(raw); free(z); return -1; }
  for (y = 0; y < (size_t)im->h; y++) {
    unsigned char *row = raw + y * (rb + 1);
    row[0] = 0;
    for (i = 0; i < (size_t)im->w; i++) { unsigned v = im->px[y * im->w + i]; row[1+4*i] = v >> 16; row[2+4*i] = v >> 8; row[3+4*i] = v; row[4+4*i] = v >> 24; }
  }
  z[0] = 0x78; z[1] = 0x01;
  while (off < rawlen) {
    size_t n = rawlen - off > 65535 ? 65535 : rawlen - off;
    z[zp++] = (off + n == rawlen); z[zp++] = n & 255; z[zp++] = n >> 8; z[zp++] = ~n & 255; z[zp++] = (~n >> 8) & 255;
    memcpy(z + zp, raw + off, n); zp += n; off += n;
  }
  for (i = 0; i < rawlen; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
  put32(z + zp, (b << 16) | a); zp += 4;
  buf = (unsigned char *)malloc(8 + 25 + 12 + zp + 12);
  if (!buf) { free(raw); free(z); return -1; }
  memcpy(buf, "\x89PNG\r\n\x1a\n", 8); p = buf + 8;
  put32(hdr, im->w); put32(hdr + 4, im->h); hdr[8] = 8; hdr[9] = 6; hdr[10] = hdr[11] = hdr[12] = 0;
  p = chunk(p, "IHDR", hdr, 13); p = chunk(p, "IDAT", z, zp); p = chunk(p, "IEND", NULL, 0);
  *out = buf; *outlen = (size_t)(p - buf);
  free(raw); free(z);
  return 0;
}
