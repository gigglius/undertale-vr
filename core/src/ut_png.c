// ut_png.c - PNG -> RGBA8 for the game's texture pages (own inflate, RFC 1951; PNG filters).
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *s; size_t n, p; uint64_t bb; int bc; uint8_t *o; size_t on, cap; int err; } Inf;
static inline void refill(Inf *z) { while (z->bc <= 56) { uint64_t b = z->p < z->n ? z->s[z->p] : 0; if (z->p >= z->n + 8) { z->err = 1; return; } z->p++; z->bb |= b << z->bc; z->bc += 8; } }
static inline int bits(Inf *z, int k) { if (z->bc < k) refill(z); int v = (int)(z->bb & ((1ull << k) - 1)); z->bb >>= k; z->bc -= k; return v; }
/* fast table decode: 10-bit primary table, slow path for longer codes */
typedef struct { uint16_t cnt[16], sym[320]; int16_t fast[1024]; uint8_t flen[1024]; } Huff;
static void hbuild(Huff *h, const uint8_t *len, int n) {
  uint16_t offs[16]; memset(h->cnt, 0, sizeof h->cnt); for (int i = 0; i < n; i++) h->cnt[len[i]]++; h->cnt[0] = 0;
  offs[1] = 0; for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->cnt[i];
  for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
  memset(h->fast, -1, sizeof h->fast); memset(h->flen, 0, sizeof h->flen);
  int code = 0, idx = 0;
  for (int l = 1; l <= 10; l++) {
    for (int k = 0; k < h->cnt[l]; k++) {
      int c = code + k; int rev = 0; for (int b = 0; b < l; b++) if (c & (1 << b)) rev |= 1 << (l - 1 - b);
      for (int f = rev; f < 1024; f += 1 << l) { h->fast[f] = (int16_t)h->sym[idx + k]; h->flen[f] = (uint8_t)l; }
    }
    idx += h->cnt[l]; code = (code + h->cnt[l]) << 1;
  }
}
static int hdec(Inf *z, const Huff *h) {
  if (z->bc < 16) refill(z);
  int f = (int)(z->bb & 1023);
  if (h->flen[f]) { int l = h->flen[f]; z->bb >>= l; z->bc -= l; return h->fast[f]; }
  int code = 0, first = 0, idx = 0;
  for (int l = 1; l < 16; l++) { code |= bits(z, 1); int c = h->cnt[l]; if (code - c < first) return h->sym[idx + (code - first)];
    idx += c; first += c; first <<= 1; code <<= 1; }
  z->err = 1; return -1;
}
static const uint16_t LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t LE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t DE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static int inflate_mem(const uint8_t *src, size_t n, uint8_t *out, size_t cap, size_t *outn) {
  Inf z; memset(&z, 0, sizeof z); z.s = src; z.n = n; z.o = out; z.cap = cap; int last = 0;
  static Huff L, Dd; uint8_t ln[320];
  while (!last && !z.err) {
    last = bits(&z, 1); int t = bits(&z, 2);
    if (t == 0) { int drop = z.bc & 7; bits(&z, drop);
      int len = bits(&z, 16); bits(&z, 16);
      for (int i = 0; i < len; i++) { if (z.on >= z.cap) return -1; z.o[z.on++] = (uint8_t)bits(&z, 8); } continue; }
    if (t == 1) { for (int i = 0; i < 288; i++) ln[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; hbuild(&L, ln, 288);
      for (int i = 0; i < 30; i++) ln[i] = 5; hbuild(&Dd, ln, 30); }
    else if (t == 2) { int hl = bits(&z, 5) + 257, hd = bits(&z, 5) + 1, hc = bits(&z, 4) + 4;
      static const uint8_t ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
      uint8_t cl[19] = {0}; for (int i = 0; i < hc; i++) cl[ord[i]] = (uint8_t)bits(&z, 3); static Huff C; hbuild(&C, cl, 19);
      int i = 0; while (i < hl + hd && !z.err) { int s = hdec(&z, &C); if (s < 0) return -1;
        if (s < 16) ln[i++] = (uint8_t)s; else { int r = 0; uint8_t v = 0;
          if (s == 16) { if (!i) return -1; v = ln[i - 1]; r = 3 + bits(&z, 2); } else if (s == 17) r = 3 + bits(&z, 3); else r = 11 + bits(&z, 7);
          if (i + r > hl + hd) return -1; while (r--) ln[i++] = v; } }
      hbuild(&L, ln, hl); hbuild(&Dd, ln + hl, hd); }
    else return -1;
    for (;;) { int s = hdec(&z, &L); if (s < 0 || z.err) return -1;
      if (s < 256) { if (z.on >= z.cap) return -1; z.o[z.on++] = (uint8_t)s; continue; }
      if (s == 256) break; s -= 257; if (s >= 29) return -1;
      int len = LB[s] + bits(&z, LE[s]); int ds = hdec(&z, &Dd); if (ds < 0 || ds >= 30) return -1;
      size_t dist = DB[ds] + bits(&z, DE[ds]); if (dist > z.on || z.on + len > z.cap) return -1;
      uint8_t *q = z.o + z.on; const uint8_t *r = q - dist; for (int k = 0; k < len; k++) q[k] = r[k]; z.on += len; }
  }
  if (z.err) return -1; *outn = z.on; return 0;
}
static int paeth(int a, int b, int c) { int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c); return pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

int png_decode_rgba(const uint8_t *d, size_t n, int *W, int *H, uint8_t **rgba) {
  if (n < 33 || memcmp(d, "\x89PNG\r\n\x1a\n", 8)) return -1;
  int w = (int)be32(d + 16), h = (int)be32(d + 20), depth = d[24], ct = d[25], il = d[28];
  if (depth != 8 || il || (ct != 6 && ct != 2 && ct != 3)) return -2;
  size_t zn = 0, zc = 0; uint8_t *zd = NULL; uint8_t pal[1024]; memset(pal, 255, sizeof pal); int haspal = 0;
  for (size_t p = 8; p + 12 <= n;) {
    uint32_t L = be32(d + p); const uint8_t *t = d + p + 4; if (p + 12 + L > n) break;
    if (!memcmp(t, "IDAT", 4)) { if (zn + L > zc) { zc = (zn + L) * 2; zd = realloc(zd, zc); } memcpy(zd + zn, d + p + 8, L); zn += L; }
    else if (!memcmp(t, "PLTE", 4)) { for (uint32_t i = 0; i < L / 3 && i < 256; i++) { pal[i * 4] = d[p + 8 + i * 3]; pal[i * 4 + 1] = d[p + 9 + i * 3]; pal[i * 4 + 2] = d[p + 10 + i * 3]; } haspal = 1; }
    else if (!memcmp(t, "tRNS", 4)) { for (uint32_t i = 0; i < L && i < 256; i++) pal[i * 4 + 3] = d[p + 8 + i]; }
    else if (!memcmp(t, "IEND", 4)) break;
    p += 12 + L;
  }
  if (!zd || zn < 2) { free(zd); return -3; }
  int bpp = ct == 6 ? 4 : ct == 2 ? 3 : 1; size_t stride = (size_t)w * bpp + 1, cap = stride * h;
  uint8_t *raw = malloc(cap); size_t got = 0;
  if (inflate_mem(zd + 2, zn - 2, raw, cap, &got) || got < cap) { free(zd); free(raw); return -4; }
  free(zd);
  uint8_t *out = malloc((size_t)w * h * 4); size_t rb = (size_t)w * bpp;
  uint8_t *prev = calloc(rb, 1), *cur = malloc(rb);
  for (int y = 0; y < h; y++) {
    const uint8_t *src = raw + y * stride; int f = src[0]; src++;
    for (size_t i = 0; i < rb; i++) { int a = i >= (size_t)bpp ? cur[i - bpp] : 0, b = prev[i], c = i >= (size_t)bpp ? prev[i - bpp] : 0, x = src[i];
      switch (f) { case 1: x += a; break; case 2: x += b; break; case 3: x += (a + b) / 2; break; case 4: x += paeth(a, b, c); break; }
      cur[i] = (uint8_t)x; }
    uint8_t *o = out + (size_t)y * w * 4;
    for (int x = 0; x < w; x++) {
      if (bpp == 4) memcpy(o + x * 4, cur + x * 4, 4);
      else if (bpp == 3) { o[x * 4] = cur[x * 3]; o[x * 4 + 1] = cur[x * 3 + 1]; o[x * 4 + 2] = cur[x * 3 + 2]; o[x * 4 + 3] = 255; }
      else { memcpy(o + x * 4, pal + cur[x] * 4, 4); (void)haspal; }
    }
    uint8_t *t = prev; prev = cur; cur = t;
  }
  free(prev); free(cur); free(raw); *W = w; *H = h; *rgba = out; return 0;
}
