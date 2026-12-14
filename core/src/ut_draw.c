// ut_draw.c - software renderer for the GameMaker draw calls: views, backgrounds, tiles, instances by depth, sprites (scale,
// rotation, blend colour, alpha), fonts, primitives, surfaces. Target: the 640x480 application surface (0xAARRGGBB).
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
static void walls_clear(void);

uint32_t *FB; int FB_W = UT_W, FB_H = UT_H;
/* diagnostics (snapshot): what text drawing did in the last frame */
typedef struct { int calls, glyphs, no_glyph, no_tex, no_font, glyph_px[UT_PL_COUNT + 1], offtarget, quads, quad_px, quads_cut; } TextStat;
static TextStat ts_cur, ts_last;
static int quad_written;
static uint32_t fb_main[UT_W * UT_H];

/* current target + world->pixel transform + clip */
typedef struct { uint32_t *px; int w, h; } Target;
static Target tgt; static double tsx = 1, tsy = 1, tox = 0, toy = 0; static int clx0, cly0, clx1, cly1;
typedef struct { int used, w, h; uint32_t *px; } Surf;
static Surf surfs[64]; static int surf_stack[16], nsurf_stack; static double saved_xf[16][4]; static int saved_clip[16][4];

static void set_xform(double sx, double sy, double ox, double oy) { tsx = sx; tsy = sy; tox = ox; toy = oy; }
static void set_clip(int x0, int y0, int x1, int y1) {
  clx0 = x0 < 0 ? 0 : x0; cly0 = y0 < 0 ? 0 : y0; clx1 = x1 > tgt.w ? tgt.w : x1; cly1 = y1 > tgt.h ? tgt.h : y1;
}
static inline double WX(double x) { return x * tsx + tox; }
static inline double WY(double y) { return y * tsy + toy; }

static inline uint32_t gm2argb(uint32_t c) { return 0xFF000000u | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF); }
static inline void blend_px(uint32_t *d, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
  if (a == 0) return;
  if (a >= 255) { *d = 0xFF000000u | r << 16 | g << 8 | b; return; }
  uint32_t o = *d, oa = o >> 24, or_ = (o >> 16) & 255, og = (o >> 8) & 255, ob = o & 255;
  uint32_t na = a + oa * (255 - a) / 255;
  *d = na << 24 | ((r * a + or_ * (255 - a)) / 255) << 16 | ((g * a + og * (255 - a)) / 255) << 8 | ((b * a + ob * (255 - a)) / 255);
}

/* Build 18: blend_px's result for picture colour o, with the colour's products worked out once (k: blend_k):
   the same numbers - x / 255 == (x + 1 + (x >> 8)) >> 8 for every x <= 255 * 255 (checked for all of them), and red and
   blue go through one 64-bit multiply side by side (each lane stays below 2^16). Only for 0 < a < 255. */
typedef struct { uint64_t rb; uint32_t g, a, ia; } BlendK;
static inline BlendK blend_k(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
  BlendK k; k.rb = (uint64_t)(r * a) << 32 | (b * a); k.g = g * a; k.a = a; k.ia = 255 - a; return k; }
static inline uint32_t d255(uint32_t x) { return (x + 1 + (x >> 8)) >> 8; }
static inline uint32_t blend_o(uint32_t o, const BlendK *k) {
  uint64_t x = ((uint64_t)((o >> 16) & 255) << 32 | (o & 255)) * k->ia + k->rb;
  x = ((x + 0x100000001ull + ((x >> 8) & 0x00FFFFFF00FFFFFFull)) >> 8) & 0x000000FF000000FFull;
  return (k->a + d255((o >> 24) * k->ia)) << 24 | (uint32_t)(x >> 32) << 16 | d255(((o >> 8) & 255) * k->ia + k->g) << 8 | (uint32_t)x; }
/* ---- layers: while drawing into the main picture, every pixel also goes to the current plane (+ its owner) ---- */
static uint32_t planes[UT_PL_COUNT][UT_W * UT_H]; static int32_t owner[UT_W * UT_H];
static uint32_t under_px[UT_W * UT_H]; static int32_t under_owner[UT_W * UT_H];   /* Build 12: covered sprite pixels */
static int layers_on = 1, cur_plane = UT_PL_OBJ, cur_owner = -1;
static uint8_t winpop[UT_W * UT_H]; static int cur_pop, glyph_mode;   /* winpop: 1 = small sprite, 2 = letter */   /* window-layer pixels drawn by letters / small sprites (Build 5) */
int draw_win_pixels;
/* Build 13.2: one-colour full-screen layers drawn back to back (the bridge's 39 white flashes) are merged into one
   exact fill + fade before anything else draws (pf_flush) */
static int pf_on, pf_x0, pf_y0, pf_x1, pf_y1; static uint32_t pf_col; static double pf_a;
static void pf_flush(void);
static inline void PUT(uint32_t *row, int x, int y, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
  if (pf_on) pf_flush();
  blend_px(row + x, r, g, b, a);
  if (layers_on && tgt.px == fb_main) { size_t i = (size_t)y * UT_W + x;
    /* Build 12: a sprite covering another one keeps the covered pixel (one level): each figure stands up whole, on its
       own feet (Sans behind his booth, characters close together lost parts of themselves) */
    if (cur_plane == UT_PL_OBJ && a >= 255 && owner[i] >= 0 && owner[i] != cur_owner && (planes[UT_PL_OBJ][i] >> 24) == 255) {
      under_px[i] = planes[UT_PL_OBJ][i]; under_owner[i] = owner[i]; }
    blend_px(&planes[cur_plane][i], r, g, b, a); if (cur_plane == UT_PL_OBJ && a > 0) owner[i] = cur_owner; else if (cur_plane == UT_PL_WIN && a > 0) { draw_win_pixels++; winpop[i] = (uint8_t)cur_pop; } }
}
void ut_set_layers(int on) { layers_on = on; }
int ut_voxels_on = 1;
static int vox_n;
static void figures_split(void);
static int fig_lift_px;   /* Build 13.3: room_fire_spider's text box lift (game pixels) */
static void snowpuzz_floor_trees(void);
static int wall_n; static void walls_build(void);
void ut_set_voxels(int on) { ut_voxels_on = on; }
const uint32_t *ut_layer_argb(int plane) { return plane >= 0 && plane < UT_PL_COUNT ? planes[plane] : NULL; }

/* a filled rectangle over the whole view = the game fading the picture (to black / white): it is not a layer of its
   own (it made a grey veil at figure level that the voxel figures stood out of, U-2). It goes into the normal picture
   only, and the app fades every layer and voxel with it (ut_fade). */
static double fade_r, fade_g, fade_b, fade_a;
void ut_fade(float *rgba) { rgba[0] = (float)fade_r; rgba[1] = (float)fade_g; rgba[2] = (float)fade_b; rgba[3] = (float)fade_a; }
static void pf_flush(void);
static void fade_add(double r, double g, double b, double a) {
  if (pf_on) pf_flush();
  if (a > 1) a = 1; if (a <= 0) return;
  if (layout_prefetching) return;   /* 8.8: taking textures right after a door (the screen faded black) - the room as it is, never the fade */
  /* 7.3: the fade covers what was drawn BEFORE it, not what comes after (Omega Flowey's knife phase darkens his body and
     then draws the knives, the box, the text and the HP bar on top - all of them went black). So it is mixed into the
     layers' pixels right now, and the app's whole-picture fade (ut_fade) is no longer used. */
  { const uint32_t ia = (uint32_t)((1 - a) * 256), fr = (uint32_t)(r * 255 * a), fg = (uint32_t)(g * 255 * a), fb = (uint32_t)(b * 255 * a);
    for (int pl = 0; pl < UT_PL_COUNT; pl++) { uint32_t *P = planes[pl];
      /* Build 18: rows with nothing drawn on them are skipped after a quick look (two pixels at a time); the rest as before */
      for (int y = 0; y < UT_H; y++) { uint32_t *Q = P + (size_t)y * UT_W; uint64_t any = 0;
        for (int x = 0; x < UT_W; x += 2) { uint64_t w; memcpy(&w, Q + x, 8); any |= w; }
        if (!(any & 0xFF000000FF000000ull)) continue;
        for (int x = 0; x < UT_W; x++) { uint32_t p = Q[x]; if (!(p >> 24)) continue;
          uint32_t pr = ((((p >> 16) & 255) * ia) >> 8) + fr, pg = ((((p >> 8) & 255) * ia) >> 8) + fg, pb = (((p & 255) * ia) >> 8) + fb;
          if (pr > 255) pr = 255; if (pg > 255) pg = 255; if (pb > 255) pb = 255;
          Q[x] = (p & 0xFF000000u) | pr << 16 | pg << 8 | pb; } } } }
  return;
  fade_r = fade_a > 0 ? (fade_r * fade_a * (1 - a) + r * a) / (a + fade_a * (1 - a)) : r;     /* fades on top of fades */
  fade_g = fade_a > 0 ? (fade_g * fade_a * (1 - a) + g * a) / (a + fade_a * (1 - a)) : g;
  fade_b = fade_a > 0 ? (fade_b * fade_a * (1 - a) + b * a) / (a + fade_a * (1 - a)) : b;
  fade_a = a + fade_a * (1 - a);
}
static int fill_px_rect_raw(double px0, double py0, double px1, double py1, uint32_t col, double alpha);
/* ---- textured quad: source rect (sx,sy,sw,sh) of an RGBA8 page or an ARGB surface, mapped to local rect (lx,ly,lw,lh),
   then scale (xs,ys), rotate (deg, counter-clockwise), translate (x,y) in world units ---- */
typedef struct { const uint8_t *rgba; const uint32_t *argb; int w, h; } Tex;
/* debug (UT_QPROF): which code draws how many sprite pixels */
int qprof_on; static const char *qp_name[64]; static long qp_px[64], qp_n[64]; static int qp_tw[64], qp_th[64];
static void qprof_add(const char *n, long px, int tw, int th) { int i = 0; while (i < 64 && qp_name[i] && qp_name[i] != n) i++; if (i == 64) return;
  qp_name[i] = n; qp_px[i] += px; qp_n[i]++; qp_tw[i] = tw; qp_th[i] = th; }
void qprof_dump(void) { for (int i = 0; i < 64 && qp_name[i]; i++) if (qp_px[i] > 1000000) printf("  QPROF %s: %ld calls, %ld px, target %dx%d\n", qp_name[i], qp_n[i], qp_px[i], qp_tw[i], qp_th[i]);
  memset(qp_name, 0, sizeof qp_name); memset(qp_px, 0, sizeof qp_px); memset(qp_n, 0, sizeof qp_n); }
static void quad(const Tex *T, int sx, int sy, int sw, int sh, double lx, double ly, double lw, double lh,
                 double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
  if (sw <= 0 || sh <= 0 || lw == 0 || lh == 0 || xs == 0 || ys == 0 || alpha <= 0) return;
  double a = -rot * M_PI / 180, ca = cos(a), sa = sin(a);
  /* world = (x,y) + R * S * local ; pixel = world * ts + to */
  double m00 = ca * xs * tsx, m01 = -sa * ys * tsx, m10 = sa * xs * tsy, m11 = ca * ys * tsy;
  double bx = WX(x), by = WY(y);
  double cx[4] = { lx, lx + lw, lx + lw, lx }, cy[4] = { ly, ly, ly + lh, ly + lh };
  double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
  for (int k = 0; k < 4; k++) { double px = bx + m00 * cx[k] + m01 * cy[k], py = by + m10 * cx[k] + m11 * cy[k];
    if (px < minx) minx = px; if (px > maxx) maxx = px; if (py < miny) miny = py; if (py > maxy) maxy = py; }
  int x0 = (int)floor(minx + 0.5), x1 = (int)floor(maxx + 0.5), y0 = (int)floor(miny + 0.5), y1 = (int)floor(maxy + 0.5);
  if (x0 < clx0) x0 = clx0; if (y0 < cly0) y0 = cly0; if (x1 > clx1) x1 = clx1; if (y1 > cly1) y1 = cly1;
  if (x0 >= x1 || y0 >= y1) return;
  double det = m00 * m11 - m01 * m10; if (fabs(det) < 1e-12) return;
  if (layers_on && tgt.px == fb_main && cur_plane != UT_PL_BACK && T->rgba && sw * sh <= 4096 && (clx1 - clx0) * (cly1 - cly0) >= UT_W * UT_H / 2 &&
      minx <= clx0 + 2 && miny <= cly0 + 2 && maxx >= clx1 - 2 && maxy >= cly1 - 2 && fabs(sa) < 1e-6) {
    const uint8_t *p0 = T->rgba + ((size_t)sy * T->w + sx) * 4; int uni = 1;   /* one colour everywhere? */
    for (int v = 0; v < sh && uni; v++) for (int u = 0; u < sw; u++) { const uint8_t *q = T->rgba + ((size_t)(sy + v) * T->w + sx + u) * 4; if (memcmp(q, p0, 4)) { uni = 0; break; } }
    if (uni) {
      int keep = layers_on; layers_on = 0;
      uint32_t c2 = (uint32_t)(p0[0] * (col & 255) / 255) | (uint32_t)(p0[1] * ((col >> 8) & 255) / 255) << 8 | (uint32_t)(p0[2] * ((col >> 16) & 255) / 255) << 16;
      double a2 = alpha * p0[3] / 255.0;
      fill_px_rect_raw(minx, miny, maxx, maxy, c2, a2); layers_on = keep;
      fade_add((c2 & 255) / 255.0, ((c2 >> 8) & 255) / 255.0, ((c2 >> 16) & 255) / 255.0, a2);
      return;
    }
  }
  if (qprof_on) { qprof_add(vm_last_code ? vm_last_code : "(runner)", (long)(x1 - x0) * (y1 - y0), tgt.w, tgt.h);
    if (qprof_on == 2 && (x1 - x0) * (y1 - y0) > 100000) printf("  BIGQUAD %s src %dx%d local %.0fx%.0f scale %.2f,%.2f rot %.0f at %.0f,%.0f px %dx%d target %dx%d alpha %.2f\n", vm_last_code ? vm_last_code : "(runner)", sw, sh, lw, lh, xs, ys, rot, x, y, x1 - x0, y1 - y0, tgt.w, tgt.h, alpha); }
  double i00 = m11 / det, i01 = -m01 / det, i10 = -m10 / det, i11 = m00 / det;
  uint32_t cr = col & 0xFF, cg = (col >> 8) & 0xFF, cb = (col >> 16) & 0xFF; uint32_t aa = (uint32_t)(alpha >= 1 ? 256 : alpha * 256);
  double su = sw / lw, sv = sh / lh;
  cur_pop = (x1 - x0) <= 110 && (y1 - y0) <= 110 ? (glyph_mode ? 2 : 1) : 0;   /* letters + small sprites pop out, big ones don't */
  if (aa == 0) return;   /* fully see-through: nothing to draw */
  /* Build 13.2: not rotated (the usual case) - the texture column of each screen column and the row of each screen row
     are worked out once, not per pixel. Undyne's bridge breaking stacks 39 screen-sized white flashes (obj_whitefader):
     the per-pixel maths made those frames take 0.3 s each. Same pixels as the general loop below. */
  if (m01 == 0 && m10 == 0 && x1 - x0 <= 4096) {
    static int colX[4096];
    for (int px = x0; px < x1; px++) { double u = i00 * (px + 0.5 - bx) - lx; int tu = (u < 0 || u >= lw) ? -1 : (int)floor(u * su);
      colX[px - x0] = (tu < 0 || tu >= sw || sx + tu < 0 || sx + tu >= T->w) ? -1 : sx + tu; }
    /* the part of the texture that shows is one colour and it covers the whole drawing area (a stretched flash /
       fade): one fill, like the one-colour shortcut above */
    if (layers_on && tgt.px == fb_main && cur_plane != UT_PL_BACK && T->rgba && (clx1 - clx0) * (cly1 - cly0) >= UT_W * UT_H / 2 &&
        x0 <= clx0 && y0 <= cly0 && x1 >= clx1 && y1 >= cly1) {
      int Xa = 1 << 30, Xb = -1, ok = 1;
      for (int k = 0; k < x1 - x0; k++) { if (colX[k] < 0) { ok = 0; break; } if (colX[k] < Xa) Xa = colX[k]; if (colX[k] > Xb) Xb = colX[k]; }
      double va = i11 * (y0 + 0.5 - by) - ly, vb = i11 * (y1 - 0.5 - by) - ly;
      int ta = (int)floor((va < vb ? va : vb) * sv), tb = (int)floor((va < vb ? vb : va) * sv);
      if (ok && ta >= 0 && tb < sh && (Xb - Xa + 1) * (tb - ta + 1) <= 64) {
        const uint8_t *p0 = T->rgba + ((size_t)(sy + ta) * T->w + Xa) * 4; int uni = 1;
        for (int Y = sy + ta; Y <= sy + tb && uni; Y++) for (int X = Xa; X <= Xb; X++) if (memcmp(T->rgba + ((size_t)Y * T->w + X) * 4, p0, 4)) { uni = 0; break; }
        if (uni) {
          uint32_t c2 = (uint32_t)(p0[0] * cr / 255) | (uint32_t)(p0[1] * cg / 255) << 8 | (uint32_t)(p0[2] * cb / 255) << 16;
          double a2 = alpha * p0[3] / 255.0; if (a2 > 1) a2 = 1;
          if (pf_on && (pf_col != c2 || pf_x0 != clx0 || pf_y0 != cly0 || pf_x1 != clx1 || pf_y1 != cly1)) pf_flush();
          if (pf_on) pf_a = 1 - (1 - pf_a) * (1 - a2);   /* two see-through layers of one colour = one layer */
          else { pf_on = 1; pf_col = c2; pf_a = a2; pf_x0 = clx0; pf_y0 = cly0; pf_x1 = clx1; pf_y1 = cly1; }
          return; } } }
    /* Build 18: the same pixels as PUT() for each one, but faster (the Asriel fight's rainbow and Omega Flowey ran in
       slow motion on the Quest): the settings are read once (stores through the picture pointers made the compiler
       re-read them for every pixel), a texel's colour is worked out once for the screen pixels it covers (blend_k), and
       when the layer's pixel has the picture's colour (only its see-through amount differs) the colour part of the blend
       is the picture's result - the same arithmetic. */
    const int lay = layers_on && tgt.px == fb_main, cpl = cur_plane, cown = cur_owner, cpop = cur_pop;
    uint32_t *const PL = planes[cpl]; const int TW = T->w; long nw = 0;
    for (int py = y0; py < y1; py++) {
      double v = i11 * (py + 0.5 - by) - ly; if (v < 0 || v >= lh) continue;
      int tv = (int)floor(v * sv); if (tv < 0 || tv >= sh) continue; int Y = sy + tv; if (Y < 0 || Y >= T->h) continue;
      uint32_t *row = tgt.px + (size_t)py * tgt.w; const size_t ib = (size_t)py * UT_W;
      const uint8_t *trow = T->rgba ? T->rgba + (size_t)Y * TW * 4 : NULL; const uint32_t *arow = T->rgba ? NULL : T->argb + (size_t)Y * TW;
      int lastX = -2; uint32_t r = 0, g = 0, b = 0, al = 0, opc = 0; BlendK K = { 0, 0, 0, 0 };
      for (int px = x0; px < x1; px++) { int X = colX[px - x0]; if (X < 0) continue;
        if (X != lastX) { lastX = X;
          if (trow) { const uint8_t *p = trow + (size_t)X * 4; r = p[0]; g = p[1]; b = p[2]; al = p[3]; }
          else { uint32_t p = arow[X]; r = (p >> 16) & 255; g = (p >> 8) & 255; b = p & 255; al = p >> 24; }
          if (al) { r = r * cr / 255; g = g * cg / 255; b = b * cb / 255; al = al * aa >> 8; }
          if (al >= 255) opc = 0xFF000000u | r << 16 | g << 8 | b; else if (al) K = blend_k(r, g, b, al); }
        if (!al) continue;
        if (!nw++ && pf_on) pf_flush();   /* as PUT: only once something is drawn */
        const uint32_t o = row[px], ro = al >= 255 ? opc : blend_o(o, &K); row[px] = ro;
        if (lay) { size_t i = ib + px; const uint32_t q = PL[i];
          if (al >= 255) { if (cpl == UT_PL_OBJ && owner[i] >= 0 && owner[i] != cown && (q >> 24) == 255) { under_px[i] = q; under_owner[i] = owner[i]; }
            PL[i] = opc; }
          else if (!((q ^ o) & 0xFFFFFFu)) PL[i] = (al + d255((q >> 24) * K.ia)) << 24 | (ro & 0xFFFFFFu);
          else PL[i] = blend_o(q, &K);
          if (cpl == UT_PL_OBJ) owner[i] = cown; else if (cpl == UT_PL_WIN) { draw_win_pixels++; winpop[i] = (uint8_t)cpop; } } } }
    quad_written += (int)nw;
    return; }
  /* turned sprites (Omega Flowey's pipes and vines): Build 18 - the same pixels, faster: floor() of a number >= 0 is its
     whole part (no library call), and nothing is written where the colour is fully see-through (as before) */
  const int TW = T->w, TH = T->h; const uint8_t *const TR = T->rgba; const uint32_t *const TA = T->argb;
  const int gq_lay = layers_on && tgt.px == fb_main, gq_pl = cur_plane, gq_own = cur_owner, gq_pop = cur_pop; uint32_t *const gq_P = planes[gq_pl]; int gq_n = 0;
  for (int py = y0; py < y1; py++) {
    double dy = py + 0.5 - by; uint32_t *row = tgt.px + (size_t)py * tgt.w;
    for (int px = x0; px < x1; px++) {
      double dx = px + 0.5 - bx; double u = i00 * dx + i01 * dy, v = i10 * dx + i11 * dy;
      u -= lx; v -= ly; if (u < 0 || v < 0 || u >= lw || v >= lh) continue;
      const double us = u * su, vs = v * sv;
      int tu = (int)us, tv = (int)vs; if ((double)tu > us) tu--; if ((double)tv > vs) tv--;   /* = floor */
      if (tu < 0 || tv < 0 || tu >= sw || tv >= sh) continue;
      int X = sx + tu, Y = sy + tv; if (X < 0 || Y < 0 || X >= TW || Y >= TH) continue;
      uint32_t r, g, b, al;
      if (TR) { const uint8_t *p = TR + ((size_t)Y * TW + X) * 4; al = p[3]; if (!al) continue; r = p[0]; g = p[1]; b = p[2]; }
      else { uint32_t p = TA[(size_t)Y * TW + X]; al = p >> 24; if (!al) continue; r = (p >> 16) & 255; g = (p >> 8) & 255; b = p & 255; }
      r = r * cr / 255; g = g * cg / 255; b = b * cb / 255; al = al * aa >> 8;
      /* = PUT(row, px, py, r, g, b, al), with the settings read once (gq_*) */
      if (!gq_n++ && pf_on) pf_flush();
      blend_px(row + px, r, g, b, al);
      if (gq_lay) { size_t i = (size_t)py * UT_W + px;
        if (gq_pl == UT_PL_OBJ && al >= 255 && owner[i] >= 0 && owner[i] != gq_own && (gq_P[i] >> 24) == 255) { under_px[i] = gq_P[i]; under_owner[i] = owner[i]; }
        blend_px(gq_P + i, r, g, b, al);
        if (al > 0) { if (gq_pl == UT_PL_OBJ) owner[i] = gq_own; else if (gq_pl == UT_PL_WIN) { draw_win_pixels++; winpop[i] = (uint8_t)gq_pop; } } }
    }
  }
  quad_written += gq_n;
}
static int tex_of_tpag(int tp, Tex *T) {
  if (tp < 0 || tp >= D.ntp) return 0; int w, h; const uint8_t *p = tex_rgba(D.tp[tp].page, &w, &h); if (!p) return 0;
  T->rgba = p; T->argb = NULL; T->w = w; T->h = h; return 1;
}
void draw_tpag(int tp, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha, int ox, int oy) {
  Tex T; if (!tex_of_tpag(tp, &T)) return; Tpag *t = &D.tp[tp];
  quad(&T, t->sx, t->sy, t->sw, t->sh, t->tx - ox, t->ty - oy, t->tw, t->th, x, y, xs, ys, rot, col, alpha);
}
void draw_tpag_part(int tp, int l, int tt, int w, int h, double x, double y, double xs, double ys, uint32_t col, double alpha) {
  Tex T; if (!tex_of_tpag(tp, &T)) return; Tpag *t = &D.tp[tp];
  /* part rect in full-image coords -> intersect with the stored (cropped) area */
  int L = l > t->tx ? l : t->tx, Tp = tt > t->ty ? tt : t->ty, R = l + w < t->tx + t->tw ? l + w : t->tx + t->tw, B = tt + h < t->ty + t->th ? tt + h : t->ty + t->th;
  if (R <= L || B <= Tp) return;
  double fx = t->tw ? (double)t->sw / t->tw : 1, fy = t->th ? (double)t->sh / t->th : 1;
  quad(&T, t->sx + (int)((L - t->tx) * fx), t->sy + (int)((Tp - t->ty) * fy), (int)((R - L) * fx), (int)((B - Tp) * fy), L - l, Tp - tt, R - L, B - Tp, x, y, xs, ys, 0, col, alpha);
}
static int frame_tp(int spr, double sub) { if (spr < 0 || spr >= D.nspr) return -1; Sprite *s = &D.spr[spr]; if (s->nframes <= 0) return -1;
  int f = (int)floor(sub); f %= s->nframes; if (f < 0) f += s->nframes; return s->frames[f]; }
static Inst *cur_inst;   /* the instance being drawn (NULL for tiles / backgrounds) */
void draw_sprite_gm(int spr, double sub, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
  int tp = frame_tp(spr, sub); if (tp < 0) return;
  /* 7.4: a window object drawing ITSELF (its own sprite at its own place, like draw_self) is a character, not part of a
     window: Asriel's goodbye scene (obj_asriel_overworldanim also writes text, so it counts as a window object) stood
     under the text box as window blocks, glowing blue. Its text and boxes stay on the windows layer. */
  int keep = cur_plane;
  if (cur_plane == UT_PL_WIN && cur_inst && D.obj[cur_inst->obj].winobj && spr == cur_inst->sprite && x == cur_inst->x && y == cur_inst->y) cur_plane = UT_PL_OBJ;
  /* 8.13: a see-through picture the size of the screen or bigger is light / shadow laid over the room (the throne room's
     spr_garden_overlayshadow 319x602 at 50%): it shades the floor, it never stands up as a figure */
  if (cur_plane == UT_PL_OBJ && alpha < 0.99 && fabs(D.spr[spr].w * xs) >= 300 && fabs(D.spr[spr].h * ys) >= 220) cur_plane = UT_PL_FLOOR;
  draw_tpag(tp, x, y, xs, ys, rot, col, alpha, D.spr[spr].ox, D.spr[spr].oy);
  cur_plane = keep;
}
void draw_sprite_part_gm(int spr, double sub, int l, int t, int w, int h, double x, double y, double xs, double ys, uint32_t col, double alpha) {
  int tp = frame_tp(spr, sub); if (tp < 0) return; draw_tpag_part(tp, l, t, w, h, x, y, xs, ys, col, alpha);
}

/* ---- primitives ---- */
static void fill_px_rect(double px0, double py0, double px1, double py1, uint32_t col, double alpha);
static int fill_px_rect_raw(double px0, double py0, double px1, double py1, uint32_t col, double alpha) { fill_px_rect(px0, py0, px1, py1, col, alpha); return 0; }
static void fill_px_rect(double px0, double py0, double px1, double py1, uint32_t col, double alpha) {
  cur_pop = 0;   /* box fills and borders never pop out */
  int x0 = (int)floor(px0 + 0.5), y0 = (int)floor(py0 + 0.5), x1 = (int)floor(px1 + 0.5), y1 = (int)floor(py1 + 0.5);
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; } if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (x0 < clx0) x0 = clx0; if (y0 < cly0) y0 = cly0; if (x1 > clx1) x1 = clx1; if (y1 > cly1) y1 = cly1;
  uint32_t a = (uint32_t)(alpha >= 1 ? 255 : alpha <= 0 ? 0 : alpha * 255); if (!a) return;
  uint32_t r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) PUT(tgt.px + (size_t)y * tgt.w, x, y, r, g, b, a);
}
static void pf_flush(void) {
  if (!pf_on) return; pf_on = 0;
  int keep = layers_on, k0 = clx0, k1 = cly0, k2 = clx1, k3 = cly1; layers_on = 0; clx0 = pf_x0; cly0 = pf_y0; clx1 = pf_x1; cly1 = pf_y1;
  fill_px_rect_raw(pf_x0, pf_y0, pf_x1, pf_y1, pf_col, pf_a); layers_on = keep; clx0 = k0; cly0 = k1; clx1 = k2; cly1 = k3;
  if (layers_on) fade_add((pf_col & 255) / 255.0, ((pf_col >> 8) & 255) / 255.0, ((pf_col >> 16) & 255) / 255.0, pf_a);
}
void draw_rect(double x1, double y1, double x2, double y2, uint32_t col, double alpha, int outline) {
  if (x1 > x2) { double t = x1; x1 = x2; x2 = t; } if (y1 > y2) { double t = y1; y1 = y2; y2 = t; }
  double X1 = WX(x1), Y1 = WY(y1), X2 = WX(x2 + 1), Y2 = WY(y2 + 1);
  if (!outline && layers_on && tgt.px == fb_main && cur_plane != UT_PL_BACK && alpha > 0 &&
      X1 <= clx0 + 2 && Y1 <= cly0 + 2 && X2 >= clx1 - 2 && Y2 >= cly1 - 2 && (clx1 - clx0) * (cly1 - cly0) >= UT_W * UT_H / 2) {
    int keep = layers_on; layers_on = 0; fill_px_rect(X1, Y1, X2, Y2, col, alpha); layers_on = keep;   /* normal picture only */
    fade_add((col & 255) / 255.0, ((col >> 8) & 255) / 255.0, ((col >> 16) & 255) / 255.0, alpha);
    return;
  }
  if (!outline) { fill_px_rect(X1, Y1, X2, Y2, col, alpha); return; }
  double lw = tsx > 1 ? tsx : 1, lh = tsy > 1 ? tsy : 1;
  fill_px_rect(X1, Y1, X2, Y1 + lh, col, alpha); fill_px_rect(X1, Y2 - lh, X2, Y2, col, alpha);
  fill_px_rect(X1, Y1 + lh, X1 + lw, Y2 - lh, col, alpha); fill_px_rect(X2 - lw, Y1 + lh, X2, Y2 - lh, col, alpha);
}
/* filled convex polygon in pixel space (vertices already transformed), flat colour */
static void poly_px(const double *xs, const double *ys, int n, uint32_t col, double alpha) {
  cur_pop = 0;
  double miny = 1e18, maxy = -1e18; for (int i = 0; i < n; i++) { if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i]; }
  int y0 = (int)ceil(miny - 0.5), y1 = (int)floor(maxy - 0.5); if (y0 < cly0) y0 = cly0; if (y1 >= cly1) y1 = cly1 - 1;
  uint32_t a = (uint32_t)(alpha >= 1 ? 255 : alpha <= 0 ? 0 : alpha * 255); if (!a) return;
  uint32_t r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
  for (int y = y0; y <= y1; y++) {
    double sy = y + 0.5, lo = 1e18, hi = -1e18;
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; double ya = ys[i], yb = ys[j];
      if ((sy >= ya && sy < yb) || (sy >= yb && sy < ya)) { double x = xs[i] + (sy - ya) / (yb - ya) * (xs[j] - xs[i]); if (x < lo) lo = x; if (x > hi) hi = x; } }
    if (lo > hi) continue;
    int x0 = (int)ceil(lo - 0.5), x1 = (int)floor(hi - 0.5); if (x0 < clx0) x0 = clx0; if (x1 >= clx1) x1 = clx1 - 1;
    for (int x = x0; x <= x1; x++) PUT(tgt.px + (size_t)y * tgt.w, x, y, r, g, b, a);
  }
}
void draw_line_w(double x1, double y1, double x2, double y2, double w, uint32_t c1, uint32_t c2, double alpha) {
  (void)c2; double X1 = WX(x1), Y1 = WY(y1), X2 = WX(x2), Y2 = WY(y2);
  double pw = w * (tsx > 0 ? tsx : 1); if (w <= 1) pw = pw < 1 ? 1 : pw;
  double dx = X2 - X1, dy = Y2 - Y1, L = hypot(dx, dy);
  if (L < 1e-9) { fill_px_rect(X1 - pw / 2, Y1 - pw / 2, X1 + pw / 2, Y1 + pw / 2, c1, alpha); return; }
  double nx = -dy / L * pw / 2, ny = dx / L * pw / 2;
  double xs[4] = { X1 + nx, X2 + nx, X2 - nx, X1 - nx }, ys[4] = { Y1 + ny, Y2 + ny, Y2 - ny, Y1 - ny };
  poly_px(xs, ys, 4, c1, alpha);
}
void draw_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c, double alpha, int outline) {
  if (outline) { draw_line_w(x1, y1, x2, y2, 1, c, c, alpha); draw_line_w(x2, y2, x3, y3, 1, c, c, alpha); draw_line_w(x3, y3, x1, y1, 1, c, c, alpha); return; }
  double xs[3] = { WX(x1), WX(x2), WX(x3) }, ys[3] = { WY(y1), WY(y2), WY(y3) }; poly_px(xs, ys, 3, c, alpha);
}
void draw_ellipse_gm(double x1, double y1, double x2, double y2, uint32_t c1, uint32_t c2, double alpha, int outline) {
  (void)c2; int n = S.circle_prec < 4 ? 4 : S.circle_prec > 64 ? 64 : S.circle_prec; double cx = (x1 + x2) / 2, cy = (y1 + y2) / 2, rx = fabs(x2 - x1) / 2, ry = fabs(y2 - y1) / 2;
  double xs[64], ys[64];
  for (int i = 0; i < n; i++) { double a = 2 * M_PI * i / n; xs[i] = cx + rx * cos(a); ys[i] = cy + ry * sin(a); }
  if (outline) { for (int i = 0; i < n; i++) { int j = (i + 1) % n; draw_line_w(xs[i], ys[i], xs[j], ys[j], 1, c1, c1, alpha); } return; }
  for (int i = 0; i < n; i++) { xs[i] = WX(xs[i]); ys[i] = WY(ys[i]); } poly_px(xs, ys, n, c1, alpha);
}
void draw_circle_gm(double x, double y, double r, uint32_t col, double alpha, int outline) { draw_ellipse_gm(x - r, y - r, x + r, y + r, col, col, alpha, outline); }
void draw_clear(uint32_t col, double alpha) {
  if (pf_on) pf_flush();
  uint32_t a = (uint32_t)(alpha >= 1 ? 255 : alpha <= 0 ? 0 : alpha * 255);
  uint32_t v = a << 24 | ((col & 0xFF) << 16) | (col & 0xFF00) | ((col >> 16) & 0xFF);
  for (int i = 0; i < tgt.w * tgt.h; i++) tgt.px[i] = v;
}
uint32_t draw_getpixel(int x, int y) {
  if (pf_on) pf_flush();
  int px = (int)WX(x), py = (int)WY(y); if (px < 0 || py < 0 || px >= tgt.w || py >= tgt.h) return 0;
  uint32_t p = tgt.px[(size_t)py * tgt.w + px]; return ((p >> 16) & 255) | (p & 0xFF00) | ((p & 255) << 16);
}

/* ---- text ---- */
static Font *cur_font(void) { int f = S.draw_font; if (f < 0 || f >= D.nfont) f = 0; return D.nfont ? &D.font[f] : NULL; }
static int glyph_of(Font *f, unsigned c) { return c < 256 ? f->map[c] : -1; }
/* GM 1.4: '#' is a line break, '\#' a real '#'; we also honour '\n' */
static int split_lines(const char *s, char lines[][512], int maxl) {
  int n = 0, k = 0; lines[0][0] = 0;
  for (const char *p = s; *p; p++) {
    if (*p == '\\' && p[1] == '#') { if (k < 511) lines[n][k++] = '#'; p++; continue; }
    if (*p == '#' || *p == '\n' || *p == '\r') { if (*p == '\r' && p[1] == '\n') p++; lines[n][k] = 0; if (n + 1 >= maxl) break; n++; k = 0; continue; }
    if (k < 511) lines[n][k++] = *p;
  }
  lines[n][k] = 0; return n + 1;
}
static double line_width(Font *f, const char *s) { double w = 0; for (const unsigned char *p = (const unsigned char *)s; *p; p++) { int g = glyph_of(f, *p); if (g >= 0) w += f->g[g].shift; } return w; }
double text_width(const char *s) { Font *f = cur_font(); if (!f) return 0; static char L[64][512]; int n = split_lines(s, L, 64); double m = 0; for (int i = 0; i < n; i++) { double w = line_width(f, L[i]); if (w > m) m = w; } return m; }
double text_height(const char *s) { Font *f = cur_font(); if (!f) return 0; static char L[64][512]; int n = split_lines(s, L, 64); return n * f->lineh; }
void draw_text_gm(double x, double y, const char *s, double xs, double ys, double ang, uint32_t col, double alpha, int sep, int maxw) {
  ts_cur.calls++;
  Font *f = cur_font(); if (!f) { ts_cur.no_font++; return; } Tex T; if (!tex_of_tpag(f->tpag, &T)) { ts_cur.no_tex++; return; } Tpag *tp = &D.tp[f->tpag];
  if (tgt.px != fb_main) ts_cur.offtarget++;
  static char L[256][512]; int n = split_lines(s, L, 128);
  if (maxw > 0) {   /* word wrap */
    static char W[256][512]; int m = 0;
    for (int i = 0; i < n && m < 255; i++) {
      char *line = L[i]; char cur[1100] = ""; int cl = 0;
      for (char *p = line; ; ) {
        char word[512]; int wl = 0; while (*p && *p != ' ' && wl < 511) word[wl++] = *p++; word[wl] = 0;
        char test[2200]; snprintf(test, sizeof test, "%s%s%s", cur, cl ? " " : "", word);
        if (cl && line_width(f, test) > maxw) { snprintf(W[m++], 512, "%s", cur); snprintf(cur, sizeof cur, "%s", word); cl = wl; }
        else { snprintf(cur, sizeof cur, "%.1000s", test); cl = (int)strlen(cur); }
        if (!*p) break; p++;
        if (m >= 255) break;
      }
      snprintf(W[m++], 512, "%s", cur);
    }
    memcpy(L, W, sizeof(L[0]) * m); n = m;
  }
  double lh = sep >= 0 ? sep : f->lineh; double tot = n * lh;
  double vy = S.valign == 1 ? -tot / 2 : S.valign == 2 ? -tot : 0;
  for (int i = 0; i < n; i++) {
    double w = line_width(f, L[i]); double hx = S.halign == 1 ? -w / 2 : S.halign == 2 ? -w : 0; double cx = hx;
    for (const unsigned char *p = (const unsigned char *)L[i]; *p; p++) {
      int g = glyph_of(f, *p); if (g < 0) { if (*p != ' ') ts_cur.no_glyph++; continue; } Glyph *G = &f->g[g];
      if (G->w && G->h) { int before = quad_written; glyph_mode = 1; quad(&T, tp->sx + G->x, tp->sy + G->y, G->w, G->h, cx + G->off, vy + i * lh, G->w, G->h, x, y, xs, ys, ang, col, alpha);
        glyph_mode = 0; ts_cur.glyphs++; ts_cur.glyph_px[tgt.px == fb_main ? cur_plane : UT_PL_COUNT] += quad_written - before; }
      cx += G->shift;
    }
  }
}

/* ---- surfaces ---- */
int surf_create(int w, int h) { if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
  for (int i = 0; i < 64; i++) if (!surfs[i].used) { surfs[i].used = 1; surfs[i].w = w; surfs[i].h = h; surfs[i].px = calloc((size_t)w * h, 4); return i; } return -1; }
void surf_free(int s) { if (s >= 0 && s < 64 && surfs[s].used) { free(surfs[s].px); memset(&surfs[s], 0, sizeof surfs[s]); } }
int surf_exists(int s) { return s == UT_APP_SURFACE || (s >= 0 && s < 64 && surfs[s].used); }
int surf_w(int s) { return s == UT_APP_SURFACE ? UT_W : surf_exists(s) ? surfs[s].w : -1; }
int surf_h(int s) { return s == UT_APP_SURFACE ? UT_H : surf_exists(s) ? surfs[s].h : -1; }
static Target tstack[16];
int surf_set_target(int s) {
  if (pf_on) pf_flush();
  if (!surf_exists(s) || nsurf_stack >= 16) return 0;
  tstack[nsurf_stack] = tgt; saved_xf[nsurf_stack][0] = tsx; saved_xf[nsurf_stack][1] = tsy; saved_xf[nsurf_stack][2] = tox; saved_xf[nsurf_stack][3] = toy;
  saved_clip[nsurf_stack][0] = clx0; saved_clip[nsurf_stack][1] = cly0; saved_clip[nsurf_stack][2] = clx1; saved_clip[nsurf_stack][3] = cly1;
  surf_stack[nsurf_stack++] = s;
  tgt.px = surfs[s].px; tgt.w = surfs[s].w; tgt.h = surfs[s].h; set_xform(1, 1, 0, 0); set_clip(0, 0, tgt.w, tgt.h); return 1;
}
void surf_reset_target(void) {
  if (pf_on) pf_flush();
  if (!nsurf_stack) return; nsurf_stack--; tgt = tstack[nsurf_stack];
  set_xform(saved_xf[nsurf_stack][0], saved_xf[nsurf_stack][1], saved_xf[nsurf_stack][2], saved_xf[nsurf_stack][3]);
  clx0 = saved_clip[nsurf_stack][0]; cly0 = saved_clip[nsurf_stack][1]; clx1 = saved_clip[nsurf_stack][2]; cly1 = saved_clip[nsurf_stack][3];
}
void draw_surface_gm(int s, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
  if (!surf_exists(s)) return; Tex T = { NULL, surfs[s].px, surfs[s].w, surfs[s].h };
  quad(&T, 0, 0, surfs[s].w, surfs[s].h, 0, 0, surfs[s].w, surfs[s].h, x, y, xs, ys, rot, col, alpha);
}
static int free_spr[64], nfree_spr;
static int sprite_from_pixels(const uint32_t *src, int sw, int sh, int x, int y, int w, int h, int removeback, int xo, int yo) {
  if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
  uint8_t *px = malloc((size_t)w * h * 4);
  uint32_t back = 0; int X0 = x, Y0 = y + h - 1;   /* removeback: the bottom-left pixel's colour becomes see-through */
  if (removeback && X0 >= 0 && Y0 >= 0 && X0 < sw && Y0 < sh) back = src[(size_t)Y0 * sw + X0] | 0xFF000000u; else removeback = 0;
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { int X = x + i, Y = y + j; uint32_t p = (X >= 0 && Y >= 0 && X < sw && Y < sh) ? src[(size_t)Y * sw + X] : 0;
    if (removeback && (p | 0xFF000000u) == back) p = 0;
    uint8_t *q = px + ((size_t)j * w + i) * 4; q[0] = (p >> 16) & 255; q[1] = (p >> 8) & 255; q[2] = p & 255; q[3] = p >> 24; }
  for (int k = 0; k < nfree_spr; k++) {   /* reuse a deleted copy's slots (sprite, page, texture-page entry) */
    int sp = free_spr[k]; free_spr[k] = free_spr[--nfree_spr]; Sprite *S2 = &D.spr[sp]; int tp = S2->frames[0]; Tpag *t = &D.tp[tp]; int page = t->page;
    D.texrgba[page] = px; D.texw[page] = w; D.texh[page] = h;
    t->sw = t->tw = t->bw = (uint16_t)w; t->sh = t->th = t->bh = (uint16_t)h; t->tx = t->ty = t->sx = t->sy = 0;
    S2->w = w; S2->h = h; S2->mr = w - 1; S2->mb = h - 1; S2->ox = xo; S2->oy = yo; S2->nframes = 1;
    return sp; }
  int page = D.ntex++; D.texpng = realloc(D.texpng, sizeof(void *) * D.ntex); D.texlen = realloc(D.texlen, sizeof(size_t) * D.ntex);
  D.texrgba = realloc(D.texrgba, sizeof(void *) * D.ntex); D.texw = realloc(D.texw, sizeof(int) * D.ntex); D.texh = realloc(D.texh, sizeof(int) * D.ntex);
  D.texpng[page] = NULL; D.texlen[page] = 0; D.texrgba[page] = px; D.texw[page] = w; D.texh[page] = h;
  int tp = D.ntp++; D.tp = realloc(D.tp, sizeof(Tpag) * D.ntp); Tpag *t = &D.tp[tp]; memset(t, 0, sizeof *t);
  t->sw = t->tw = t->bw = (uint16_t)w; t->sh = t->th = t->bh = (uint16_t)h; t->page = (uint16_t)page;
  int sp = D.nspr++; D.spr = realloc(D.spr, sizeof(Sprite) * D.nspr); Sprite *S2 = &D.spr[sp]; memset(S2, 0, sizeof *S2);
  S2->name = "surface_sprite"; S2->w = w; S2->h = h; S2->mr = w - 1; S2->mb = h - 1; S2->ox = xo; S2->oy = yo; S2->nframes = 1;
  S2->frames = malloc(sizeof(int)); S2->frames[0] = tp; S2->masks = NULL; S2->nmasks = 0;
  return sp;
}
int sprite_from_surface(int s, int x, int y, int w, int h, int xo, int yo) {
  if (!surf_exists(s)) return -1;
  if (pf_on) pf_flush();
  if (s == UT_APP_SURFACE) return sprite_from_pixels(fb_main, UT_W, UT_H, x, y, w, h, 0, xo, yo);
  return sprite_from_pixels(surfs[s].px, surfs[s].w, surfs[s].h, x, y, w, h, 0, xo, yo);
}
/* Build 13.3: sprite_delete for copies made at run time (they were never freed; Muffet makes one every frame) */
void sprite_delete_dyn(int sp) {
  if (sp < 0 || sp >= D.nspr || !D.spr[sp].name || strcmp(D.spr[sp].name, "surface_sprite") || D.spr[sp].nframes != 1 || nfree_spr >= 64) return;
  for (int k = 0; k < nfree_spr; k++) if (free_spr[k] == sp) return;
  int page = D.tp[D.spr[sp].frames[0]].page; free(D.texrgba[page]); D.texrgba[page] = calloc(1, 4); D.texw[page] = D.texh[page] = 1;
  free_spr[nfree_spr++] = sp;
}
/* Build 13.3: sprite_create_from_screen (Muffet's pet attack copies the battle box off the screen and moves it). Reads
   what is drawn so far this frame: the current target if a surface is set, otherwise the screen picture. */
int sprite_from_screen(int x, int y, int w, int h, int removeback, int xo, int yo) {
  if (pf_on) pf_flush();
  return sprite_from_pixels(tgt.px, tgt.w, tgt.h, x, y, w, h, removeback, xo, yo);
}

/* Build 13.2: view_angle (Undyne's tilted zoom-ins in undynefinal). The area the turned view shows is drawn into the port
   (a little smaller), then the port is turned: picture, layers and owners. */
static void draw_world(double vx, double vy, double vw, double vh);
double view_ang[8];
static void view_rotated(RoomView *V, double ang) {
  const double a = ang * M_PI / 180, ca = cos(a), sa = sin(a);
  const double W2 = V->wv * fabs(ca) + V->hv * fabs(sa), H2 = V->wv * fabs(sa) + V->hv * fabs(ca);   /* the turned view's box */
  const double cx = V->xv + V->wv / 2.0, cy = V->yv + V->hv / 2.0, ex = cx - W2 / 2, ey = cy - H2 / 2;
  const double sx2 = V->wp / W2, sy2 = V->hp / H2;
  set_clip(V->xp, V->yp, V->xp + V->wp, V->yp + V->hp); set_xform(sx2, sy2, V->xp - ex * sx2, V->yp - ey * sy2);
  draw_world(ex, ey, W2, H2);
  if (pf_on) pf_flush();
  const int x0 = V->xp < 0 ? 0 : V->xp, y0 = V->yp < 0 ? 0 : V->yp, x1 = V->xp + V->wp > UT_W ? UT_W : V->xp + V->wp, y1 = V->yp + V->hp > UT_H ? UT_H : V->yp + V->hp;
  if (x0 >= x1 || y0 >= y1) return;
  static uint32_t tmp[UT_W * UT_H]; static int32_t tow[UT_W * UT_H];
  const double vsx = (double)V->wp / V->wv, vsy = (double)V->hp / V->hv;
  for (int layer = -1; layer < (layers_on ? UT_PL_COUNT : 0); layer++) {
    uint32_t *P = layer < 0 ? fb_main : planes[layer];
    for (int y = y0; y < y1; y++) memcpy(tmp + y * UT_W + x0, P + y * UT_W + x0, (size_t)(x1 - x0) * 4);
    if (layer == UT_PL_OBJ) for (int y = y0; y < y1; y++) memcpy(tow + y * UT_W + x0, owner + y * UT_W + x0, (size_t)(x1 - x0) * 4);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
      double wx = (x + 0.5 - V->xp) / vsx - V->wv / 2.0, wy = (y + 0.5 - V->yp) / vsy - V->hv / 2.0;   /* world, from the view centre */
      double rx = cx + wx * ca + wy * sa, ry = cy - wx * sa + wy * ca;                                   /* turned by the angle */
      int qx = (int)floor((rx - ex) * sx2 + V->xp), qy = (int)floor((ry - ey) * sy2 + V->yp);
      int i = y * UT_W + x;
      if (qx < x0 || qy < y0 || qx >= x1 || qy >= y1) { P[i] = layer < 0 ? 0xFF000000u : 0; if (layer == UT_PL_OBJ) owner[i] = -1; continue; }
      P[i] = tmp[qy * UT_W + qx]; if (layer == UT_PL_OBJ) owner[i] = tow[qy * UT_W + qx]; } }
  for (int i = 0; i < UT_W * UT_H; i++) under_owner[i] = -1;
}
/* ---- the frame ---- */
static int cmp_inst(const void *a, const void *b) { const Inst *x = *(Inst * const *)a, *y = *(Inst * const *)b;
  if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1; return x->order < y->order ? -1 : x->order > y->order; }
static int cmp_tile(const void *a, const void *b) { const RoomTile *x = *(RoomTile * const *)a, *y = *(RoomTile * const *)b;
  if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1; return x < y ? -1 : x > y; }
#define FLOOR_DEPTH 100000      /* tiles / objects at or below this depth lie on the floor (characters sit near 50000) */
static int inst_plane(Inst *in) {
  /* 8.13: anything drawn at floor depth or deeper is under the floor, even camera-fixed effects that look like windows
     (Hotland's lava glow, obj_true_lavawaver at 1,600,000: it went to the windows layer = a sheet in the sky) */
  if (in->depth >= FLOOR_DEPTH) return UT_PL_FLOOR;
  /* Build 18 (Itamar, the Asriel fight): the moving rainbow background (obj_roundedge, depth 1000, behind everything in
     the game) reads the view and draws, so it counted as a window and its layer stood in front of the battle box, the
     buttons, the HP bar and the text box. It goes on the floor layer, behind them, as the game draws it. */
  { static int rainbow = -2; if (rainbow == -2) rainbow = find_object("obj_roundedge"); if (in->obj == rainbow) return UT_PL_FLOOR; }
  if (in->win) return UT_PL_WIN;
  /* 17.1 (Itamar): the six souls coming to help in Omega Flowey's fight go on the windows layer with his TV (which is
     there), drawn after it as in the game - on the objects layer the TV covered the ones inside it */
  { static int souls6 = -2; if (souls6 == -2) souls6 = find_object("obj_6soul_helpcutscene"); if (in->obj == souls6) return UT_PL_WIN; }
  if (D.obj[in->obj].hud) return UT_PL_TOP;          /* camera-fixed effects (fog, glow...) */
  if (in->depth >= FLOOR_DEPTH) return UT_PL_FLOOR;
  return UT_PL_OBJ;
}
static void draw_bg_layer(int k, double vx, double vy, double vw, double vh) {
  RoomBg *B = &S.bg[k]; if (!B->enabled || B->bg < 0 || B->bg >= D.nbg) return; int tp = D.bg[B->bg].tpag; if (tp < 0) return;
  Tpag *t = &D.tp[tp]; double w = t->bw, h = t->bh; if (w <= 0 || h <= 0) return;
  double xs = 1, ys = 1; if (B->stretch) { xs = S.room_w / w; ys = S.room_h / h; w *= xs; h *= ys; }
  double bx = S.bgx[k], by = S.bgy[k];
  double x0 = bx, y0 = by, x1 = bx + w, y1 = by + h;
  if (B->htiled) { x0 = bx - ceil((bx - vx) / w) * w; x1 = vx + vw + w; }
  if (B->vtiled) { y0 = by - ceil((by - vy) / h) * h; y1 = vy + vh + h; }
  for (double y = y0; y < y1; y += h) { for (double x = x0; x < x1; x += w) { draw_tpag(tp, x, y, xs, ys, 0, 0xFFFFFF, 1, 0, 0); if (!B->htiled) break; } if (!B->vtiled) break; }
}
static void scroll_bgs(void) { for (int k = 0; k < 8; k++) { S.bgx[k] += S.bg[k].hspeed; S.bgy[k] += S.bg[k].vspeed; } }
static Inst **dl; static int dlcap; static RoomTile **tl; static int tlcap;
static void draw_world(double vx, double vy, double vw, double vh) {
  cur_plane = UT_PL_BACK; cur_owner = -1;
  if (S.drawbg) { uint32_t c = S.bgcolor; fill_px_rect(clx0, cly0, clx1, cly1, c & 0xFFFFFF, 1); }
  cur_plane = UT_PL_FLOOR;
  for (int k = 0; k < 8; k++) if (!S.bg[k].fg) draw_bg_layer(k, vx, vy, vw, vh);
  int n = 0; if (dlcap < S.ninst) { dlcap = S.ninst * 2; dl = realloc(dl, sizeof(Inst *) * dlcap); }
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated && in->visible) dl[n++] = in; }
  qsort(dl, n, sizeof(Inst *), cmp_inst);
  int nt = 0; if (tlcap < S.ntiles) { tlcap = S.ntiles * 2 + 16; tl = realloc(tl, sizeof(RoomTile *) * tlcap); }
  for (int i = 0; i < S.ntiles; i++) { RoomTile *t = &S.tiles[i]; if (t->id & (int)0x80000000) continue;
    double tw = t->w * t->scx, th = t->h * t->scy; if (t->x + tw < vx || t->y + th < vy || t->x > vx + vw || t->y > vy + vh) continue; tl[nt++] = t; }
  qsort(tl, nt, sizeof(RoomTile *), cmp_tile);
  int ti = 0;
  for (int pass = 0; pass < 1; pass++) {
    for (int i = 0; i <= n; i++) {
      double d = i < n ? dl[i]->depth : -1e300;
      while (ti < nt && tl[ti]->depth >= d) { RoomTile *t = tl[ti++]; if (t->bg < 0 || t->bg >= D.nbg) continue;
        cur_plane = t->depth >= FLOOR_DEPTH ? UT_PL_FLOOR : UT_PL_TOP; cur_owner = -1;
        draw_tpag_part(D.bg[t->bg].tpag, t->sx_, t->sy_, t->w, t->h, t->x, t->y, t->scx, t->scy, t->col & 0xFFFFFF, ((t->col >> 24) & 255) ? ((t->col >> 24) & 255) / 255.0 : 1); }
      if (i == n) break;
      Inst *in = dl[i]; if (!in->alive) continue;
      cur_plane = inst_plane(in); cur_owner = in->id; cur_inst = in;
      if (!event_run_obj(in, in->obj, 8, 0)) {
        if (in->sprite >= 0) draw_sprite_gm(in->sprite, in->image_index, in->x, in->y, in->xscale, in->yscale, in->angle, (uint32_t)in->blend, in->alpha);
      }
      cur_inst = NULL;
    }
  }
  cur_plane = UT_PL_TOP; cur_owner = -1;
  for (int k = 0; k < 8; k++) if (S.bg[k].fg) draw_bg_layer(k, vx, vy, vw, vh);
}
void draw_frame(void) {
  FB = fb_main; tgt.px = fb_main; tgt.w = UT_W; tgt.h = UT_H; nsurf_stack = 0;
  for (int i = 0; i < UT_W * UT_H; i++) fb_main[i] = 0xFF000000u;
  draw_win_pixels = 0; ts_cur = (TextStat){0}; fade_r = fade_g = fade_b = fade_a = 0;
  if (layers_on) { memset(planes, 0, sizeof planes); memset(winpop, 0, sizeof winpop); for (int i = 0; i < UT_W * UT_H; i++) owner[i] = under_owner[i] = -1; }
  cur_plane = UT_PL_TOP; cur_owner = -1;
  set_clip(0, 0, UT_W, UT_H); set_xform(1, 1, 0, 0);
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated) event_run_obj(in, in->obj, 8, 76); }  /* pre draw */
  int any = 0;
  if (S.views_enabled) {
    for (int v = 0; v < 8; v++) { RoomView *V = &S.view[v]; if (!V->enabled || V->wv <= 0 || V->hv <= 0) continue; any = 1;
      S.view_current = v;
      double sx = (double)V->wp / V->wv, sy = (double)V->hp / V->hv;
      if (fabs(view_ang[v]) > 0.01) { view_rotated(V, view_ang[v]); continue; }
      /* the port is drawn into the 640x480 surface (the window); GameMaker scales the ports to it */
      set_clip(V->xp, V->yp, V->xp + V->wp, V->yp + V->hp); set_xform(sx, sy, V->xp - V->xv * sx, V->yp - V->yv * sy);
      draw_world(V->xv, V->yv, V->wv, V->hv); }
  }
  if (!any) { S.view_current = 0; double sx = S.room_w ? (double)UT_W / S.room_w : 1, sy = S.room_h ? (double)UT_H / S.room_h : 1;
    set_clip(0, 0, UT_W, UT_H); set_xform(sx, sy, 0, 0); draw_world(0, 0, S.room_w, S.room_h); }
  set_clip(0, 0, UT_W, UT_H); set_xform(1, 1, 0, 0);
  cur_plane = UT_PL_TOP; cur_owner = -1;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated) event_run_obj(in, in->obj, 8, 77); }  /* post draw */
  cur_plane = UT_PL_WIN;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated && in->visible) event_run_obj(in, in->obj, 8, 64); }  /* draw GUI */
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated && in->visible) event_run_obj(in, in->obj, 8, 75); }
  while (nsurf_stack) surf_reset_target();
  if (pf_on) pf_flush();
  /* 8.9: on the board, the background (BACK) only where the game shows it - where the ground doesn't cover it. Snowdin's
     town has a bright yellow background colour that the ground covers completely; as its own layer it showed at the
     board's edges and through any gap (Itamar: "why is Snowdin yellow") */
  if (layers_on && (ut_status() & UT_ST_MAP)) { uint32_t *B = planes[UT_PL_BACK]; const uint32_t *Fp = planes[UT_PL_FLOOR];
    for (int i = 0; i < UT_W * UT_H; i++) if (Fp[i] >> 24) B[i] = 0; }
  if (layers_on && ut_voxels_on) figures_split(); else { vox_n = 0; fig_lift_px = 0; }
  if (layers_on && (ut_status() & UT_ST_MAP)) snowpuzz_floor_trees();
  if (layers_on && (ut_status() & UT_ST_MAP)) walls_build(); else walls_clear();
  ts_last = ts_cur;
  scroll_bgs();
}
const uint32_t *ut_frame_argb(void) { return fb_main; }

/* ---- window boxes: 8-connected groups of window-plane pixels, boxes closer than 3 px merged (as in EarthBound AR) ---- */
int ut_window_boxes(int *xywh, int max) {
  static int32_t lab[UT_W * UT_H]; static int stack[UT_W * UT_H];
  const uint32_t *P = planes[UT_PL_WIN]; int n = 0; int bx[256][4];
  for (int i = 0; i < UT_W * UT_H; i++) lab[i] = -1;
  for (int y = 0; y < UT_H; y += 2) for (int x = 0; x < UT_W; x += 2) {   /* game pixels are 2x2 here */
    int i = y * UT_W + x; if (!(P[i] >> 24) || lab[i] >= 0 || n >= 256) continue;
    int sp = 0, x0 = x, y0 = y, x1 = x, y1 = y; stack[sp++] = i; lab[i] = n;
    while (sp) { int j = stack[--sp]; int jx = j % UT_W, jy = j / UT_W;
      if (jx < x0) x0 = jx; if (jx > x1) x1 = jx; if (jy < y0) y0 = jy; if (jy > y1) y1 = jy;
      for (int dy = -2; dy <= 2; dy += 2) for (int dx = -2; dx <= 2; dx += 2) { int nx = jx + dx, ny = jy + dy;
        if (nx < 0 || ny < 0 || nx >= UT_W || ny >= UT_H) continue; int k = ny * UT_W + nx; if (lab[k] >= 0 || !(P[k] >> 24)) continue; lab[k] = n; stack[sp++] = k; } }
    bx[n][0] = x0; bx[n][1] = y0; bx[n][2] = x1 + 2; bx[n][3] = y1 + 2; n++;
  }
  for (int merged = 1; merged;) { merged = 0;   /* merge boxes less than 3 game pixels (6 px) apart */
    for (int a = 0; a < n && !merged; a++) for (int b = a + 1; b < n; b++) {
      /* 7.4: letters side by side on one line (their heights overlap) join across a wider gap, 10 game pixels: a line of
         text without a box ("Frisk!" in the dark) was single letters, each dropped as a speck */
      int same_line = bx[a][1] < bx[b][3] && bx[b][1] < bx[a][3], gx = same_line ? 20 : 6;
      if (bx[a][0] - gx <= bx[b][2] && bx[b][0] - gx <= bx[a][2] && bx[a][1] - 6 <= bx[b][3] && bx[b][1] - 6 <= bx[a][3]) {
        for (int k = 0; k < 2; k++) { if (bx[b][k] < bx[a][k]) bx[a][k] = bx[b][k]; if (bx[b][k + 2] > bx[a][k + 2]) bx[a][k + 2] = bx[b][k + 2]; }
        bx[b][0] = bx[n - 1][0]; bx[b][1] = bx[n - 1][1]; bx[b][2] = bx[n - 1][2]; bx[b][3] = bx[n - 1][3]; n--; merged = 1; break; } } }
  int m = 0; for (int a = 0; a < n && m < max; a++) { if (bx[a][2] - bx[a][0] < 24 && bx[a][3] - bx[a][1] < 24) continue;   /* specks, not windows
      (7.4: both sides small - a line of text with no box around it, like "Frisk!" in the dark, is one line high) */
    xywh[m * 4] = bx[a][0]; xywh[m * 4 + 1] = bx[a][1]; xywh[m * 4 + 2] = bx[a][2] - bx[a][0]; xywh[m * 4 + 3] = bx[a][3] - bx[a][1]; m++; }
  return m;
}
/* ---- voxel figures (build U-2) ----
   Pixels of the figures plane are grouped by the instance that drew them. A group the size of a figure (characters,
   the heart, bullets, small objects) becomes voxel blocks and is taken OUT of the figures plane; a big group (a
   full-screen picture: the intro story, the title, a big backdrop) stays a flat picture in the plane. Before, every pixel
   became a block and the 20,000-block limit cut big pictures to a stripe. Computed once per frame (figures_split). */
#define VOX_MAX_PIX 12000         /* game pixels in one figure at most (Build 5: Toriel's battle sprite is ~7,700) */
#define VOX_MAP_PIX 30000         /* 8.11: on the map (buildings) */
#define VOX_MAP_SIDE 290          /* 8.11: on the map: only near-full-view pictures stay flat */
#define VOX_MAX_SIDE 200          /* game pixels wide / high at most (full-screen pictures stay flat) */
#define VOX_LIST 48000
#define FINE_MAX 48               /* full-size pixels: figures up to this wide / high get full-size blocks off the map (7.1) */
#define VOX_BUDGET 38000          /* figure blocks the app draws at most (hologram.gd VOXEL_MAX 40000, editor groups on top) */
#define VOX_FURNITURE_W 44        /* interiors: wider than this (game pixels) = furniture, flat; characters are 15-37 wide */
enum { AREA_NONE, AREA_RUINS, AREA_INTERIOR };
static int room_area(void);
static int obj_always_flat(int obj);
int auto_walls = 0;               /* the automatic wall rules (Itamar, 2026-12-05: off - he builds the 3D with the editor); console "autowalls on" */
int layout_prefetching;           /* drawing a picture only to take textures from it: no walls */
int layout_pf_ok;                /* the textures were taken from the original picture (layout_prefetch could run) */
static uint8_t grp_wall[2048], grp_mode[2048];
static uint8_t lclear[UT_H / 2][UT_W / 2];   /* see-through pixels of the view (the editor's Clear tools) */    /* figure groups the editor put on the wall (painted onto it) */
static UtVoxel vox_list[VOX_LIST];
int fig_leftover, fig_noowner;      /* figures-plane pixels kept flat (big pictures) */
/* Build 12: may figure `id` use the pixel it lost under another sprite at i? Only when the one on top stands up too (a
   figure behind something flat stays hidden there, like the flat game) and they aren't the same thing (the igloo) */
static int under_ok(int i, int id, const int *gid, const uint8_t *gvox, int ng) {
  if (under_owner[i] != id || owner[i] == id) return 0;
  /* Build 13.3: covered by solid black = hidden on purpose (Omega Flowey's parts drawn black over his coloured flesh in
     the attack phases: the colours came back and twitched in front of the ACT button) */
  if ((planes[UT_PL_OBJ][i] & 0xF0F0F0) == 0) return 0;
  /* 16.1 (Itamar): under Omega Flowey's ACT sign nothing comes back (his pipes, standing in front, brought their hidden
     black back over the sign's thin orange lines) */
  { static int act6 = -2; if (act6 == -2) act6 = find_object("obj_6book_act");
    if (act6 >= 0) { Inst *top = inst_by_id(owner[i]); if (top && top->obj == act6) return 0; } }
  int top = owner[i]; if (top < 0) return 1;
  for (int g = 0; g < ng; g++) if (gid[g] == top) return gvox[g] != 0;
  return 0;
}
/* Build 12 (Itamar): room_tundra_snowpuzz has every tree twice - the standing obj_singletree AND the same tree in the
   floor picture under it. There the floor's tree becomes snow (the snow colour around it); the standing tree stays. */
static void snowpuzz_floor_trees(void) {
  if (S.room < 0 || strcmp(D.room[S.room].name, "room_tundra_snowpuzz")) return;
  static int tree = -2; if (tree == -2) tree = find_object("obj_singletree");
  RoomView *V = NULL; for (int v = 0; v < 8; v++) if (S.view[v].enabled && S.view[v].wv > 0) { V = &S.view[v]; break; }
  if (!V || tree < 0) return;
  uint32_t *F = planes[UT_PL_FLOOR]; const double kx = (double)UT_W / V->wv, ky = (double)UT_H / V->hv;
  for (int k = 0; k < S.ninst; k++) { Inst *in = S.inst[k]; if (!in->alive || in->obj != tree || in->sprite < 0) continue;
    const Sprite *sp = &D.spr[in->sprite];
    int x0 = (int)((in->x - sp->ox - V->xv) * kx), y0 = (int)((in->y - sp->oy - V->yv) * ky);
    int x1 = x0 + (int)(sp->w * kx), y1 = y0 + (int)(sp->h * ky);
    /* the snow colour: the commonest one on a ring 4 px outside the tree's picture */
    uint32_t cand[64]; int cn[64], nc = 0;
    for (int y = y0 - 4; y <= y1 + 4; y++) for (int x = x0 - 4; x <= x1 + 4; x++) {
      if (y > y0 - 4 && y < y1 + 4 && x > x0 - 4 && x < x1 + 4) continue; if (x < 0 || y < 0 || x >= UT_W || y >= UT_H) continue;
      uint32_t p = F[y * UT_W + x]; if ((p >> 24) != 255) continue; int j = 0; while (j < nc && cand[j] != p) j++;
      if (j == nc) { if (nc == 64) continue; cand[nc] = p; cn[nc++] = 0; } cn[j]++; }
    if (!nc) continue; int best = 0; for (int j = 1; j < nc; j++) if (cn[j] > cn[best]) best = j;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < UT_H; y++) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < UT_W; x++)
      if (F[y * UT_W + x] >> 24) F[y * UT_W + x] = cand[best]; }
}
/* Build 19 (Itamar): the battle box is four objects, one per line (obj_uborder / obj_lborder / obj_dborder / obj_rborder) */
static int is_box_line(int obj) {
  static int b[4] = { -2, -2, -2, -2 };
  if (b[0] == -2) { b[0] = find_object("obj_uborder"); b[1] = find_object("obj_lborder"); b[2] = find_object("obj_dborder"); b[3] = find_object("obj_rborder"); }
  return obj >= 0 && (obj == b[0] || obj == b[1] || obj == b[2] || obj == b[3]);
}
static void figures_split(void) {
  enum { NG = 2048 }; int web_h = 0;
  static int gid[NG], gcnt[NG], gx0[NG], gy0[NG], gx1[NG], gy1[NG]; static uint8_t gvox[NG]; int ng = 0;
  static int16_t gof[UT_W / 2 * UT_H / 2];
  uint32_t *P = planes[UT_PL_OBJ];
  vox_n = 0;
  /* Build 12 (Itamar): in room_tundra_iceentrance the ice track runs through a forest drawn OVER the player (top layer);
     the flat game hides Frisk there, so figure pixels under an opaque top-layer pixel aren't made into blocks */
  const int hide_top = S.room >= 0 && !strcmp(D.room[S.room].name, "room_tundra_iceentrance");
  const uint32_t *TP = planes[UT_PL_TOP];
#define TOPCOV(i_) (hide_top && (TP[i_] >> 24) == 255)
  for (int y = 0; y < UT_H; y += 2) for (int x = 0; x < UT_W; x += 2) {
    int i = y * UT_W + x, k = (y / 2) * (UT_W / 2) + x / 2; gof[k] = -1;
    if (!(P[i] >> 24) || owner[i] < 0) continue;
    int o = owner[i], g = -1; for (int j = ng - 1; j >= 0; j--) if (gid[j] == o) { g = j; break; }
    if (g < 0) { if (ng >= NG) continue; g = ng++; gid[g] = o; gcnt[g] = 0; gx0[g] = gx1[g] = x / 2; gy0[g] = gy1[g] = y / 2; }
    gof[k] = (int16_t)g; gcnt[g]++;
    if (x / 2 < gx0[g]) gx0[g] = x / 2; if (x / 2 > gx1[g]) gx1[g] = x / 2; if (y / 2 < gy0[g]) gy0[g] = y / 2; if (y / 2 > gy1[g]) gy1[g] = y / 2;
  }
  /* Build 12: covered pixels count for their own figure (its real size and feet) */
  for (int y = 0; y < UT_H; y += 2) for (int x = 0; x < UT_W; x += 2) { int i = y * UT_W + x, o = under_owner[i]; if (o < 0) continue;
    int g = -1; for (int j = ng - 1; j >= 0; j--) if (gid[j] == o) { g = j; break; }
    if (g < 0) continue; gcnt[g]++;
    if (x / 2 < gx0[g]) gx0[g] = x / 2; if (x / 2 > gx1[g]) gx1[g] = x / 2; if (y / 2 < gy0[g]) gy0[g] = y / 2; if (y / 2 > gy1[g]) gy1[g] = y / 2; }
  /* 8.10: two objects at exactly the same spot are one thing drawn in parts (Snowdin's igloo: obj_teleigloo + the
     obj_npc_marker that draws its front with the door) - one figure, standing on the lowest row of the two; before, each
     part stood up on its own row and the igloo came apart */
  for (int g = 0; g < ng; g++) { Inst *a = inst_by_id(gid[g]); if (!a || gcnt[g] == 0) continue;
    for (int h = g + 1; h < ng; h++) { Inst *b = inst_by_id(gid[h]); if (!b || gcnt[h] == 0 || b == a) continue;
      if (fabs(a->x - b->x) > 0.5 || fabs(a->y - b->y) > 0.5) continue;
      if (is_box_line(a->obj) || is_box_line(b->obj)) continue;   /* Build 19: the box's top and left lines start at the same spot - not one thing */
      for (int y = gy0[h]; y <= gy1[h]; y++) for (int x = gx0[h]; x <= gx1[h]; x++) { int k = y * (UT_W / 2) + x; if (gof[k] == h) gof[k] = (int16_t)g; }
      gcnt[g] += gcnt[h]; gcnt[h] = 0;
      if (gx0[h] < gx0[g]) gx0[g] = gx0[h]; if (gx1[h] > gx1[g]) gx1[g] = gx1[h]; if (gy0[h] < gy0[g]) gy0[g] = gy0[h]; if (gy1[h] > gy1[g]) gy1[g] = gy1[h];
      { const int oh = gid[h], og = gid[g];   /* its pixels now belong to the first one (the blocks and the clearing go by owner) */
        for (int y = gy0[h] * 2; y <= gy1[h] * 2 + 1 && y < UT_H; y++) for (int x = gx0[h] * 2; x <= gx1[h] * 2 + 1 && x < UT_W; x++) { if (owner[y * UT_W + x] == oh) owner[y * UT_W + x] = og; if (under_owner[y * UT_W + x] == oh) under_owner[y * UT_W + x] = og; } } } }
  /* Build 12.1: things worn by the player are part of the player's figure (the snow hat after iceentrance's forest
     stood on its own bottom row = further back on the floor than Frisk's head) */
  { static int hat = -2, hat2 = -2, plo = -2; if (hat == -2) { hat = find_object("obj_snowhat"); hat2 = find_object("obj_snowhatparticle"); plo = find_object("obj_mainchara"); }
    int gp = -1; for (int g = 0; g < ng; g++) { Inst *a = inst_by_id(gid[g]); if (a && a->obj == plo && gcnt[g] > 0) { gp = g; break; } }
    if (gp >= 0 && hat >= 0) for (int h = 0; h < ng; h++) { Inst *b = inst_by_id(gid[h]); if (!b || (b->obj != hat && b->obj != hat2) || gcnt[h] == 0) continue;
      int g = gp;
      for (int y = gy0[h]; y <= gy1[h]; y++) for (int x = gx0[h]; x <= gx1[h]; x++) { int k = y * (UT_W / 2) + x; if (gof[k] == h) gof[k] = (int16_t)g; }
      gcnt[g] += gcnt[h]; gcnt[h] = 0;
      if (gx0[h] < gx0[g]) gx0[g] = gx0[h]; if (gx1[h] > gx1[g]) gx1[g] = gx1[h]; if (gy0[h] < gy0[g]) gy0[g] = gy0[h]; if (gy1[h] > gy1[g]) gy1[g] = gy1[h];
      { const int oh = gid[h], og = gid[g];
        for (int y = gy0[g] * 2; y <= gy1[g] * 2 + 1 && y < UT_H; y++) for (int x = gx0[g] * 2; x <= gx1[g] * 2 + 1 && x < UT_W; x++) {
          if (owner[y * UT_W + x] == oh) owner[y * UT_W + x] = og; if (under_owner[y * UT_W + x] == oh) under_owner[y * UT_W + x] = og; } } } }
  /* Build 13.3 (Itamar): Muffet sits on her big web (room_fire_spider). Web and Muffet stood up as two figures and the
     web, its bottom row lower, stood in front and hid her. Whatever is drawn inside the web (Muffet, the purple spiders
     on it) is part of the web's figure. */
  /* 13.4 (Itamar): the same for Grillby's booths - the diners sitting in them (Big Mouth, the bunny) were covered by the
     standing booth (only their outlines showed) */
  static int seat_spr[2] = { -2, -2 }; if (seat_spr[0] == -2) { seat_spr[0] = find_sprite("spr_megaweb"); seat_spr[1] = find_sprite("spr_booths"); }
  for (int si = 0; si < 2; si++) { const int web = seat_spr[si];
    int gw = -1; if (web >= 0) for (int g = 0; g < ng; g++) { Inst *a = inst_by_id(gid[g]); if (a && a->sprite == web && gcnt[g] > 0) { gw = g; break; } }
    if (si == 0) web_h = gw >= 0 ? gy1[gw] - gy0[gw] + 1 : 0;   /* the web alone: the text box goes above it */
    if (gw >= 0) for (int h = 0; h < ng; h++) { if (h == gw || gcnt[h] == 0) continue;
      { Inst *ph = inst_by_id(gid[h]); if (ph && D.obj[ph->obj].name && !strcmp(D.obj[ph->obj].name, "obj_mainchara")) continue; }   /* never the player */
      const int cx = (gx0[h] + gx1[h]) / 2; if (cx < gx0[gw] || cx > gx1[gw] || gy1[h] < gy0[gw] || gy1[h] > gy1[gw]) continue;   /* feet on the web */
      int g = gw;
      for (int y = gy0[h]; y <= gy1[h]; y++) for (int x = gx0[h]; x <= gx1[h]; x++) { int k = y * (UT_W / 2) + x; if (gof[k] == h) gof[k] = (int16_t)g; }
      gcnt[g] += gcnt[h]; gcnt[h] = 0;
      if (gx0[h] < gx0[g]) gx0[g] = gx0[h]; if (gx1[h] > gx1[g]) gx1[g] = gx1[h]; if (gy0[h] < gy0[g]) gy0[g] = gy0[h]; if (gy1[h] > gy1[g]) gy1[g] = gy1[h];
      { const int oh = gid[h], og = gid[g];
        for (int y = gy0[g] * 2; y <= gy1[g] * 2 + 1 && y < UT_H; y++) for (int x = gx0[g] * 2; x <= gx1[g] * 2 + 1 && x < UT_W; x++) {
          if (owner[y * UT_W + x] == oh) owner[y * UT_W + x] = og; if (under_owner[y * UT_W + x] == oh) under_owner[y * UT_W + x] = og; } } } }
  /* 6.4: one object can draw several separate things in front of the room (the last corridor's pillars: one
     obj_backgrounder_pillar draws them all). Its picture is cut into its separate pieces (by empty columns) and each piece
     always stands up - before, one pillar alone on the screen stood and two together were too wide and went flat. */
  static uint8_t gfg[NG]; for (int g = 0; g < NG; g++) gfg[g] = 0;
  { int ng0 = ng;
    for (int g = 0; g < ng0; g++) { Inst *in = inst_by_id(gid[g]); int fam = 0;
      for (int a = in ? in->obj : -1, h = 0; a >= 0 && h < 64 && !fam; a = D.obj[a].parent, h++) fam = strstr(D.obj[a].name, "backgrounder") != NULL;
      if (!fam) continue;
      static uint8_t col[UT_W / 2]; memset(col, 0, sizeof col);
      const int bx0 = gx0[g], bx1 = gx1[g], by0 = gy0[g], by1 = gy1[g];   /* the whole group's box (gx0.. change below) */
      for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (gof[y * (UT_W / 2) + x] == g) col[x] = 1;
      int first = 1;
      for (int x = bx0; x <= bx1; ) {
        if (!col[x]) { x++; continue; }
        int x1 = x; while (x1 + 1 <= bx1 && (col[x1 + 1] || (x1 + 2 <= bx1 && col[x1 + 2]))) x1++;   /* 1-column gaps don't cut */
        int ng2 = g; if (!first) { if (ng >= NG) break; ng2 = ng++; gid[ng2] = gid[g]; }
        int cnt = 0, y0 = 9999, y1 = -1;
        for (int y = by0; y <= by1; y++) for (int xx = x; xx <= x1; xx++) { int k = y * (UT_W / 2) + xx;
          if (gof[k] == g) { gof[k] = (int16_t)ng2; cnt++; if (y < y0) y0 = y; if (y > y1) y1 = y; } }
        if (!first) { gcnt[ng2] = cnt; gx0[ng2] = x; gx1[ng2] = x1; gy0[ng2] = y0; gy1[ng2] = y1; }
        else { first = 0; gcnt[g] = cnt; gx0[g] = x; gx1[g] = x1; gy0[g] = y0; gy1[g] = y1; }
        gfg[ng2] = 1; x = x1 + 1; } } }
  int inside = room_area() == AREA_INTERIOR;   /* house interiors: furniture (wider than any character) stays flat (Itamar: the table) */
  const LayoutRoom *LR = layout_for(S.room >= 0 ? D.room[S.room].name : NULL);
  /* 8.11: on the map, buildings drawn as one object (Papyrus and Sans's house, 212 px wide) stand up too - they were flat
     and popped up only while the view's edge cut them under the side limit. Off the map (intro / cutscene pictures)
     the old limits stay. */
  const int map_big = (ut_status() & UT_ST_MAP) != 0;
  const int maxpix = map_big ? VOX_MAP_PIX : VOX_MAX_PIX, maxside = map_big ? VOX_MAP_SIDE : VOX_MAX_SIDE;
  for (int g = 0; g < ng; g++) { gvox[g] = gcnt[g] <= maxpix && gx1[g] - gx0[g] < maxside && gy1[g] - gy0[g] < maxside
                                         && !(auto_walls && inside && gx1[g] - gx0[g] + 1 > VOX_FURNITURE_W);
    grp_wall[g] = 0; grp_mode[g] = 0;
    { Inst *fi = inst_by_id(gid[g]); if (fi && obj_always_flat(fi->obj)) gvox[g] = 0; }
    if (LR && LR->nobj) { Inst *in = inst_by_id(gid[g]); int m = in ? layout_obj_mode(LR, in->obj) : 0;   /* the editor's choice wins */
      grp_mode[g] = (uint8_t)m;
      if (m == O_STAND) gvox[g] = gcnt[g] <= maxpix; else if (m == O_FLAT) gvox[g] = 0; else if (m == O_WALL) { gvox[g] = gcnt[g] <= maxpix; grp_wall[g] = 1; } } }
  /* 6.3: projectiles always pop out (any size up to VOX_MAX_PIX), go first in the budget, and stand in front of everything */
  static uint8_t gproj[NG];
  /* 7.3: only off the map (battles): on the map a "projectile-like" object (Snowdin's conveyor, Undyne's spear tiles) keeps
     the normal figure rules */
  const int battle_view = (ut_status() & UT_ST_MAP) == 0;
  for (int g = 0; g < ng; g++) { Inst *in = inst_by_id(gid[g]); gproj[g] = battle_view && in && D.obj[in->obj].proj && gcnt[g] <= VOX_MAX_PIX; if (gproj[g]) gvox[g] = 1; }
  /* Build 19 (Itamar): in battles all four lines of the battle box stand up. Only the right one did: the top and bottom lines
     (575 px) are past the 200 px side limit, and the left one was joined to the top one (same spot). Budget first, like
     the 6.4 pieces; not "in front" like projectiles - they stand like the right line always did. */
  if (battle_view) for (int g = 0; g < ng; g++) { Inst *fi = inst_by_id(gid[g]);
    if (fi && is_box_line(fi->obj) && gcnt[g] > 0 && gcnt[g] <= VOX_MAX_PIX) { gvox[g] = 1; gproj[g] |= 2; } }
  for (int g = 0; g < ng; g++) if (gfg[g] && gcnt[g] <= VOX_MAX_PIX) { Inst *fi = inst_by_id(gid[g]);   /* 6.4 pieces: always, budget first */
    if (fi && obj_always_flat(fi->obj)) continue;   /* 13.4: unless the object always stays flat (the lasers' beams) */
    gvox[g] = 1; gproj[g] |= 2; }
  /* 16.1 (Itamar): only in the ending's friend scene (Flowey with everyone, a *_friendscene object present): the battle
     controller's big black area under the text stays flat - popped out, it stood in front of Flowey and the speech
     bubbles' text */
  { int friends = 0;
    for (int i = 0; i < S.ninst && !friends; i++) { Inst *in = S.inst[i]; if (!in || !in->alive) continue;
      const char *n = D.obj[in->obj].name; size_t l = strlen(n); if (l > 12 && !strcmp(n + l - 12, "_friendscene")) friends = 1; }
    if (friends) { static int bc = -2; if (bc == -2) bc = find_object("obj_battlecontroller");
      for (int g = 0; g < ng; g++) { Inst *a = inst_by_id(gid[g]); if (a && a->obj == bc) gvox[g] = 0; } } }
  /* 6.1 rule: the app draws at most VOX_BUDGET figure blocks. A scene with more (Omega Flowey: dozens of big parts) lost the
     parts past the limit - taken out of the flat picture AND never drawn as blocks (holes). Now the smallest figures pop out
     first, and whatever would go past the limit stays flat in the picture. */
  { static int ord[NG]; int no = 0, tot = 0;
    for (int g = 0; g < ng; g++) if (gvox[g]) ord[no++] = g;
    for (int i = 1; i < no; i++) { int t = ord[i], j = i; while (j > 0 && gcnt[ord[j - 1]] > gcnt[t]) { ord[j] = ord[j - 1]; j--; } ord[j] = t; }
    for (int i = 0; i < no; i++) if (gproj[ord[i]]) tot += gcnt[ord[i]];
    for (int i = 0; i < no; i++) { int g = ord[i]; if (gproj[g]) continue; if (tot + gcnt[g] > VOX_BUDGET) gvox[g] = 0; else tot += gcnt[g]; } }
  /* Build 7: each figure is sampled from its OWN top-left pixel, not from the screen's even pixels. A small sprite at an
     odd screen position (the battle heart moves 1 px at a time) used to lose different rows/columns each frame: it changed
     shape and wasn't symmetric. fx0/fy0 = the figure's first full-size pixel (left / top). */
  static int fx0[NG], fy0[NG];
  for (int g = 0; g < ng; g++) { fx0[g] = UT_W; fy0[g] = UT_H; }
  for (int y = 0; y < UT_H; y++) for (int x = 0; x < UT_W; x++) { int i = y * UT_W + x; if (!(P[i] >> 24) || owner[i] < 0) continue;
    int cx = x / 2, cy = y / 2, g = -1;
    for (int d = 0; d < 4 && g < 0; d++) { int ax = cx + (d & 1), ay = cy + (d >> 1); if (ax >= UT_W / 2 || ay >= UT_H / 2) continue;
      int t = gof[ay * (UT_W / 2) + ax]; if (t >= 0 && gid[t] == owner[i]) g = t; }
    if (g < 0 || !gvox[g]) continue;
    if (x < fx0[g]) fx0[g] = x; if (y < fy0[g]) fy0[g] = y; }
  /* covered pixels: the leftmost / topmost per owner first (Build 18: one pass, then each group of that owner - the same
     result as checking every group at every pixel, which was slow with Omega Flowey's many groups) */
  { enum { HS = 4096 }; static int uk[HS], ux[HS], uy[HS]; for (int h = 0; h < HS; h++) uk[h] = -1; int full = 0;
    for (int y = 0; y < UT_H && !full; y++) for (int x = 0; x < UT_W; x++) { int o = under_owner[y * UT_W + x]; if (o < 0 || o == owner[y * UT_W + x]) continue;
      unsigned h = ((unsigned)o * 2654435761u) & (HS - 1); int n = 0; while (uk[h] != -1 && uk[h] != o && n < HS) { h = (h + 1) & (HS - 1); n++; }
      if (n >= HS) { full = 1; break; }
      if (uk[h] == -1) { uk[h] = o; ux[h] = x; uy[h] = y; } else { if (x < ux[h]) ux[h] = x; if (y < uy[h]) uy[h] = y; } }
    if (!full) { for (int g = 0; g < ng; g++) if (gvox[g]) { unsigned h = ((unsigned)gid[g] * 2654435761u) & (HS - 1); int n = 0;
        while (uk[h] != -1 && uk[h] != gid[g] && n < HS) { h = (h + 1) & (HS - 1); n++; }
        if (n < HS && uk[h] == gid[g]) { if (ux[h] < fx0[g]) fx0[g] = ux[h]; if (uy[h] < fy0[g]) fy0[g] = uy[h]; } } }
    else for (int y = 0; y < UT_H; y++) for (int x = 0; x < UT_W; x++) { int o = under_owner[y * UT_W + x]; if (o < 0 || o == owner[y * UT_W + x]) continue;
      for (int g = 0; g < ng; g++) if (gid[g] == o && gvox[g]) { if (x < fx0[g]) fx0[g] = x; if (y < fy0[g]) fy0[g] = y; } } }
  /* 7.1: off the map (battles, title, menus) a small figure gets one half-size block per FULL-size pixel: the heart and the
     bullets keep their exact shape (2x2 sampling cut corners: Itamar "the heart doesn't look right") */
  const int on_map = (ut_status() & UT_ST_MAP) != 0;
  /* 7.2: blocks are made in priority order - projectiles and the heart first, then the smallest figures - and the real
     count is checked: a figure that would go past the budget is undone and stays flat. (7.1 counted half-size blocks
     as one and the app's limit cut the list's end: Omega Flowey lost the heart.) */
  static int eord[NG]; int ne = 0;
  for (int pass = 0; pass < 2; pass++) for (int g = 0; g < ng; g++) if (gvox[g] && ((gproj[g] != 0) == (pass == 0))) eord[ne++] = g;
  { int s0 = 0; while (s0 < ne && gproj[eord[s0]]) s0++;
    for (int i = s0 + 1; i < ne; i++) { int t = eord[i], j = i; while (j > s0 && gcnt[eord[j - 1]] > gcnt[t]) { eord[j] = eord[j - 1]; j--; } eord[j] = t; } }
  for (int ei = 0; ei < ne; ei++) { int g = eord[ei]; if (!gvox[g] || fx0[g] >= UT_W) continue;
    const int n_before = vox_n;
    int xe = gx1[g] * 2 + 2, ye = gy1[g] * 2 + 2; if (xe > UT_W) xe = UT_W; if (ye > UT_H) ye = UT_H;
    if (!on_map && xe - fx0[g] <= FINE_MAX && ye - fy0[g] <= FINE_MAX) {
      int16_t gr = (int16_t)(((gproj[g] & 1) ? (g | UT_VOX_PROJ) : g) | UT_VOX_FINE);
      for (int y = fy0[g]; y < ye; y++) for (int x = fx0[g]; x < xe; x++) { int i = y * UT_W + x; uint32_t p = P[i];
        if (vox_n >= VOX_LIST) continue;
        if (!(p >> 24) || owner[i] != gid[g]) { if (!under_ok(i, gid[g], gid, gvox, ng)) continue; p = under_px[i]; }
        if (TOPCOV(i)) continue;
        UtVoxel *v = &vox_list[vox_n++]; v->x = (int16_t)x; v->y = (int16_t)y; v->foot = (int16_t)(ye - 1); v->group = gr;
        v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = p >> 24; }
      if (vox_n > VOX_BUDGET) { vox_n = n_before; gvox[g] = 0; }
      continue; }
    for (int y = fy0[g]; y < ye; y += 2) for (int x = fx0[g]; x < xe; x += 2) {
      /* the 2x2 pixels from the figure's own corner: a voxel where any of them is drawn (a symmetric sprite stays
         symmetric - one pixel of each 2x2 lost a column on one side only) */
      int i = -1; uint32_t p = 0;
      for (int q = 0; q < 4 && i < 0; q++) { int xx = x + (q & 1), yy = y + (q >> 1); if (xx >= UT_W || yy >= UT_H) continue;
        int j = yy * UT_W + xx; if ((P[j] >> 24) && owner[j] == gid[g]) { i = j; p = P[j]; } }
      for (int q = 0; q < 4 && i < 0; q++) { int xx = x + (q & 1), yy = y + (q >> 1); if (xx >= UT_W || yy >= UT_H) continue;
        int j = yy * UT_W + xx; if (under_owner[j] == gid[g] && under_ok(j, gid[g], gid, gvox, ng)) { i = j; p = under_px[j]; } }
      if (i < 0 || TOPCOV(i)) continue;
      int t = gof[(y / 2) * (UT_W / 2) + x / 2]; if (t >= 0 && t != g && gid[t] == gid[g]) continue;   /* another piece of a cut owner */
      if (vox_n < VOX_LIST) { UtVoxel *v = &vox_list[vox_n++]; v->x = (int16_t)(x / 2); v->y = (int16_t)(y / 2); v->foot = (int16_t)gy1[g]; v->group = (int16_t)((gproj[g] & 1) ? (g | UT_VOX_PROJ) : g);
        v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = p >> 24; } }
    if (vox_n > VOX_BUDGET) { vox_n = n_before; gvox[g] = 0; } }
  /* take every pixel of a voxel figure out of the flat plane - all of them, not only the sampled ones: a figure at an
     in-between position (walking) covers odd pixels too, and those left a thin outline flickering around it (U-2) */
  static int hk[8192]; for (int i = 0; i < 8192; i++) hk[i] = -2;
  /* 6.4: an owner cut into pieces (gfg) can have some pieces flat: those are cleared piece by piece below, not by owner */
  static uint8_t ownsplit[NG]; for (int g = 0; g < ng; g++) ownsplit[g] = 0;
  for (int g = 0; g < ng; g++) if (gfg[g]) for (int j = 0; j < ng; j++) if (gid[j] == gid[g]) ownsplit[j] = 1;
  static int hx0[8192], hy0[8192], hx1[8192], hy1[8192];
  for (int g = 0; g < ng; g++) if (gvox[g] && !ownsplit[g]) { unsigned h = ((unsigned)gid[g] * 2654435761u) & 8191; while (hk[h] != -2 && hk[h] != gid[g]) h = (h + 1) & 8191;
    /* Build 13.3: the figure's box (+2 px), full-size pixels */
    int x0 = gx0[g] * 2 - 2, y0 = gy0[g] * 2 - 2, x1 = gx1[g] * 2 + 3, y1 = gy1[g] * 2 + 3;
    if (fx0[g] < UT_W && fx0[g] - 2 < x0) x0 = fx0[g] - 2; if (fy0[g] < UT_H && fy0[g] - 2 < y0) y0 = fy0[g] - 2;
    if (hk[h] == -2) { hx0[h] = x0; hy0[h] = y0; hx1[h] = x1; hy1[h] = y1; }
    else { if (x0 < hx0[h]) hx0[h] = x0; if (y0 < hy0[h]) hy0[h] = y0; if (x1 > hx1[h]) hx1[h] = x1; if (y1 > hy1[h]) hy1[h] = y1; }
    hk[h] = gid[g]; }
  for (int y = 0; y < UT_H; y++) for (int x = 0; x < UT_W; x++) { int g = gof[(y / 2) * (UT_W / 2) + x / 2];
    if (g >= 0 && ownsplit[g] && gvox[g] && owner[y * UT_W + x] == gid[g]) P[y * UT_W + x] = 0; }
  /* Build 13.3 (Itamar): room_fire_spider's text box above the standing web with Muffet (the 12 rule for outsideworld / onionsan
     lifts above the editor's pop-outs; here the figure is the game's own) */
  fig_lift_px = 0;
  if (S.room >= 0 && !strcmp(D.room[S.room].name, "room_fire_spider"))
    fig_lift_px = web_h;
  fig_leftover = 0;
  fig_noowner = 0;
  for (int i = 0; i < UT_W * UT_H; i++) { if (!(P[i] >> 24)) continue; if (owner[i] < 0) { fig_noowner++; continue; }
    unsigned h = ((unsigned)owner[i] * 2654435761u) & 8191; while (hk[h] != -2 && hk[h] != owner[i]) h = (h + 1) & 8191;
    /* Build 13.3: only near the figure's box. Far from it the same object drew something else that never became blocks
       (Muffet's 1-pixel web lines, drawn by the heart, on odd rows: they were cleared and never drawn) - it stays flat */
    if (hk[h] == owner[i]) { int x = i % UT_W, y = i / UT_W; if (x >= hx0[h] && x <= hx1[h] && y >= hy0[h] && y <= hy1[h]) P[i] = 0; else fig_leftover++; } else fig_leftover++; }
}
#undef TOPCOV
int ut_owner_at(int x, int y) { return x >= 0 && y >= 0 && x < UT_W && y < UT_H ? owner[y * UT_W + x] : -1; }
int ut_voxels(UtVoxel *out, int max) { int n = vox_n < max ? vox_n : max; memcpy(out, vox_list, sizeof(UtVoxel) * n); return n; }

/* ---- snapshot (console "snapshot"): numbers + coarse maps of the planes, never the game's art ---- */
static int amap(char *o, int len, const uint32_t *P, const char *title) {
  /* 64 x 24 cells (5 x 10 game pixels each); symbol by how much of the cell is covered: ' ' none . some : half # full;
     W = mostly white (text / borders) */
  int l = snprintf(o, len, "%s\n", title);
  for (int cy = 0; cy < 24 && l < len - 80; cy++) { o[l++] = '|';
    for (int cx = 0; cx < 64; cx++) { int n = 0, w = 0, t = 0;
      for (int y = cy * 20; y < cy * 20 + 20; y += 2) for (int x = cx * 10; x < cx * 10 + 10; x += 2) { uint32_t c = P[y * UT_W + x]; t++; if (c >> 24) { n++; if ((c & 0xFFFFFF) == 0xFFFFFF) w++; } }
      o[l++] = n == 0 ? ' ' : w * 3 > t ? 'W' : n * 4 < t ? '.' : n * 4 < t * 3 ? ':' : '#'; }
    o[l++] = '|'; o[l++] = '\n'; }
  o[l] = 0; return l;
}
int draw_snapshot(char *o, int len) {
  int l = 0; const TextStat *t = &ts_last;
  l += snprintf(o + l, len - l, "TEXT last frame: draw_text calls %d, letters drawn %d, letters with no glyph %d, calls with no font %d, font texture missing %d, calls off the main picture %d\n",
    t->calls, t->glyphs, t->no_glyph, t->no_font, t->no_tex, t->offtarget);
  l += snprintf(o + l, len - l, "TEXT pixels written by letters: floor %d figures %d top %d windows %d back %d (into surfaces %d)\n",
    t->glyph_px[0], t->glyph_px[1], t->glyph_px[2], t->glyph_px[3], t->glyph_px[4], t->glyph_px[5]);
  l += snprintf(o + l, len - l, "FONT current %d of %d\n", S.draw_font, D.nfont);
  for (int i = 0; i < D.nfont && l < len - 200; i++) { Font *f = &D.font[i]; int pg = f->tpag >= 0 ? D.tp[f->tpag].page : -1;
    l += snprintf(o + l, len - l, "  font %d: glyphs %d, texture item %d on page %d (%s %dx%d)\n", i, f->nglyph, f->tpag, pg,
      pg >= 0 && pg < D.ntex && D.texrgba[pg] ? "decoded" : "NOT decoded", pg >= 0 && pg < D.ntex ? D.texw[pg] : 0, pg >= 0 && pg < D.ntex ? D.texh[pg] : 0); }
  int dec = 0; for (int i = 0; i < D.ntex; i++) dec += D.texrgba[i] != NULL;
  l += snprintf(o + l, len - l, "TEXTURE PAGES decoded %d of %d\n", dec, D.ntex);
  int nb, bx[64]; nb = ut_window_boxes(bx, 16);
  l += snprintf(o + l, len - l, "WINDOWS %d:", nb);
  for (int b = 0; b < nb; b++) { int tx = 0, wp = 0;
    for (int y = bx[b * 4 + 1] + 14; y < bx[b * 4 + 1] + bx[b * 4 + 3] - 14; y += 2) for (int x = bx[b * 4] + 14; x < bx[b * 4] + bx[b * 4 + 2] - 14; x += 2) {
      uint32_t c = planes[UT_PL_WIN][y * UT_W + x]; tx += (c >> 24) && (c & 0xFFFFFF); wp += (fb_main[y * UT_W + x] & 0xFFFFFF) != 0; }
    l += snprintf(o + l, len - l, " [%d,%d %dx%d game px: text in window layer %d, in the normal picture %d]", bx[b * 4] / 2, bx[b * 4 + 1] / 2, bx[b * 4 + 2] / 2, bx[b * 4 + 3] / 2, tx, wp); }
  l += snprintf(o + l, len - l, "\nVOXELS %d blocks\n", vox_n);
  const char *pn[] = { "FLOOR", "FIGURES (flat part)", "TOP", "WINDOWS", "BACK" };
  for (int p = 0; p < UT_PL_COUNT && l < len - 2000; p++) { int n = 0; for (int i = 0; i < UT_W * UT_H; i += 2) n += (planes[p][i] >> 24) != 0;
    char title[96]; snprintf(title, sizeof title, "MAP %s (%.1f%% filled)", pn[p], n * 200.0 / (UT_W * UT_H)); l += amap(o + l, len - l, planes[p], title); }
  { static uint32_t tmp[UT_W * UT_H]; for (int i = 0; i < UT_W * UT_H; i++) tmp[i] = fb_main[i] | ((fb_main[i] & 0xFFFFFF) ? 0xFF000000u : 0); if (l < len - 2000) l += amap(o + l, len - l, tmp, "MAP NORMAL PICTURE (not black)"); }
  return l;
}

/* ---- Build 5: the window layer's letters and small sprites as blocks (pop out of the text boxes) ----
   Pixels at full resolution (640x480; the game draws some text at half size) inside the rectangle, black left out. */
int ut_win_voxels(int x0, int y0, int w, int h, UtVoxel *out, int max) {
  int n = 0; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x0 + w > UT_W) w = UT_W - x0; if (y0 + h > UT_H) h = UT_H - y0;
  for (int y = y0; y < y0 + h && n < max; y++) for (int x = x0; x < x0 + w && n < max; x++) {
    int i = y * UT_W + x; uint32_t p = planes[UT_PL_WIN][i];
    if (!winpop[i] || (p >> 24) < 128) continue;
    if (winpop[i] == 1 && ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255) < 60) continue;   /* a sprite's black background stays flat */
    UtVoxel *v = &out[n++]; v->x = (int16_t)x; v->y = (int16_t)y; v->foot = 0; v->group = 0;
    v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = 255; }
  return n;
}

/* ---- Build 5: 3D north walls, from the game's own collision objects ----
   Wall objects = what the player's collision events block against, when invisible (computed at load: Object.wall).
   Each frame, in the view (game pixels): mask = inside a wall object (pixel accurate). Where a wall area meets walkable
   floor on its SOUTH side, the floor layer's painted pixels above that edge (inside the wall area, not black) stand up
   as a wall: one block per pixel, standing at the edge row (foot). They are taken out of the flat floor layer. */
static UtVoxel wall_list[60000]; static uint8_t wmask[UT_H / 2][UT_W / 2];
const uint8_t *ut_dbg_wmask(void) { return &wmask[0][0]; }
static uint8_t wwalk[UT_H / 2][UT_W / 2];
const uint8_t *ut_dbg_walk(void) { return &wwalk[0][0]; }
int walls_on = 1;
/* Build 5: 3D walls, from what the running game says (no room is named anywhere):
   - where the player can walk: every place the player's feet (its real collision box) can stand, flooded from where
     it stands now, against the live collision blockers and the doors / triggers (their whole rectangle). Seams between
     blockers and gaps narrower than the player are no way through;
   - where walkable floor meets the rest from the south, the painted wall face stands up (group -1, one block per pixel)
     until the dark void above it (or 56 px), with a solid body behind it (group -3, one per column, a = depth).
     Single columns sticking out of / into the top edge take their neighbours' height (clean top edge);
   - the rest that can't be walked on and shares its colours with those faces (side walls of the same rock / brick)
     is raised as a block (group -2: body runs in a row in one colour, foot = height, a = length; group -4: the picture as a 1 px skin on top). Water, lava, grass, voids: other colours.
   The analysis is redone when the room, the camera or the blockers change; the colours are taken every frame. */
#define WALL_BODY 10              /* how deep the body behind a face goes, game pixels */
#define WALL_MAXH 56              /* a wall face with no clear end stands this tall at most */
#define WALL_CLIMB 140            /* how far up the picture is followed (fronts + roofs) */
static uint8_t wused[UT_H / 2][UT_W / 2];
static int16_t wsum[UT_H / 2 + 1][UT_W / 2 + 1];
static int wstack[UT_W / 2 * UT_H / 2];
static int backdrop;               /* this view is scenery: one big flat wall (the Ruins rule) */
static int dark_px(uint32_t p) { return !(p >> 24) || ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255) < 30; }
static int shadow_px(uint32_t p) { return !(p >> 24) || ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255) < 90; }   /* deep shadow: the void, dark trees far back */
/* 8.5: wall backs and ends (hidden from the usual side) go to a second list, used only while the app's 60000 blocks
   still have room - before, a big room filled the list and the parts made last (Lowers) were cut: black holes */
static UtVoxel wall_low[60000]; static int wall_ln, wall_back;
static void walls_clear(void) { wall_n = 0; wall_ln = 0; wall_back = 0; }
static void wall_add(int x, int y, int foot, int grp, uint32_t p, int a) {
  if (wall_back) { if (wall_ln >= 60000) return; UtVoxel *v = &wall_low[wall_ln++];
    v->x = (int16_t)x; v->y = (int16_t)y; v->foot = (int16_t)foot; v->group = (int16_t)grp;
    v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = (uint8_t)a; return; }
  if (wall_n >= 60000) return; UtVoxel *v = &wall_list[wall_n++];
  v->x = (int16_t)x; v->y = (int16_t)y; v->foot = (int16_t)foot; v->group = (int16_t)grp;
  v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = (uint8_t)a;
}
/* cached analysis */
enum { NF = 4096, NR = 30000 };
static int16_t fx[NF], ffoot[NF], fh[NF], fext[NF], fcap[NF], fseg[NF], fidx[NF]; static uint8_t sslope[NF];   /* per face column: its top is a roof */
static uint8_t fgate[NF];    /* 1 = part of a gateway / door: a voxel front 6 px thick, its dark doorway black */
static uint8_t fend[NF];     /* 1 = an end column of a wall: its body is the textured side instead */ static int nf;
static int16_t rx[NR], ry[NR]; static uint8_t rh[NR]; static int nr, rimh;
static int wkey_room = -1, wkey_x, wkey_y, wkey_n; static double wkey_px, wkey_py; static uint32_t wkey_sum;
static int floor_col(const uint32_t *fpc, const int *fpn, uint32_t c) {
  unsigned h = (c * 2654435761u) >> 22; for (int k = 0; k < 1024; k++) { int j = (h + k) & 1023; if (!fpn[j]) return 0; if (fpc[j] == c) return fpn[j] >= 12; }
  return 0;
}
/* ---- per-area rules (Build 5, set with Itamar area by area) ---- */

/* interiors: no 3D walls (characters, save stars and other objects still pop out as voxels). Itamar's list, 2026-12-05 */
static const char *const interior_rooms[] = {
  "room_torhouse1", "room_torhouse2", "room_torhouse3", "room_torielroom", "room_asrielroom", "room_kitchen",
  "room_tundra_inn", "room_tundra_inn_2f", "room_tundra_grillby", "room_tundra_library", "room_tundra_sanshouse",
  "room_tundra_paproom", "room_tundra_sansroom", "room_tundra_sansroom_dark", "room_tundra_sansbasement", "room_tundra_garage",
  "room_water_undynehouse", "room_water_blookhouse", "room_water_shop", "room_water_temvillage",
  "room_fire_mewmew2", "room_fire_spidershop", "room_fire_hotelfront_1", "room_fire_hotelfront_2", "room_fire_hotellobby",
  "room_fire_restaurant", "room_fire_hotelbed",
  "room_asghouse1", "room_asghouse2", "room_asghouse3", "room_asgoreroom", "room_asrielroom_final", "room_kitchen_final",
  "room_shop1", "room_shop2", "room_shop3", "room_shop4", "room_shop5", "room_ice_dog", "room_dogshrine",
  "room_fire_lab1", "room_fire_lab2",   /* Build 12: Alphys's lab = interior (flat screen) */
  "room_fire_operatest",   /* Build 12.1: the opera */
  "room_water_undynefinal",   /* Build 13.1: Undyne's speech with the castle behind */
  "room_fire_cookingshow", "room_fire_newsreport", "room_fire_shootguy_1", "room_fire_shootguy_2", "room_fire_shootguy_3",
  "room_fire_shootguy_4", "room_fire_shootguy_5",   /* Build 13.4: Mettaton's shows + the shooting minigame (flat picture) */
  NULL };
/* 8.13 (Itamar): the interiors are shown on the flat screen like the fights - all but Toriel's house (Ruins) and Asgore's house */
int room_flat_screen(void) {
  if (S.room < 0) return 0; const char *n = D.room[S.room].name;
  static const char *const keep3d[] = { "room_torhouse1", "room_torhouse2", "room_torhouse3", "room_torielroom", "room_asrielroom",
    "room_kitchen", "room_asghouse1", "room_asghouse2", "room_asghouse3", "room_asgoreroom", "room_asrielroom_final", "room_kitchen_final", NULL };
  for (int i = 0; keep3d[i]; i++) if (!strcmp(n, keep3d[i])) return 0;
  for (int i = 0; interior_rooms[i]; i++) if (!strcmp(n, interior_rooms[i])) return 1;
  return 0;
}
/* Build 12 (Itamar): objects that look bad standing up stay flat - True Lab's operating tables and beds */
static int obj_always_flat(int obj) {
  static int8_t memo[4096]; if (obj < 0 || obj >= 4096) return 0;
  if (!memo[obj]) { static const char *const flat[] = { "obj_operatingtable", "obj_bed_dark", "obj_bed_watcher", "obj_bed_key",
      "obj_6book_act",   /* 16.1 (Itamar): Omega Flowey's ACT sign stays flat - the white panels go over it as the game
                            draws them (see under_ok: nothing else covers it) */
      NULL };
    memo[obj] = 2; for (int i = 0; flat[i]; i++) if (!strcmp(D.obj[obj].name, flat[i])) memo[obj] = 1;
    /* Build 13.4 (Itamar): Hotland's lasers lie across the path (they stood up at the screen's bottom edge, in front of
       the player's eyes) - every laser room */
    static const char *const lasers[] = { "obj_orangelaser", "obj_bluelaser", "obj_lasergen", "obj_powerlaser_event", NULL };
    for (int i = 0; lasers[i]; i++) if (!strncmp(D.obj[obj].name, lasers[i], strlen(lasers[i]))) memo[obj] = 3; }
  /* 15.6: lasers lie flat only on the map - in the quick laser fight (room_fastbattle) the same objects draw the beams,
     and flat they were covered by the battle box's popped-out black inside */
  if (memo[obj] == 3) { static int f = -1, onmap = 0; if (f != S.frame) { f = S.frame; onmap = (ut_status() & UT_ST_MAP) != 0; } return onmap; }
  return memo[obj] == 1;
}
static int room_area(void) {
  const char *n = D.room[S.room].name;
  for (int i = 0; interior_rooms[i]; i++) if (!strcmp(n, interior_rooms[i])) return AREA_INTERIOR;
  if (!strncmp(n, "room_ruins", 10)) return AREA_RUINS;
  return AREA_NONE;
}
/* The Ruins: wall tops are one plain pink, water is the cyan family (nothing else in the Ruins is cyan) */
#define RUINS_TOP 0x84357d
#define RUINS_LOW 14              /* the short pink walls (a top with no brick wall under it) */
#define RUINS_WATER_D 8           /* water lies this far under the floor */
static int ruins_water(uint32_t p) { int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255; return (p >> 24) && b > r + 40 && g > r + 40 && b + 10 >= g; }   /* cyan, not the vines' green */
static int ruins_topc(uint32_t p) { return (p >> 24) && (p & 0xFFFFFF) == RUINS_TOP; }
static int cur_area;
static int ruins_topc(uint32_t p);
static int dark_px(uint32_t p);
/* a band is the wall's top only if no wall goes on above it: past the band and up to 40 dark rows (a window, a vent),
   3 rows of picture (a window's top frame, more bricks) mean it was a frame inside the wall, not its top */
static int ruins_top_end(int x, int k) {
  const uint32_t *F = planes[UT_PL_FLOOR]; int r = k;
#define RP(y) F[((y) * 2) * UT_W + x * 2]
  while (r >= 0 && ruins_topc(RP(r))) r--;
  int d = 0; while (r >= 0 && d <= 40 && dark_px(RP(r))) { r--; d++; }
  if (r >= 2 && d >= 1 && d <= 40 && !dark_px(RP(r)) && !dark_px(RP(r - 1)) && !dark_px(RP(r - 2))) return 0;   /* the wall (or a window's top frame) goes on */
  if (r >= 2 && d == 0 && !dark_px(RP(r)) && !ruins_topc(RP(r)) && !dark_px(RP(r - 1)) && !ruins_topc(RP(r - 1))) return 0;   /* bricks right above the band */
#undef RP
  return 1;
}
/* a plain pink band (the wall's top): 5 rows x 13 columns of nothing but the top colour. Some brick walls (the front of
   Toriel's house) are drawn in the same pink with black mortar: ruins_top_end() tells those apart (wall goes on above) */
static int ruins_band(int x, int k) {   /* 5 x 13 (narrow walls have narrow tops); bricks in the same pink are told apart by ruins_top_end */
  if (k < 4 || x < 6 || x >= UT_W / 2 - 6) return 0;
  for (int r = k - 4; r <= k; r++) for (int c = x - 6; c <= x + 6; c++) if (!ruins_topc(planes[UT_PL_FLOOR][(r * 2) * UT_W + c * 2])) return 0;
  return 1;
}
static uint8_t wwat[UT_H / 2][UT_W / 2];
/* extra blocks of the area rules: positions fixed by the analysis, colours taken every frame from (sx, sy) */
enum { NEX = 160000 };
static int16_t exx[NEX], exy[NEX], exf[NEX], exsx[NEX], exsy[NEX]; static int8_t exg[NEX]; static uint8_t exdark[NEX]; static int nex;
static uint32_t excol[NEX];   /* when exsx < 0: a fixed colour (the room's brick texture, pinned to the room) */
static void ex_add(int x, int y, int foot, int grp, int sx, int sy, int dark) {
  if (nex >= NEX || x < 0 || y < 0 || x >= UT_W / 2 || y >= UT_H / 2) return;
  exx[nex] = (int16_t)x; exy[nex] = (int16_t)y; exf[nex] = (int16_t)foot; exg[nex] = (int8_t)grp; exsx[nex] = (int16_t)sx; exsy[nex] = (int16_t)sy; exdark[nex] = (uint8_t)dark; nex++;
}
static void ex_addc(int x, int y, int foot, int grp, uint32_t col) {
  if (nex >= NEX || x < 0 || y < 0 || x >= UT_W / 2 || y >= UT_H / 2) return;
  exx[nex] = (int16_t)x; exy[nex] = (int16_t)y; exf[nex] = (int16_t)foot; exg[nex] = (int8_t)grp; exsx[nex] = -1; exsy[nex] = -1; exdark[nex] = 0; excol[nex] = col & 0xFFFFFF; nex++;
}
/* the room's brick texture, sampled once per room from its longest brick wall and mapped by ROOM position, so the
   hidden sides of the walls don't slide when the camera moves (Itamar's note, Build 6) */
enum { RTW = 320, RTH = 128 };
static uint32_t rtex[RTH][RTW]; static int rtex_room = -1, rtw, rth, rtex_x0;
/* the level editor: the view is somewhere the player isn't. Where could the player walk to in this view? A coarse
   flood over the whole room (4 px steps) from the player, against the walls / doors, finds a reachable spot in the
   view: the automatic walls are worked out from there, as if the player stood there. */
static int ed_box_free(int x, int y, int bw, int bh) {
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue; if (!D.obj[in->obj].wall && D.obj[in->obj].trigger != 2) continue;
    double l, t, r, b; inst_bbox(in, &l, &t, &r, &b); if (r <= x || l >= x + bw || b <= y || t >= y + bh) continue;
    if (D.obj[in->obj].trigger == 2) return 0;
    for (int py = 0; py <= bh; py += 3) for (int px = 0; px <= bw; px += 3) if (inst_collide_point(in, x + (px < bw ? px : bw - 1) + 0.5, y + (py < bh ? py : bh - 1) + 0.5, 1)) return 0; }
  return 1; }
static void editor_seed(RoomView *V, Inst *pl, int bx0, int by0, int bw, int bh, int *fx_, int *fy_) {
  enum { G = 4 }; int gw = S.room_w / G + 1, gh = S.room_h / G + 1; if (gw * gh > 400000) return;
  uint8_t *seen = calloc((size_t)gw * gh, 1); int *q = malloc(sizeof(int) * gw * gh); int qh = 0, qt = 0;
  int x0 = ((int)pl->x + bx0) / G, y0 = ((int)pl->y + by0) / G;
  if (x0 < 0 || y0 < 0 || x0 >= gw || y0 >= gh) { free(seen); free(q); return; }
  seen[y0 * gw + x0] = 1; q[qt++] = y0 * gw + x0; int best = -1; double bd = 1e18;
  double cx = V->xv + V->wv * 0.5, cy = V->yv + V->hv * 0.5;
  while (qh < qt) { int c = q[qh++], gx = c % gw, gy = c / gw, rx = gx * G, ry = gy * G;
    if (rx >= V->xv && ry >= V->yv && rx + bw <= V->xv + V->wv && ry + bh <= V->yv + V->hv) { double d = (rx - cx) * (rx - cx) + (ry - cy) * (ry - cy); if (d < bd) { bd = d; best = c; } }
    const int nx[4] = { gx - 1, gx + 1, gx, gx }, ny[4] = { gy, gy, gy - 1, gy + 1 };
    for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (X < 0 || Y < 0 || X >= gw || Y >= gh || seen[Y * gw + X]) continue; seen[Y * gw + X] = 1;
      if (X * G + bw > S.room_w || Y * G + bh > S.room_h || !ed_box_free(X * G, Y * G, bw, bh)) continue; q[qt++] = Y * gw + X; } }
  if (best >= 0) { *fx_ = (best % gw) * G - V->xv; *fy_ = (best / gw) * G - V->yv; }
  free(seen); free(q); }
static int walls_analyse(RoomView *V, Inst *pl) {
  enum { WW = UT_W / 2, WH = UT_H / 2 };
  uint32_t *F = planes[UT_PL_FLOOR];
#define FPX(x, y) F[((y) * 2) * UT_W + (x) * 2]
  memset(wmask, 0, sizeof wmask);
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue; int w = D.obj[in->obj].wall, t = D.obj[in->obj].trigger == 2; if (!w && !t) continue;   /* doors close off the floor; event lines don't */
    double l, tt, r, b; inst_bbox(in, &l, &tt, &r, &b);
    int x0 = (int)floor(l) - V->xv, x1 = (int)ceil(r) - V->xv, y0 = (int)floor(tt) - V->yv, y1 = (int)ceil(b) - V->yv;
    if (x1 <= 0 || y1 <= 0 || x0 >= WW || y0 >= WH) continue;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > WW) x1 = WW; if (y1 > WH) y1 = WH;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (!wmask[y][x] && (t || inst_collide_point(in, V->xv + x + 0.5, V->yv + y + 0.5, 1))) wmask[y][x] = 1; }
  for (int y = 0; y <= WH; y++) for (int x = 0; x <= WW; x++) wsum[y][x] = (y && x) ? (int16_t)(wmask[y - 1][x - 1] + wsum[y - 1][x] + wsum[y][x - 1] - wsum[y - 1][x - 1]) : 0;
  /* the player's feet box relative to its position */
  double l, t, r, b; inst_bbox(pl, &l, &t, &r, &b);
  int bx0 = (int)floor(l - pl->x), by0 = (int)floor(t - pl->y), bw = (int)ceil(r - l), bh = (int)ceil(b - t);
  if (bw < 2) bw = 2; if (bh < 2) bh = 2; if (bw > 40) bw = 40; if (bh > 40) bh = 40;
  /* positions = top-left of the feet box in view pixels; free = the box (inside the view) touches no blocker */
#define BOXFREE(X, Y) ((X) >= 0 && (Y) >= 0 && (X) + bw <= WW && (Y) + bh <= WH && \
    (wsum[(Y) + bh][(X) + bw] - wsum[(Y)][(X) + bw] - wsum[(Y) + bh][(X)] + wsum[(Y)][(X)]) == 0)
  static uint8_t pos[UT_H / 2][UT_W / 2]; memset(pos, 0, sizeof pos); memset(wwalk, 0, sizeof wwalk);
  int sx = (int)floor(pl->x) + bx0 - V->xv, sy = (int)floor(pl->y) + by0 - V->yv, fsx = -1, fsy = -1;
  for (int d = 0; d <= 6 && fsx < 0; d++) for (int dy = -d; dy <= d && fsx < 0; dy++) for (int dx = -d; dx <= d; dx++) if (BOXFREE(sx + dx, sy + dy)) { fsx = sx + dx; fsy = sy + dy; break; }
  if (fsx < 0 && ed_on) editor_seed(V, pl, bx0, by0, bw, bh, &fsx, &fsy);   /* the editor looks elsewhere in the room */
  if (fsx < 0) return 0;
  int sp = 0; pos[fsy][fsx] = 1; wstack[sp++] = fsy * WW + fsx;
  while (sp) { int j = wstack[--sp], x = j % WW, y = j / WW; const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };
    for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (X < 0 || Y < 0 || X >= WW || Y >= WH || pos[Y][X] || !BOXFREE(X, Y)) continue; pos[Y][X] = 1; wstack[sp++] = Y * WW + X; } }
#undef BOXFREE
  /* walkable pixels = covered by the feet box at some reachable position (running counts, rows then columns) */
  static uint8_t tmp[UT_H / 2][UT_W / 2];
  for (int y = 0; y < WH; y++) { int c = 0; for (int x = 0; x < WW; x++) { c += pos[y][x]; if (x - bw >= 0) c -= pos[y][x - bw]; tmp[y][x] = c > 0; } }
  for (int x = 0; x < WW; x++) { int c = 0; for (int y = 0; y < WH; y++) { c += tmp[y][x]; if (y - bh >= 0) c -= tmp[y - bh][x]; wwalk[y][x] = c > 0; } }
  /* the floor just behind a door (a corridor running on to the next room) counts as floor for the walls standing
     beside it: from each door's rectangle, up to 48 px into free, not-blocked pixels (Itamar's note: walls by the exits) */
  { static uint8_t dd2[UT_H / 2][UT_W / 2]; int sp2 = 0; memset(dd2, 0, sizeof dd2);
    for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated || D.obj[in->obj].trigger != 2) continue;
      double l2, t2, r2, b2; inst_bbox(in, &l2, &t2, &r2, &b2);
      for (int y = (int)t2 - V->yv; y < (int)ceil(b2) - V->yv; y++) for (int x = (int)l2 - V->xv; x < (int)ceil(r2) - V->xv; x++)
        if (x >= 0 && y >= 0 && x < WW && y < WH && !dd2[y][x]) { dd2[y][x] = 1; wstack[sp2++] = y * WW + x; } }
    for (int hd = 0; hd < sp2; hd++) { int j = wstack[hd], x = j % WW, y = j / WW; const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };   /* a queue: real distances */
      if (dd2[y][x] >= 48) continue;
      for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (X < 0 || Y < 0 || X >= WW || Y >= WH || dd2[Y][X] || wmask[Y][X]) continue;
        dd2[Y][X] = (uint8_t)(dd2[y][x] + 1); wstack[sp2++] = Y * WW + X; } }
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (dd2[y][x] > 1 && !dark_px(FPX(x, y))) wwalk[y][x] = 1;
    /* a side exit (a door touching the view's left or right edge) is floor you walk into: its rectangle counts as floor
       for the walls around it (the wall over a corridor running out of the room stands up too) */
    for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated || D.obj[in->obj].trigger != 2) continue;
      double l2, t2, r2, b2; inst_bbox(in, &l2, &t2, &r2, &b2);
      int x0 = (int)l2 - V->xv, x1 = (int)ceil(r2) - V->xv, y0 = (int)t2 - V->yv, y1 = (int)ceil(b2) - V->yv;
      if (!(x0 <= 2 || x1 >= WW - 2)) continue;
      for (int y = y0 < 0 ? 0 : y0; y < y1 && y < WH; y++) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < WW; x++) if (!dark_px(FPX(x, y))) wwalk[y][x] = 1; } }
  /* colours of the walkable floor here (common ones): a wall is never made of what you walk on (leaves, carpet, snow) */
  enum { NFP = 1024 }; static uint32_t fpc[NFP]; static int fpn[NFP]; int nfp = 0; memset(fpn, 0, sizeof fpn);
  for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (wwalk[y][x]) { uint32_t p = FPX(x, y); if (dark_px(p)) continue; uint32_t c = p & 0xFFFFFF;
    unsigned h = (c * 2654435761u) >> 22; for (int k = 0; k < NFP; k++) { int j = (h + k) & (NFP - 1);
      if (fpn[j] && fpc[j] == c) { fpn[j]++; break; } if (!fpn[j]) { if (nfp < NFP * 3 / 4) { fpc[j] = c; fpn[j] = 1; nfp++; } break; } } }
#define FLOORCOL(p) floor_col(fpc, fpn, (p) & 0xFFFFFF)
  /* areas you can't walk on that don't reach the edge of the view (surrounded by floor: piles, pits, props) */
  static uint8_t isl[UT_H / 2][UT_W / 2]; memset(isl, 1, sizeof isl);
  { int sp2 = 0;
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if ((x == 0 || y == 0 || x == WW - 1 || y == WH - 1) && !wwalk[y][x] && isl[y][x]) { isl[y][x] = 0; wstack[sp2++] = y * WW + x; }
    while (sp2) { int j = wstack[--sp2], x = j % WW, y = j / WW; const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };
      for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (X < 0 || Y < 0 || X >= WW || Y >= WH || !isl[Y][X] || wwalk[Y][X]) continue; isl[Y][X] = 0; wstack[sp2++] = Y * WW + X; } } }
  /* area rules: the Ruins' water (a wall also stands where it meets water) */
  cur_area = room_area(); nex = 0; memset(wwat, 0, sizeof wwat);
  if (cur_area == AREA_RUINS) for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) wwat[y][x] = !wwalk[y][x] && ruins_water(FPX(x, y));
  if (getenv("UT_WALLDBG")) { int n = 0; for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) n += wwat[y][x]; fprintf(stderr, "area %d water px %d\n", cur_area, n); }
#define GROUND(y, x) (wwalk[y][x] || wwat[y][x])
#define RTOPBAND(x, k) (cur_area == AREA_RUINS && ruins_band(x, k))
  /* faces */
  nf = 0;
  for (int x = 0; x < WW; x++) for (int y = WH - 1; y >= 1; y--) {
    if (!GROUND(y, x) || GROUND(y - 1, x) || nf >= NF) continue;
    int top = y, darkrun = 0;
    for (int k = y - 1; k >= 0 && y - k <= WALL_CLIMB && !GROUND(k, x); k--) {
      uint32_t p = FPX(x, k); if (!(p >> 24)) break;
      if (RTOPBAND(x, k) && ruins_top_end(x, k)) break;        /* the Ruins: the plain pink band is the wall's top, not its front */
      if (shadow_px(p)) {
        if (cur_area == AREA_RUINS && darkrun == 0) {           /* the Ruins: a dark hole with wall above it (a vent, a window) is part of the wall */
          int q = k, n = 0; while (q >= 0 && n <= 40 && !GROUND(q, x) && shadow_px(FPX(x, q)) && (FPX(x, q) >> 24)) { q--; n++; }   /* windows too (up to 40 rows) */
          if (n <= 40 && q >= 3 && !GROUND(q, x) && !(RTOPBAND(x, q) && ruins_top_end(x, q)) && !shadow_px(FPX(x, q)) && !shadow_px(FPX(x, q - 1)) && !shadow_px(FPX(x, q - 2))) { k = q + 1; continue; } }
        if (++darkrun >= 6) break; continue; }
      darkrun = 0; top = k; }
    int h = y - top; if (h < 8) continue;                   /* slivers along stair edges and the like stay flat */
    { int lit = 0, fl = 0; for (int k = top; k < y; k++) { uint32_t p = FPX(x, k); if (dark_px(p)) continue; lit++; fl += FLOORCOL(p); }
      if (isl[y - 1][x] && fl * 10 > lit * 6) continue;       /* mostly floor colours, surrounded by floor: a pile, not a wall */ }
    fx[nf] = (int16_t)x; ffoot[nf] = (int16_t)y; fh[nf] = fext[nf] = fcap[nf] = (int16_t)h; fgate[nf] = 0; nf++;
  }
  /* one straight front line per wall: a column standing further forward than its neighbours (vines hanging over the
     wall's foot) goes back to their line - what hangs below stays on the floor, part of the wall's picture */
  { static int16_t nfoot[NF];   /* the median line of the wall within 20 columns (a water channel cutting in is ~20 wide) */
    for (int i = 0; i < nf; i++) { int v[64], n = 0;
      for (int j = 0; j < nf && n < 64; j++) if (abs(fx[j] - fx[i]) <= 20 && abs(ffoot[j] - ffoot[i]) <= 8) v[n++] = ffoot[j];
      for (int u = 1; u < n; u++) for (int w = u; w > 0 && v[w - 1] > v[w]; w--) { int t = v[w]; v[w] = v[w - 1]; v[w - 1] = t; }
      nfoot[i] = (int16_t)(n ? v[n / 2] : ffoot[i]); }
    for (int i = 0; i < nf; i++) {
      if (nfoot[i] < ffoot[i]) { int d = ffoot[i] - nfoot[i]; if (fh[i] - d >= 4) { fh[i] -= d; fext[i] -= d; fcap[i] -= d; ffoot[i] = nfoot[i]; } }   /* stands too far forward: back */
      else if (nfoot[i] > ffoot[i]) { int d = nfoot[i] - ffoot[i], ok = 1;                                                                                   /* too far back (on a channel's edge): forward */
        for (int k = ffoot[i]; k < nfoot[i] && ok; k++) if (k >= WH || wwalk[k][fx[i]]) ok = 0;   /* never over walkable floor */
        if (ok) { fh[i] += d; fext[i] += d; fcap[i] += d; ffoot[i] = nfoot[i]; } } } }
  /* where the wall ends: per stretch of wall (neighbouring columns standing on about the same row) the row where the
     material changes most (wood -> snowy roof, bricks -> flat top). Up to there it stands; what's above lies on top.
     Short walls (<= 64 px of picture) stand whole; with no clear change a wall stands WALL_MAXH. */
  int nseg = 0;
  for (int i = 0; i < nf; i++) { fseg[i] = -1;
    for (int j = i - 1; j >= 0 && fx[j] >= fx[i] - 1; j--) if (fx[j] == fx[i] - 1 && abs(ffoot[j] - ffoot[i]) <= 1) { fseg[i] = fseg[j]; break; }
    if (fseg[i] < 0) fseg[i] = (int16_t)nseg++; }
  { static int cnt[NF + 1]; memset(cnt, 0, sizeof(int) * (nseg + 1));
    for (int i = 0; i < nf; i++) cnt[fseg[i] + 1]++;
    for (int k = 0; k < nseg; k++) cnt[k + 1] += cnt[k];
    static int pos2[NF]; memcpy(pos2, cnt, sizeof(int) * nseg); for (int i = 0; i < nf; i++) fidx[pos2[fseg[i]]++] = (int16_t)i;
    for (int sg = 0; sg < nseg; sg++) {
      int a = cnt[sg], b = cnt[sg + 1];
      /* members are in column order: decide for each column from its neighbours (+-4 columns of the same stretch),
         so each building gets its own wall height */
      static int16_t split_of[NF], cap_of[NF]; static uint8_t slope_of[NF], flat_of[NF], open_of[NF];
      for (int m = a; m < b; m++) {
        int m0 = m - 4 < a ? a : m - 4, m1 = m + 4 >= b ? b - 1 : m + 4, L = 0;
        for (int q = m0; q <= m1; q++) if (fext[fidx[q]] > L) L = fext[fidx[q]];
        static int mr[WALL_CLIMB], mg[WALL_CLIMB], mb[WALL_CLIMB], mn[WALL_CLIMB]; memset(mn, 0, sizeof mn); memset(mr, 0, sizeof mr); memset(mg, 0, sizeof mg); memset(mb, 0, sizeof mb);
        for (int q = m0; q <= m1; q++) { int i = fidx[q]; for (int r = 0; r < fext[i]; r++) { uint32_t p = FPX(fx[i], ffoot[i] - 1 - r); if (!(p >> 24)) continue;
          mr[r] += (p >> 16) & 255; mg[r] += (p >> 8) & 255; mb[r] += p & 255; mn[r]++; } }
        int split = L; open_of[m] = 0;
        /* the FIRST clear change of material going up (the wall's own colours vary: planks, bricks, so the 12 rows
           above are compared with the whole wall below, from 24 rows back) */
#define SEGDIFF(lo, hi, lo2, hi2, out) do { long br_ = 0, bg_ = 0, bb_ = 0, bn_ = 0, ar_ = 0, ag_ = 0, ab_ = 0, an_ = 0; \
          for (int k_ = (lo); k_ < (hi); k_++) { br_ += mr[k_]; bg_ += mg[k_]; bb_ += mb[k_]; bn_ += mn[k_]; } \
          for (int k_ = (lo2); k_ < (hi2); k_++) { ar_ += mr[k_]; ag_ += mg[k_]; ab_ += mb[k_]; an_ += mn[k_]; } \
          out = (bn_ && an_) ? (int)(labs(br_ / bn_ - ar_ / an_) + labs(bg_ / bn_ - ag_ / an_) + labs(bb_ / bn_ - ab_ / an_) \
                + labs((bb_ - br_) / bn_ - (ab_ - ar_) / an_)) : 0; } while (0)   /* + warm <-> cool (wood -> snow) */
        if (L > 64 && cur_area != AREA_RUINS) {   /* first change at least 60% as strong as the strongest one (the Ruins have no roofs: their walls end at the pink top band or the void) */
          static int dd[WALL_CLIMB]; int mx = 0;
          for (int r = 24; r <= L - 6 && r <= 110; r++) { SEGDIFF(r - 6, r, r, r + 6 < L ? r + 6 : L, dd[r]); if (dd[r] > mx) mx = dd[r]; }
          split = WALL_MAXH; open_of[m] = 1;
          if (mx >= 150) for (int r = 24; r <= L - 6 && r <= 110; r++) if (dd[r] * 100 >= mx * 85 || dd[r] >= 350) {   /* first very strong change, else the strongest */
            int best = r; for (int q = r; q <= r + 6 && q <= L - 6 && q <= 110; q++) if (dd[q] > dd[best]) best = q;
            split = best; open_of[m] = 0; break; }
        }
        /* the top / roof ends at the next clear change (the ground or trees behind it) */
        int capend = L;
        for (int r = split + 8; r <= L - 4 && r <= split + 48; r++) { int d; SEGDIFF(r - 8 < split ? split : r - 8, r, r, r + 8 < L ? r + 8 : L, d); if (d >= 150) { capend = r; break; } }
        cap_of[m] = (int16_t)capend;
        if (getenv("UT_WALLDBG") && fx[fidx[m]] == atoi(getenv("UT_WALLDBG"))) { int i = fidx[m]; fprintf(stderr, "col %d foot %d ext %d L %d split %d capend %d\n", fx[i], ffoot[i], fext[i], L, split, capend);
          if (L > 64) { static int dd2[WALL_CLIMB]; for (int r = 24; r <= L - 6 && r <= 110; r += 2) { SEGDIFF(r - 6, r, r, r + 6 < L ? r + 6 : L, dd2[r]); fprintf(stderr, " dd[%d]=%d", r, dd2[r]); } fprintf(stderr, "\n"); }
          for (int r = 0; r < L; r += 4) fprintf(stderr, "  r %3d mean %3d %3d %3d n %d\n", r, mn[r] ? mr[r] / mn[r] : -1, mn[r] ? mg[r] / mn[r] : -1, mn[r] ? mb[r] / mn[r] : -1, mn[r]); }
#undef SEGDIFF
        /* what lies on top: one flat colour = a flat top; a picture with more to it = a roof, rising toward the back */
        int tot = 0; enum { NC = 8 }; uint32_t cc[NC]; int cn[NC], ncc = 0;
        for (int q = m0; q <= m1; q++) { int i = fidx[q]; for (int r = split; r < fext[i] && r < cap_of[m] && r < split + 48; r++) { uint32_t p = FPX(fx[i], ffoot[i] - 1 - r) & 0xFFFFFF; tot++;
          int c2 = 0; for (; c2 < ncc; c2++) if (cc[c2] == p) { cn[c2]++; break; } if (c2 == ncc && ncc < NC) { cc[ncc] = p; cn[ncc++] = 1; } } }
        int dom = 0; for (int c2 = 0; c2 < ncc; c2++) if (cn[c2] > dom) dom = cn[c2];
        split_of[m] = (int16_t)split; slope_of[m] = tot >= 40 && dom * 100 < tot * 80; (void)slope_of;
      }
      { static int16_t sm[NF]; for (int m = a; m < b; m++) { int v[7], n = 0; for (int q = m - 3; q <= m + 3; q++) if (q >= a && q < b) v[n++] = split_of[q];
          for (int u = 1; u < n; u++) for (int w = u; w > 0 && v[w - 1] > v[w]; w--) { int t = v[w]; v[w] = v[w - 1]; v[w - 1] = t; } sm[m] = (int16_t)v[n / 2]; }
        for (int m = a; m < b; m++) split_of[m] = sm[m]; }   /* even out across neighbouring columns */
      /* the front stands up to the change, like a stage flat; its roof / top and whatever is behind (snow, trees,
         water) stay flat on the board (Itamar's call, Build 5: houses as flat fronts, it sells the look) */
      /* a front that is nearly all one colour is a surface (water, plain ground), not a wall: walls have a picture */
      for (int m = a; m < b; m++) { int m0 = m - 4 < a ? a : m - 4, m1 = m + 4 >= b ? b - 1 : m + 4, tot = 0, ncc = 0, dom = 0; enum { NC = 12 }; uint32_t cc[NC]; int cn[NC];
        for (int q = m0; q <= m1; q++) { int i = fidx[q]; int top = split_of[q] < fext[i] ? split_of[q] : fext[i];
          for (int r = 0; r < top; r++) { uint32_t p = FPX(fx[i], ffoot[i] - 1 - r) & 0xFFFFFF; tot++;
            int c2 = 0; for (; c2 < ncc; c2++) if (cc[c2] == p) { cn[c2]++; break; } if (c2 == ncc && ncc < NC) { cc[ncc] = p; cn[ncc++] = 1; } } }
        for (int c2 = 0; c2 < ncc; c2++) if (cn[c2] > dom) dom = cn[c2];
        flat_of[m] = tot > 0 && dom * 100 >= tot * 85 && open_of[m]; }   /* only tall, open-ended ones (water); plain room walls stay */
      for (int m = a; m < b; m++) { int i = fidx[m]; int cap = cap_of[m] < fext[i] ? cap_of[m] : fext[i];
        if (flat_of[m]) { fh[i] = 0; fcap[i] = 0; continue; }
        if (fh[i] > split_of[m]) fh[i] = split_of[m];
        (void)cap; fcap[i] = fh[i]; sslope[i] = 0; }   /* nothing lies on top: roofs / tops / scenery stay on the board */
      { static int16_t sm[NF]; for (int m = a; m < b; m++) { int v[7], n = 0; for (int q = m - 3; q <= m + 3; q++) if (q >= a && q < b) v[n++] = fh[fidx[q]];
          for (int u = 1; u < n; u++) for (int w = u; w > 0 && v[w - 1] > v[w]; w--) { int t = v[w]; v[w] = v[w - 1]; v[w - 1] = t; } sm[m] = (int16_t)v[n / 2]; }
        for (int m = a; m < b; m++) { int i = fidx[m]; int h2 = sm[m] < fext[i] ? sm[m] : fext[i]; if (fcap[i] == fh[i]) fcap[i] = (int16_t)h2; fh[i] = (int16_t)h2; } }   /* even top line */
    } }
  /* clean top edge: a column 3+ px off from both neighbours (that agree) takes their height; then lone 1-2 column bits go */
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i < nf; i++) {
    int L = -1, R = -1;
    for (int j = i - 1; j >= 0 && fx[j] >= fx[i] - 1; j--) if (fx[j] == fx[i] - 1 && abs(ffoot[j] - ffoot[i]) <= 1) { L = j; break; }
    for (int j = i + 1; j < nf && fx[j] <= fx[i] + 1; j++) if (fx[j] == fx[i] + 1 && abs(ffoot[j] - ffoot[i]) <= 1) { R = j; break; }
    if (pass == 1) { if (L < 0 && R < 0) fh[i] = 0; continue; }
    if (L < 0 || R < 0 || abs(fh[L] - fh[R]) > 1) continue;
    int want = fh[L] < fh[R] ? fh[L] : fh[R];
    if (abs(fh[i] - want) >= 3 && want <= ffoot[i]) { int ok = 1; for (int k = ffoot[i] - want; k < ffoot[i]; k++) if (wwalk[k][fx[i]]) ok = 0; if (ok) fh[i] = (int16_t)want; }
  }
  /* gateways: the picture around a door to another room, standing on the edge of the floor, stands up as a front,
     dark colours included (the first arch of the Ruins is painted dark in a dark cave). Only columns with no front yet */
  { static uint8_t hasf[UT_W / 2]; memset(hasf, 0, sizeof hasf); for (int i = 0; i < nf; i++) if (fh[i] > 0) hasf[fx[i]] = 1;
    for (int d = 0; d < S.ninst && nf < NF; d++) { Inst *dr = S.inst[d]; if (!dr->alive || dr->deactivated || D.obj[dr->obj].trigger != 2) continue;
      double l, t, r, b; inst_bbox(dr, &l, &t, &r, &b);
      int cx = (int)((l + r) / 2) - V->xv, by = (int)b - V->yv; if (cx < 0 || cx >= WW || by < 0 || by >= WH) continue;
      /* the floor edge just below the door, in its middle column */
      int foot = -1; for (int y = by > 0 ? by : 1; y < WH && y <= by + 24; y++) if (wwalk[y][cx] && !wwalk[y - 1][cx]) { foot = y; break; }
      if (foot < 0) continue;
      int x0 = cx, x1 = cx;   /* spread sideways while the floor edge stays at about this row and there's a picture */
      for (int dir = -1; dir <= 1; dir += 2) for (int x = cx + dir; x >= 0 && x < WW && abs(x - cx) <= 64; x += dir) {
        int ok = 0; for (int y = foot - 2; y <= foot + 24; y++) if (y >= 1 && y < WH && wwalk[y][x] && !wwalk[y - 1][x]) ok = 1;
        if (!ok) break; int art = 0; for (int k = foot - 1; k >= 0 && foot - k <= 96; k--) if (!dark_px(FPX(x, k)) && !wwalk[k][x]) { art = 1; break; }
        if (!art && abs(x - cx) > 12) break; if (dir < 0) x0 = x; else x1 = x; }
      /* a door in a wall: it stands on the wall's own line, at least as tall as the wall, so it's flush with it
         (the wall on both sides, within 40 px, standing on about the door's row) */
      int wf = -1, wh = 0;
      { int fv[64], hv[64], n = 0;
        for (int i = 0; i < nf && n < 64; i++) { if (fh[i] <= 0 || fgate[i]) continue;
          if (((fx[i] < x0 && fx[i] >= x0 - 40) || (fx[i] > x1 && fx[i] <= x1 + 40)) && ffoot[i] >= foot - 30 && ffoot[i] <= foot + 6) { fv[n] = ffoot[i]; hv[n] = fh[i]; n++; } }
        if (n >= 4) { for (int u = 1; u < n; u++) for (int w = u; w > 0 && fv[w - 1] > fv[w]; w--) { int t2 = fv[w]; fv[w] = fv[w - 1]; fv[w - 1] = t2; }
          for (int u = 1; u < n; u++) for (int w = u; w > 0 && hv[w - 1] > hv[w]; w--) { int t2 = hv[w]; hv[w] = hv[w - 1]; hv[w - 1] = t2; }
          wf = fv[n / 2]; wh = hv[n / 2]; } }
      for (int x = x0; x <= x1 && nf < NF; x++) {
        for (int i = 0; i < nf; i++) if (fx[i] == x && !fgate[i] && abs(ffoot[i] - foot) <= 24) fh[i] = 0;   /* the gateway rule wins here */
        int fy = -1; for (int y = foot - 2; y <= foot + 24 && fy < 0; y++) if (y >= 1 && y < WH && wwalk[y][x] && !wwalk[y - 1][x]) fy = y;   /* under the door itself the edge is lower */
        if (wf >= 0) fy = wf;                                                                                  /* in a wall: on its line */
        if (fy < 0) continue;
        int top = fy, gap = 0;   /* up to the highest picture pixel, across dark openings (the doorway itself) */
        for (int k = fy - 1; k >= 0 && fy - k <= 96; k--) { if (!(FPX(x, k) >> 24)) break; if (!dark_px(FPX(x, k))) { top = k; gap = 0; } else if (++gap > 80) break; }   /* the doorway counts as walkable: climb through it, up to the arch over it */
        int h = fy - top; if (wf >= 0 && h < wh) h = wh < fy ? wh : fy; if (h < 4) continue;
        fx[nf] = (int16_t)x; ffoot[nf] = (int16_t)fy; fh[nf] = fext[nf] = fcap[nf] = (int16_t)h; fseg[nf] = -1; sslope[nf] = 0; fgate[nf] = 1; nf++; hasf[x] = 1;
      } } }
  /* thin gaps in a wall (1-3 columns: dark outline lines in the picture between its parts) are filled at the lower
     neighbour's height, on the wall's line, so there are no see-through slits */
  { static int16_t best[UT_W / 2]; for (int x = 0; x < WW; x++) best[x] = -1;
    for (int i = 0; i < nf; i++) if (fh[i] > 0 && (best[fx[i]] < 0 || fh[i] > fh[best[fx[i]]])) best[fx[i]] = (int16_t)i;
    for (int x = 1; x < WW - 1 && nf < NF; x++) {
      int L = -1, R = -1, me = best[x];
      int need = me >= 0 ? fh[me] * 2 + 1 : 16; if (need < 16) need = 16;   /* the tall wall on each side (not the next stub) */
      for (int d = 1; d <= 3 && L < 0; d++) if (x - d >= 0 && best[x - d] >= 0 && fh[best[x - d]] >= need) L = best[x - d];
      for (int d = 1; d <= 3 && R < 0; d++) if (x + d < WW && best[x + d] >= 0 && fh[best[x + d]] >= need) R = best[x + d];
      if (L < 0 || R < 0 || abs(ffoot[L] - ffoot[R]) > 2 || fx[R] - fx[L] > 5) continue;
      int foot = ffoot[L], h = fh[L] < fh[R] ? fh[L] : fh[R]; if (h > foot) h = foot;
      if (me >= 0 && fh[me] * 2 >= h) continue;          /* a real wall column already (not a gap or a stub) */
      if (me >= 0) fh[me] = 0;                           /* a stub: replaced by the filled column */
      fx[nf] = (int16_t)x; ffoot[nf] = (int16_t)foot; fh[nf] = fext[nf] = fcap[nf] = (int16_t)h; fseg[nf] = -1; sslope[nf] = 0; fgate[nf] = 0; nf++; } }
  /* the Ruins: a water channel's edge (the thin strip running beside the water, south of the wall) is not a wall: a
     column that reaches down past the wall's line beside water is cut back to that line (Itamar, photo 1: pillars) */
  if (cur_area == AREA_RUINS) for (int i = 0; i < nf; i++) { if (fh[i] <= 0 || fgate[i]) continue;
    int v[64], n = 0;
    for (int j = 0; j < nf && n < 64; j++) if (j != i && fh[j] > 0 && abs(fx[j] - fx[i]) <= 20 && ffoot[j] < ffoot[i] - 8) v[n++] = ffoot[j];
    if (n < 6) continue;
    for (int a2 = 1; a2 < n; a2++) for (int b2 = a2; b2 > 0 && v[b2] < v[b2 - 1]; b2--) { int t = v[b2]; v[b2] = v[b2 - 1]; v[b2 - 1] = t; }
    int line = v[n / 2], x = fx[i], wet = 0, all = 0;
    for (int k = line; k < ffoot[i]; k++) { all++; for (int d = -6; d <= 6; d++) if (x + d >= 0 && x + d < WW && wwat[k][x + d]) { wet++; break; } }
    if (all > 0 && wet * 10 >= all * 6) { int d = ffoot[i] - line; fh[i] = (int16_t)(fh[i] > d ? fh[i] - d : 0); if (fext[i] > fh[i]) fext[i] = fh[i]; if (fcap[i] > fh[i]) fcap[i] = fh[i]; ffoot[i] = (int16_t)line; } }
  /* the Ruins: scenery (a picture above the floor with no Ruins wall in it - no pink wall top anywhere above the floor,
     like the castle view) is ONE big flat wall: every column of the view, from the floor's north edge up to the top
     of the picture (Itamar, photo 2/3) */
  backdrop = 0;
  if (cur_area == AREA_RUINS) { static int16_t edge[UT_W / 2]; int band = 0, tall = 0, ne = 0, ev[UT_W / 2], top = WH;
    for (int x = 0; x < WW; x++) { edge[x] = -1; for (int y = 1; y < WH; y++) if (GROUND(y, x) && !GROUND(y - 1, x)) { edge[x] = (int16_t)y; break; }
      if (edge[x] < 0) continue; ev[ne++] = edge[x];
      int hi = -1; for (int k = 0; k < edge[x] - 2; k++) { if (hi < 0 && !dark_px(FPX(x, k))) hi = k; if (k % 3 == 0 && k < edge[x] - 16 && ruins_band(x, k)) band++; }   /* (the floor's own pink rim just above its edge does not count) */
      if (hi >= 0 && edge[x] - hi >= 60) { tall++; if (hi < top) top = hi; } }
    if (getenv("UT_WALLDBG")) fprintf(stderr, "backdrop test: edge cols %d, pink tops %d, tall cols %d, top %d\n", ne, band, tall, top);
    if (ne >= WW / 2 && band == 0 && tall * 10 >= ne * 6) {
      for (int a2 = 1; a2 < ne; a2++) for (int b2 = a2; b2 > 0 && ev[b2] < ev[b2 - 1]; b2--) { int t = ev[b2]; ev[b2] = ev[b2 - 1]; ev[b2 - 1] = t; }
      int med = ev[ne / 2]; backdrop = 1; nf = 0;
      for (int x = 0; x < WW && nf < NF; x++) { int foot = edge[x] >= 0 && abs(edge[x] - med) <= 12 ? edge[x] : med; if (foot - top < 2) continue;
        fx[nf] = (int16_t)x; ffoot[nf] = (int16_t)foot; fh[nf] = fext[nf] = fcap[nf] = (int16_t)(foot - top); fseg[nf] = -1; sslope[nf] = 0; fgate[nf] = 0; nf++; } } }
  /* the ends of a wall (the sides the flat picture never shows) get the wall's own texture, continuing around the
     corner, as deep as the wall's body */
  memset(fend, 0, sizeof fend);
  static int16_t endi[NF]; static int8_t endd[NF]; int nends = 0;
  for (int i = 0; i < nf; i++) { if (fh[i] <= 0 || fgate[i]) continue;
    for (int dir = -1; dir <= 1; dir += 2) { int nb = 0;
      for (int j = 0; j < nf && !nb; j++) if (j != i && fx[j] == fx[i] + dir && fh[j] > 0 && (fgate[j] || (fh[j] >= fh[i] - 2 && abs(ffoot[j] - ffoot[i]) <= 2))) nb = 1;   /* a door next to it: the wall goes on */
      if (nb || fx[i] + dir < 0 || fx[i] + dir >= WW) continue;   /* cut by the view's edge: the wall goes on, no end there */
      fend[i] = 1; if (nends < NF) { endi[nends] = (int16_t)i; endd[nends] = (int8_t)dir; nends++; } } }   /* drawn below, once the room's texture is known */
  memset(wused, 0, sizeof wused);
  /* the faces' colours (a small set) */
  enum { NPAL = 512 }; static uint32_t pal[NPAL]; int npal = 0;
  for (int i = 0; i < nf; i++) for (int k = ffoot[i] - fh[i]; k < ffoot[i]; k++) { wused[k][fx[i]] = 1;
    if (ffoot[i] - k > 40 || ffoot[i] - k <= 12) continue;    /* the wall's own material (not the ground at its foot, not a roof) */
    uint32_t c = FPX(fx[i], k) & 0xFFFFFF; if (dark_px(FPX(fx[i], k))) continue; int found = 0;
    for (int q = 0; q < npal && !found; q++) found = pal[q] == c; if (!found && npal < NPAL) pal[npal++] = c; }
  /* side walls / wall tops: not walkable, not a face, a face colour, part of a wall area (not a thin line);
     raised to the faces' usual height here (12..40 px), so walls read as solid blocks */
  { int hs = 0, hn = 0; for (int i = 0; i < nf; i++) if (fh[i] > 0) { hs += fh[i]; hn++; } rimh = hn ? hs / hn : 24; if (rimh > 40) rimh = 40; if (rimh < 12) rimh = 12; }
  static uint8_t rm[UT_H / 2][UT_W / 2]; memset(rm, 0, sizeof rm);
  /* behind a standing front (north of it in the same column) is its roof / the scenery behind: never a side wall */
  static int16_t behind[UT_W / 2]; for (int x = 0; x < WW; x++) behind[x] = -1;
  for (int i = 0; i < nf; i++) if (fh[i] > 0 && ffoot[i] > behind[fx[i]]) behind[fx[i]] = ffoot[i];
  for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
    if (wwalk[y][x] || wused[y][x] || y < behind[x]) continue;
    uint32_t p = FPX(x, y); if (dark_px(p) || (FLOORCOL(p) && cur_area != AREA_RUINS)) continue; uint32_t c = p & 0xFFFFFF; int found = 0;   /* never what you walk on (the Ruins: their own top / water rules) */
    for (int q = 0; q < npal && !found; q++) found = pal[q] == c; if (!found) continue;
    int n = 0; for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { int X = x + dx, Y = y + dy;
      n += X < 0 || Y < 0 || X >= WW || Y >= WH || (!wwalk[Y][X] && !dark_px(FPX(X, Y))); }
    if (n >= 18) rm[y][x] = 1;
  }
  /* gaps inside such a wall (mortar between bricks, outlines, colours shared with the floor) are part of it when wall
     closes them in on both sides: raised too (no posts and holes) */
  for (int pass = 0; pass < 2; pass++) for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
    if (rm[y][x] || wwalk[y][x] || wused[y][x] || !(FPX(x, y) >> 24) || y < behind[x]) continue;
    int l = 0, r = 0, u = 0, d = 0;
    for (int k = 1; k <= 4; k++) { if (x - k >= 0 && rm[y][x - k]) l = 1; if (x + k < WW && rm[y][x + k]) r = 1; if (y - k >= 0 && rm[y - k][x]) u = 1; if (y + k < WH && rm[y + k][x]) d = 1; }
    if ((l && r) || (u && d)) rm[y][x] = 2;
  }
  /* the wall's top: the picture above a standing face (up to the dark void) lies on top of it, at its height, or rising
     toward the back for a roof (0.6 px up per row back); a lower height never replaces a higher one */
  static uint8_t ch[UT_H / 2][UT_W / 2]; memset(ch, 0, sizeof ch);
  for (int i = 0; i < nf; i++) { if (fh[i] <= 0) continue; int x = fx[i], top = ffoot[i] - fh[i], last = ffoot[i] - (fcap[i] > fh[i] ? fcap[i] : fh[i]);
    if (last < top - 48) last = top - 48;                     /* a roof / top goes back so far at most (not the ground behind) */
    for (int k = last; k < top; k++) { if (k < 0 || wused[k][x] || wwalk[k][x]) continue;
      int hh = fh[i] + (sslope[i] ? (top - k) * 6 / 10 : 0); if (hh > 255) hh = 255; if (hh < 1) hh = 1;
      if (ch[k][x] < hh) ch[k][x] = (uint8_t)hh; } }
  nr = 0;
  for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if ((ch[y][x] || rm[y][x]) && nr < NR) {
    rx[nr] = (int16_t)x; ry[nr] = (int16_t)y; rh[nr] = (uint8_t)(ch[y][x] > rimh ? ch[y][x] : rimh); nr++; }
  if (cur_area == AREA_RUINS) {
    /* the general side-wall pixels (brick areas you can't walk on) are kept for rule 3 below; the Ruins draw them their way */
    static int16_t brx[NR], bry[NR]; int nbr = nr < NR ? nr : NR; memcpy(brx, rx, sizeof(int16_t) * nbr); memcpy(bry, ry, sizeof(int16_t) * nbr);
    nr = 0;
    /* the brick texture of this view (the longest straight brick wall in it): every side of a wall box that the flat
       picture doesn't show is dressed with it, continued along the wall so the bricks line up */
    int rx0 = -1, rlen = 0;
    { int i = 0; while (i < nf) { if (fh[i] < 16 || fgate[i]) { i++; continue; } int j = i;
        while (j + 1 < nf && fx[j + 1] == fx[j] + 1 && abs(ffoot[j + 1] - ffoot[j]) <= 1 && fh[j + 1] >= 16 && !fgate[j + 1]) j++;
        if (j - i + 1 > rlen) { rlen = j - i + 1; rx0 = i; } i = j + 1; } }
    if (rtex_room != S.room && rlen >= 32) {   /* first good brick wall seen in this room: keep its texture */
      rtw = rlen < RTW ? rlen : RTW; rth = 0; rtex_x0 = fx[rx0] + V->xv;
      for (int c = 0; c < rtw; c++) { int i = rx0 + c; if (fh[i] > rth) rth = fh[i]; }
      if (rth > RTH) rth = RTH;
      int dk = 0; for (int c = 0; c < rtw; c++) { int i = rx0 + c; for (int k = 0; k < rth; k++) { uint32_t p = FPX(fx[i], ffoot[i] - 1 - (k % fh[i])); rtex[k][c] = p; dk += dark_px(p); } }
      if (getenv("UT_WALLDBG")) fprintf(stderr, "room texture: %d x %d from x %d, dark %d\n", rtw, rth, fx[rx0], dk);
      if (dk * 10 < rtw * rth * 4) rtex_room = S.room; }   /* a dark picture (the room still fading in) is not kept: taken again later */
    if (rtex_room != S.room) rtw = 0;
#define TEXCOL(u, k) rtex[(k) % rth][(((u) - rtex_x0) % rtw + rtw) % rtw]   /* u = room coordinate along the side */
    /* 1. the pink tops: the band right above a brick wall is that wall's lid (at its height, moved forward to sit on
          it); tops joined to it share it; a top with no wall under it is a short pink wall */
    static int16_t lh[UT_H / 2][UT_W / 2], lsh[UT_H / 2][UT_W / 2], lsx[UT_H / 2][UT_W / 2], lsf[UT_H / 2][UT_W / 2];
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) lh[y][x] = -1;
    int sp = 0;
    static uint8_t tm[UT_H / 2][UT_W / 2];
    /* tops are plain bands: a pixel belongs if plain top colour surrounds it (5 x 31 lying or 31 x 5 standing) or it lies
       within 3 px of such a pixel (the band's edges); brick walls in the same pink always have lines in them */
    static uint8_t pl[UT_H / 2][UT_W / 2];
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
      int ok = 0;
      if (ruins_topc(FPX(x, y))) for (int o = 0; o < 2 && !ok; o++) { int ry = o ? 15 : 2, rx2 = o ? 2 : 15, good = 1;   /* 5 x 31 lying or 31 x 5 standing */
        for (int r = y - ry; r <= y + ry && good; r++) for (int c = x - rx2; c <= x + rx2 && good; c++)
          if (r < 0 || c < 0 || r >= WH || c >= WW || !ruins_topc(FPX(c, r))) good = 0;
        ok = good; }
      pl[y][x] = (uint8_t)ok; }
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
      int near = 0; if (ruins_topc(FPX(x, y))) for (int r = y - 3; r <= y + 3 && !near; r++) for (int c = x - 3; c <= x + 3; c++) if (r >= 0 && c >= 0 && r < WH && c < WW && pl[r][c]) { near = 1; break; }
      tm[y][x] = near && !wwalk[y][x] && !wwat[y][x] && !wused[y][x]; }
#define ISTOP(x, y) ((x) >= 0 && (y) >= 0 && (x) < WW && (y) < WH && tm[y][x])
    for (int i = 0; i < nf; i++) { if (fh[i] <= 0 || fgate[i]) continue; int t = ffoot[i] - fh[i];
      for (int r = t - 1; r >= t - 3; r--) if (ISTOP(fx[i], r) && lh[r][fx[i]] < 0) { lh[r][fx[i]] = fh[i]; lsh[r][fx[i]] = fh[i]; lsx[r][fx[i]] = fx[i]; lsf[r][fx[i]] = ffoot[i]; wstack[sp++] = r * WW + fx[i]; break; } }
    /* a lid only covers the band right above its wall: up to 14 rows above the wall's top and at most 10 px past the
       wall's ends (the corner). Bands running on from there (down the sides, along the south edge) stay short walls:
       nothing tall on the south side of a map (Itamar's note, Build 6) */
    static uint8_t gcol[UT_W / 2]; memset(gcol, 0, sizeof gcol); for (int i = 0; i < nf; i++) if (fgate[i] && fh[i] > 0) gcol[fx[i]] = 1;   /* door columns: no lid */
    while (sp) { int j = wstack[--sp], x = j % WW, y = j / WW; const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };
      for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (!ISTOP(X, Y) || lh[Y][X] >= 0 || gcol[X]) continue;
        int wtop = lsf[y][x] - lh[y][x];
        if (Y >= wtop || Y < wtop - 14 || abs(X - lsx[y][x]) > 10) continue;
        lh[Y][X] = lh[y][x]; lsh[Y][X] = lsh[y][x]; lsx[Y][X] = lsx[y][x]; lsf[Y][X] = lsf[y][x]; wstack[sp++] = Y * WW + X; } }
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
      if (!ISTOP(x, y)) continue;
      if (lh[y][x] >= 0) {
        int h = lh[y][x], ty = y + lsh[y][x]; if (ty >= WH) ty = WH - 1;
        ex_add(x, ty, h, -4, x, y, 0);                                                  /* the lid, flat on the box */
        int open_l = !ISTOP(x - 1, y) || lh[y][x - 1] < 0, open_r = !ISTOP(x + 1, y) || lh[y][x + 1] < 0, open_b = !ISTOP(x, y - 1) || lh[y - 1][x] < 0;
        if ((open_l || open_r || open_b) && rtw > 0) for (int k = 0; k < h; k++)   /* box ends / back: the room's brick */
          ex_addc(x, ty, k, -6, TEXCOL(open_b && !open_l && !open_r ? x + V->xv : ty + V->yv, k));
      } else { ex_add(x, y, RUINS_LOW - 1, -2, x, y, 0); ex_add(x, y, RUINS_LOW, -4, x, y, 0); }   /* a short wall: smooth pink all over */
      wused[y][x] = 2;
    }
    /* 3. brick side walls (the brick strips along a room's sides, ruins1): solid walls at the walls' height, their own
          bricks on top, the room's brick texture on every side you can see */
    { static uint8_t bm[UT_H / 2][UT_W / 2]; memset(bm, 0, sizeof bm);
      for (int i = 0; i < nbr; i++) { int x = brx[i], y = bry[i]; if (!tm[y][x] && !wwat[y][x] && !wused[y][x]) bm[y][x] = 1; }
      { static uint8_t bt[UT_H / 2][UT_W / 2];   /* solid areas only: a thin strip (a channel's edge, an outline) is no wall */
        for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) { int n = 0; if (bm[y][x]) for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { int X = x + dx, Y = y + dy; n += X >= 0 && Y >= 0 && X < WW && Y < WH && bm[Y][X]; } bt[y][x] = n >= 20; }
        for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (bm[y][x] && !bt[y][x]) { int keep = 0;   /* edges of a solid area stay */
          for (int dy = -2; dy <= 2 && !keep; dy++) for (int dx = -2; dx <= 2; dx++) { int X = x + dx, Y = y + dy; if (X >= 0 && Y >= 0 && X < WW && Y < WH && bt[Y][X]) { keep = 1; break; } }
          if (!keep) bm[y][x] = 0; } }
      /* each brick area by itself: tall only as a side strip (floor beside it, east or west, and 40+ px long); floor north
         of it = the south side of the map: short; neither: stays flat */
      static int16_t lab[UT_H / 2][UT_W / 2]; static uint8_t hgt[4096]; int nl = 0;
      for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) lab[y][x] = -1;
      for (int y0 = 0; y0 < WH; y0++) for (int x0 = 0; x0 < WW; x0++) { if (!bm[y0][x0] || lab[y0][x0] >= 0 || nl >= 4096) continue;
        int sp3 = 0, side = 0, north = 0, ymin = y0, ymax = y0; lab[y0][x0] = (int16_t)nl; wstack[sp3++] = y0 * WW + x0;
        while (sp3) { int j = wstack[--sp3], x = j % WW, y = j / WW; if (y < ymin) ymin = y; if (y > ymax) ymax = y;
          if ((x > 0 && wwalk[y][x - 1]) || (x < WW - 1 && wwalk[y][x + 1])) side++;
          for (int d = 1; d <= 3; d++) if (y - d >= 0 && wwalk[y - d][x]) { north++; break; }
          const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };
          for (int k = 0; k < 4; k++) { int X = nx[k], Y = ny[k]; if (X < 0 || Y < 0 || X >= WW || Y >= WH || !bm[Y][X] || lab[Y][X] >= 0) continue; lab[Y][X] = (int16_t)nl; wstack[sp3++] = Y * WW + X; } }
        hgt[nl] = (uint8_t)(side > north && ymax - ymin >= 40 ? (rimh > 40 ? 40 : rimh) : north > 0 ? RUINS_LOW : 0); nl++; }
      for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) { if (!bm[y][x]) continue;
        int h = lab[y][x] >= 0 ? hgt[lab[y][x]] : 0; if (h <= 0) continue;
        ex_add(x, y, h, -4, x, y, 0);
        int on = y == 0 || !bm[y - 1][x], os = y == WH - 1 || !bm[y + 1][x], ow = x == 0 || !bm[y][x - 1], oe = x == WW - 1 || !bm[y][x + 1];
        if (h == RUINS_LOW) { if (on || os || ow || oe) ex_add(x, y, h - 1, -2, x, y, 0); }   /* short: its own colours */
        else if ((on || os || ow || oe) && rtw > 0) for (int k = 0; k < h; k++) ex_addc(x, y, k, -6, TEXCOL(on || os ? x + V->xv : y + V->yv, k));
        else if (on || os || ow || oe) ex_add(x, y, h - 1, -2, x, y, 1);
        wused[y][x] = 2; } }
    /* the wall ends with the room's own texture, pinned to the room (they slid with the camera before, and an end
       next to a black corridor came out black: Itamar's "invisible" walls) */
    if (rtw > 0) { for (int e = 0; e < nends; e++) { int i = endi[e], dep = fh[i] < WALL_BODY ? fh[i] : WALL_BODY;
        for (int d = 1; d <= dep; d++) for (int k = 0; k < fh[i]; k++) ex_addc(fx[i], ffoot[i] - 1 - d, k, -6, TEXCOL(ffoot[i] - 1 - d + V->yv, k)); }
      nends = 0; }
#undef ISTOP
#undef TEXCOL
    /* 2. water: under the floor, with its banks going down */
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) {
      if (!wwat[y][x]) continue;
      ex_add(x, y, -RUINS_WATER_D, -4, x, y, 0);
      int edge = (x > 0 && !wwat[y][x - 1]) || (x < WW - 1 && !wwat[y][x + 1]) || (y > 0 && !wwat[y - 1][x]) || (y < WH - 1 && !wwat[y + 1][x]);
      if (edge) ex_add(x, y, -RUINS_WATER_D, -7, x, y, 1);
      wused[y][x] = 3;
    }
  }
  for (int e = 0; e < nends; e++) { int i = endi[e], dir = endd[e], dep = fh[i] < WALL_BODY ? fh[i] : WALL_BODY;   /* elsewhere: the picture beside the end */
    for (int d = 1; d <= dep; d++) { int sx = fx[i] - dir * d; if (sx < 0) sx = 0; if (sx >= WW) sx = WW - 1;
      for (int k = 0; k < fh[i]; k++) ex_add(fx[i], ffoot[i] - 1 - d, k, -6, sx, ffoot[i] - 1 - k, 0); } }
#undef GROUND
#undef RTOPBAND
#undef FLOORCOL
#undef FPX
  return 1;
}
static inline uint32_t sp_pic(const LayoutShape *sh, RoomView *V, int X, int Y) {
  int rx = X + V->xv - sh->x, ry = Y + V->yv - sh->y; if (rx < 0) rx = 0; if (ry < 0) ry = 0; if (rx >= sh->w) rx = sh->w - 1; if (ry >= sh->h) ry = sh->h - 1;
  return sh->pic[ry * sh->w + rx]; }
/* the editor's shapes, drawn over the view (cov: which shape owns each pixel) */
static uint32_t dim(uint32_t p, int pc) { return (((p >> 16) & 255) * pc / 100) << 16 | (((p >> 8) & 255) * pc / 100) << 8 | ((p & 255) * pc / 100); }
static void layout_emit(const LayoutRoom *LR, RoomView *V, uint32_t *F, int16_t cov[UT_H / 2][UT_W / 2], uint8_t wused[UT_H / 2][UT_W / 2]) {
  enum { WW = UT_W / 2, WH = UT_H / 2 };
#define FP(x, y) F[((y) * 2) * UT_W + (x) * 2]
#define OWN(x, y, si) ((x) >= 0 && (y) >= 0 && (x) < WW && (y) < WH && cov[y][x] == (si) + 1)
  for (int si = 0; si < LR->nshape; si++) { LayoutShape *sh = (LayoutShape *)&LR->shape[si];
    int x0 = sh->x - V->xv, y0 = sh->y - V->yv, x1 = x0 + sh->w - 1, y1 = y0 + sh->h - 1;
    if (x1 < 0 || y1 < 0 || x0 >= WW || y0 >= WH) continue;
    /* its texture (the eyedropper): taken once while that part of the room is on screen, then kept */
    if (!layout_pf_ok && sh->tw > 0 && sh->th > 0 && !sh->tex_ok) { int ax = sh->tx - V->xv, ay = sh->ty - V->yv;   /* 8.6: off - the live picture has the edits in it; layout_prefetch takes textures from the original */
      if (ax >= 0 && ay >= 0 && ax + sh->tw <= WW && ay + sh->th <= WH) { if (!sh->tex) sh->tex = malloc(sizeof(uint32_t) * sh->tw * sh->th);
        for (int k = 0; k < sh->th; k++) for (int u = 0; u < sh->tw; u++) sh->tex[k * sh->tw + u] = FP(ax + u, ay + k) & 0xFFFFFF;
        sh->tex_ok = 1; } }
#define TEX(u, k, dflt) (sh->tex_ok ? sh->tex[(((k) % sh->th + sh->th) % sh->th) * sh->tw + (((u) % sh->tw) + sh->tw) % sh->tw] : (dflt))
    /* a moved shape carries its own picture (taken where it came from) */
#define SP(X_, Y_) (sh->pic_ok ? sp_pic(sh, V, (X_), (Y_)) : FP(X_, Y_))
    int t = sh->type;
    if (t == L_FLAT || t == L_PAINT || t == L_CLEAR || t == L_FIGURE || t == L_BLACK) continue;   /* (Black = recolour, in layout_paint) */
    if (t == L_STAND && fabsf(sh->rot) > 0.01f) {   /* 8.4: a spun wall - turned on the floor round the middle of its foot */
      const int foot = y1 + 1, w = sh->w, dep = sh->depth > 0 ? sh->depth : sh->h < WALL_BODY ? sh->h : WALL_BODY, L = sh->lift;
      const double a = sh->rot * M_PI / 180, ca = cos(a), sa = sin(a), px = x0 + w * 0.5, py = foot - 0.5;
      static int topof[512]; const int nw = w < 512 ? w : 512;
      for (int u = 0; u < nw; u++) { int x = x0 + u; topof[u] = -1;   /* its picture: the shape's own area, as usual */
        for (int k = y0 < 0 ? 0 : y0; k <= y1 && k < WH && x >= 0 && x < WW; k++) if (OWN(x, k, si)) { if (topof[u] < 0) topof[u] = k; wused[k][x] = 1; } }
      double bx0 = 1e9, by0 = 1e9, bx1 = -1e9, by1 = -1e9;
      for (int c = 0; c < 4; c++) { double lx = (c & 1) ? w * 0.5 : -w * 0.5, ly = (c & 2) ? -(dep + 1.0) : 0.5;
        double qx = px + lx * ca - ly * sa, qy = py + lx * sa + ly * ca;
        if (qx < bx0) bx0 = qx; if (qx > bx1) bx1 = qx; if (qy < by0) by0 = qy; if (qy > by1) by1 = qy; }
      for (int Y = (int)floor(by0); Y <= (int)ceil(by1); Y++) for (int X = (int)floor(bx0); X <= (int)ceil(bx1); X++) {
        if (X < 0 || Y < 0 || X >= WW || Y >= WH) continue;
        double qx = X + 0.5 - px, qy = Y + 0.5 - py, lx = qx * ca + qy * sa, ly = -qx * sa + qy * ca;   /* into the wall */
        double uu = lx + w * 0.5, vv = -ly + 0.5; if (uu < 0 || uu >= nw || vv < 0 || vv >= dep + 1) continue;
        int u = (int)uu, v = (int)vv, x = x0 + u, top = topof[u]; if (top < 0) continue;
        if (v == 0) {   /* the front: the picture's column standing up */
          for (int k = top; k < foot; k++) { if (x < 0 || x >= WW || k < 0 || k >= WH || lclear[k][x]) continue;
            uint32_t p = SP(x, k); if (p >> 24) wall_add(X, Y, foot - 1 - k + L, -6, p & 0xFFFFFF, 1); }
          continue; }
        int lit = top; while (lit < foot - 1 && dark_px(SP(x, lit))) lit++;
        uint32_t bc = dim(SP(x, lit), 75) & 0xFFFFFF;
        if (v >= dep || u == 0 || u == nw - 1) {   /* its back and its ends: the texture (or its colour), the whole height */
          wall_back = 1;
          for (int k = 0; k < foot - top; k++) wall_add(X, Y, L + k, -6, sh->tex_ok ? TEX(v >= dep ? sh->x + u : v, foot - top - 1 - k, 0) & 0xFFFFFF : bc, 1);
          wall_back = 0; }
        else wall_add(X, Y, L + foot - top - 1, -6, bc, 1); }   /* inside: its top */
      continue; }
    if ((t == L_STAND || t == L_BLACK) && sh->lift) {   /* moved up / down: drawn as pixels at their own height */
      int foot = y1 + 1, dep = sh->depth > 0 ? sh->depth : sh->h < WALL_BODY ? sh->h : WALL_BODY, L = sh->lift;
      for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < WW; x++) { int top = -1, any = 0;
        for (int k = y0 < 0 ? 0 : y0; k <= y1 && k < WH; k++) { if (!OWN(x, k, si)) continue; if (top < 0) top = k; any = 1;
          if (lclear[k][x]) continue;
          uint32_t p = SP(x, k); wall_add(x, foot - 1, foot - 1 - k + L, -6, t == L_BLACK ? 0 : ((p >> 24) ? p & 0xFFFFFF : 0), 1); wused[k][x] = 1; }
        if (!any) continue;
        int lit = top; while (lit < foot - 1 && dark_px(SP(x, lit))) lit++;
        uint32_t bc = t == L_BLACK ? 0 : dim(SP(x, lit), 75) & 0xFFFFFF;
        if (sh->tex_ok && t != L_BLACK) {   /* textured: its back, and its ends, level by level */
          wall_back = 1;
          for (int k = 0; k < foot - top; k++) wall_add(x, foot - 1 - dep, L + k, -6, TEX(sh->x + x - x0, foot - top - 1 - k, 0) & 0xFFFFFF, 1);
          if (x == x0 || x == x1) for (int d = 1; d < dep; d++) for (int k = 0; k < foot - top; k++) wall_add(x, foot - 1 - d, L + k, -6, TEX(d, foot - top - 1 - k, 0) & 0xFFFFFF, 1);
          wall_back = 0;
          for (int d = 1; d < dep; d++) wall_add(x, foot - 1 - d, L + foot - top - 1, -6, bc, 1); }   /* its top */
        else for (int d = 1; d <= dep; d++) wall_add(x, foot - 1 - d, L, -6, bc, foot - top); }
      continue; }
    if (t == L_STAND || t == L_BLACK) {   /* the picture stands up from the shape's bottom edge */
      int foot = y1 + 1, dep = sh->depth > 0 ? sh->depth : sh->h < WALL_BODY ? sh->h : WALL_BODY;
      for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < WW; x++) { int top = -1;
        for (int k = y0 < 0 ? 0 : y0; k <= y1 && k < WH; k++) { if (!OWN(x, k, si)) continue; if (top < 0) top = k;
          if (lclear[k][x]) continue;
          uint32_t p = SP(x, k); wall_add(x, k, foot, t == L_BLACK ? -5 : -1, t == L_BLACK ? 0 : ((p >> 24) ? p : 0), 255); wused[k][x] = 1; }
        if (top < 0) continue;
        int lit = top; while (lit < foot - 1 && dark_px(SP(x, lit))) lit++;   /* its body's colour: not the black outline row on top */
        if (t == L_STAND) wall_add(x, top, foot, -3, dim(SP(x, lit), 75), dep);
        wall_back = 1;
        if (t == L_STAND && sh->tex_ok) for (int k = 0; k < foot - top; k++)   /* its back: the texture too */
          wall_add(x, foot - 1 - dep, k, -6, TEX(sh->x + x - x0, foot - top - 1 - k, 0) & 0xFFFFFF, 1);
        if (x == x0 || x == x1) for (int d = 1; d <= dep; d++) for (int k = 0; k < foot - top; k++)   /* its ends: the texture */
          wall_add(x, foot - 1 - d, k, -6, t == L_BLACK ? 0 : TEX(sh->y + sh->h - 1 - d, k, SP(x, foot - 1 - k > 0 ? foot - 1 - k : 0) & 0xFFFFFF), 1);
        wall_back = 0; }
      continue; }
    if (t == L_RAISE) {   /* a box at the chosen height, the picture on top, its sides textured */
      int h = sh->hgt;
      for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < WH; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < WW; x++) { if (!OWN(x, y, si)) continue;
        if (lclear[y][x]) continue;
        uint32_t p = SP(x, y); wall_add(x, y, h, -4, p & 0xFFFFFF, 1); wused[y][x] = 2;
        int edge = !OWN(x - 1, y, si) || !OWN(x + 1, y, si) || !OWN(x, y - 1, si) || !OWN(x, y + 1, si);
        if (!edge) { if (h > 1) wall_add(x, y, h - 1, -2, dim(p, 85), 1); continue; }
        for (int k = 0; k < h; k++) wall_add(x, y, k, -6, TEX(OWN(x, y - 1, si) && OWN(x, y + 1, si) ? sh->y + y - y0 : sh->x + x - x0, k, dim(p, 85)), 1); }
      continue; }
    /* 8.7: Lowers touching / overlapping Lowers (Uppers: Uppers) of the same height are one: no banks between them */
#define SAME(X_, Y_) ((X_) >= 0 && (Y_) >= 0 && (X_) < WW && (Y_) < WH && cov[Y_][X_] && LR->shape[cov[Y_][X_] - 1].type == t && LR->shape[cov[Y_][X_] - 1].hgt == sh->hgt)
    if (t == L_UPPER) {   /* Lower the other way: above the floor, its banks going up (Lower's shade) */
      int d = sh->hgt;
      for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < WH; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < WW; x++) { if (!OWN(x, y, si)) continue;
        if (lclear[y][x]) continue;
        uint32_t p = SP(x, y); wall_add(x, y, d, -4, p & 0xFFFFFF, 1); wused[y][x] = 2;
        if (!SAME(x - 1, y) || !SAME(x + 1, y) || !SAME(x, y - 1) || !SAME(x, y + 1)) {
          if (sh->tex_ok) { int u = SAME(x, y - 1) && SAME(x, y + 1) ? sh->y + y - y0 : sh->x + x - x0;   /* along the side */
            for (int k = 0; k < d; k++) wall_add(x, y, k, -6, TEX(u, d - 1 - k, 0) & 0xFFFFFF, 1); }
          else wall_add(x, y, 0, -6, dim(p, 60) & 0xFFFFFF, d); }
        else if (d > 1) wall_add(x, y, d - 1, -2, dim(p, 60), 1); }
      continue; }
    if (t == L_LOWER) {   /* under the floor, its banks going down */
      int d = sh->hgt;
      for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < WH; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < WW; x++) { if (!OWN(x, y, si)) continue;
        if (lclear[y][x]) continue;
        uint32_t p = SP(x, y); wall_add(x, y, -d, -4, p & 0xFFFFFF, 1); wused[y][x] = 3;
        if (!SAME(x - 1, y) || !SAME(x + 1, y) || !SAME(x, y - 1) || !SAME(x, y + 1)) {
          if (sh->tex_ok) for (int k = -d; k < 0; k++) wall_add(x, y, k, -6, TEX(sh->x + x - x0 + y, -1 - k, 0) & 0xFFFFFF, 1);   /* textured: down its whole depth */
          else wall_add(x, y, -d, -7, dim(p, 60), 1); } }
#undef SAME
      continue; }
  }
#undef SP
#undef TEX
#undef OWN
#undef FP
}
/* placed textures (the editor's right-drag): the shape's area of the picture takes the texture, repeated */
static void layout_paint(const LayoutRoom *LR, RoomView *V) {
  enum { WW = UT_W / 2, WH = UT_H / 2 }; uint32_t *F = planes[UT_PL_FLOOR];
  memset(lclear, 0, sizeof lclear);
  /* see-through: every surface of the picture there is gone (floor, background, the top layer) - the real room shows */
  for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si]; if (sh->type != L_CLEAR) continue;
    for (int y = sh->y; y < sh->y + sh->h; y++) { int vy = y - V->yv; if (vy < 0 || vy >= WH) continue;
      for (int x = sh->x; x < sh->x + sh->w; x++) { int vx = x - V->xv; if (vx < 0 || vx >= WW) continue;
        lclear[vy][vx] = 1; int j = (vy * 2) * UT_W + vx * 2;
        for (int pl = 0; pl < UT_PL_COUNT; pl++) if (pl == UT_PL_FLOOR || pl == UT_PL_BACK || pl == UT_PL_TOP) { uint32_t *P = planes[pl]; P[j] = P[j + 1] = P[j + UT_W] = P[j + UT_W + 1] = 0; } } } }
  for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si];   /* Black: the picture recoloured black */
    if (sh->type != L_BLACK) continue;
    for (int y = sh->y; y < sh->y + sh->h; y++) { int vy = y - V->yv; if (vy < 0 || vy >= WH) continue;
      for (int x = sh->x; x < sh->x + sh->w; x++) { int vx = x - V->xv; if (vx < 0 || vx >= WW) continue;
        int j = (vy * 2) * UT_W + vx * 2; F[j] = F[j + 1] = F[j + UT_W] = F[j + UT_W + 1] = 0xFF000000u;
        lclear[vy][vx] = 0; } } }   /* Black shows even where it was see-through */
  for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si]; if (sh->type != L_PAINT || !sh->tex_ok) continue;
    if (sh->cw > 0) {   /* 8.3 Copier paste: each pixel of its (turned) box takes the pixel from the same spot of the (turned) source box */
      const double ad = sh->drot * M_PI / 180, as = sh->srot * M_PI / 180, cd = cos(ad), sd = sin(ad), cs = cos(as), ss = sin(as);
      for (int y = sh->y; y < sh->y + sh->h; y++) { int vy = y - V->yv; if (vy < 0 || vy >= WH) continue;
        for (int x = sh->x; x < sh->x + sh->w; x++) { int vx = x - V->xv; if (vx < 0 || vx >= WW) continue;
          double qx = x + 0.5 - sh->dcx, qy = y + 0.5 - sh->dcy, lx = qx * cd + qy * sd, ly = -qx * sd + qy * cd;   /* into the box */
          if (lx < -sh->cw * 0.5 || lx >= sh->cw * 0.5 || ly < -sh->ch * 0.5 || ly >= sh->ch * 0.5) continue;
          int u = (int)floor(sh->scx + lx * cs - ly * ss) - sh->tx, w = (int)floor(sh->scy + lx * ss + ly * cs) - sh->ty;   /* from the source */
          if (u < 0 || w < 0 || u >= sh->tw || w >= sh->th) continue;
          uint32_t c = 0xFF000000u | sh->tex[w * sh->tw + u]; int j = (vy * 2) * UT_W + vx * 2;
          F[j] = F[j + 1] = F[j + UT_W] = F[j + UT_W + 1] = c; } }
      continue; }
    for (int y = sh->y; y < sh->y + sh->h; y++) { int vy = y - V->yv; if (vy < 0 || vy >= WH) continue;
      for (int x = sh->x; x < sh->x + sh->w; x++) { int vx = x - V->xv; if (vx < 0 || vx >= WW) continue;
        uint32_t c = 0xFF000000u | sh->tex[((y - sh->y) % sh->th) * sh->tw + (x - sh->x) % sh->tw]; int j = (vy * 2) * UT_W + vx * 2;
        F[j] = F[j + 1] = F[j + UT_W] = F[j + UT_W + 1] = c; } } }
}
/* the editor's "Pop out" brush: the painted part of the picture stands up as a voxel figure, like the characters -
   each connected patch is one figure, standing on its lowest row */
/* Build 12 (Itamar): in these rooms the text boxes go above the Pop outs - how tall the tallest one stands (game px) */
static int panel_lift_px;
int ut_panel_lift(void) { return panel_lift_px > fig_lift_px ? panel_lift_px : fig_lift_px; }
static int room_lifts_panels(void) {
  if (S.room < 0) return 0; const char *n = D.room[S.room].name;
  return !strcmp(n, "room_outsideworld") || !strcmp(n, "room_water_onionsan");
}
static void layout_figures(const LayoutRoom *LR, RoomView *V) {
  enum { WW = UT_W / 2, WH = UT_H / 2, APP_MAX = 40000 };   /* APP_MAX = hologram.gd VOXEL_MAX: blocks past it are never drawn */
  static uint8_t fm[UT_H / 2][UT_W / 2], bgk[UT_H / 2][UT_W / 2]; static int16_t lab[UT_H / 2][UT_W / 2]; static int stk[UT_W / 2 * UT_H / 2], cmp[UT_W / 2 * UT_H / 2];
  int any = 0; memset(fm, 0, sizeof fm); panel_lift_px = 0;
  for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si]; if (sh->type != L_FIGURE) continue;
    for (int y = sh->y - V->yv; y < sh->y + sh->h - V->yv; y++) if (y >= 0 && y < WH) for (int x = sh->x - V->xv; x < sh->x + sh->w - V->xv; x++) if (x >= 0 && x < WW) { fm[y][x] = 1; any = 1; } }
  if (!any) return;
  uint32_t *F = planes[UT_PL_FLOOR]; int ng = 0;
#define LF_PIX(x_, y_, out_) do { int i_ = ((y_) * 2) * UT_W + (x_) * 2; uint32_t p_ = F[i_]; \
    for (int s_ = LR->nshape - 1; s_ >= 0; s_--) { const LayoutShape *h_ = &LR->shape[s_]; \
      if (h_->type != L_FIGURE || !h_->pic_ok) continue; int rx_ = (x_) + V->xv - h_->x, ry_ = (y_) + V->yv - h_->y; \
      if (rx_ >= 0 && ry_ >= 0 && rx_ < h_->w && ry_ < h_->h) { p_ = h_->pic[ry_ * h_->w + rx_]; break; } } (out_) = p_; } while (0)
  /* 8.11: the room's black background inside a Pop out is not part of it (Snowdin: a huge black slab stood up). Black
     that is thick (5x5 all black) is background, plus 2 pixels around it; thin black lines (outlines) stay. */
  { static uint8_t blk[UT_H / 2][UT_W / 2]; memset(blk, 0, sizeof blk); memset(bgk, 0, sizeof bgk);
    for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (fm[y][x]) { uint32_t p; LF_PIX(x, y, p);
      blk[y][x] = !(p >> 24) || (((p >> 16) & 255) < 12 && ((p >> 8) & 255) < 12 && (p & 255) < 12); }
    for (int y = 2; y < WH - 2; y++) for (int x = 2; x < WW - 2; x++) { if (!blk[y][x]) continue; int all = 1;
      for (int dy = -2; dy <= 2 && all; dy++) for (int dx = -2; dx <= 2; dx++) if (!blk[y + dy][x + dx]) { all = 0; break; }
      if (all) bgk[y][x] = 1; }
    for (int pass = 0; pass < 2; pass++) { static uint8_t nb[UT_H / 2][UT_W / 2]; memcpy(nb, bgk, sizeof nb);
      for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (blk[y][x] && !bgk[y][x]) {
        for (int d = 0; d < 9; d++) { int X = x + d % 3 - 1, Y = y + d / 3 - 1; if (X >= 0 && Y >= 0 && X < WW && Y < WH && bgk[Y][X]) { nb[y][x] = 1; break; } } }
      memcpy(bgk, nb, sizeof nb); } }
  for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) lab[y][x] = -1;
  for (int y0 = 0; y0 < WH; y0++) for (int x0 = 0; x0 < WW; x0++) { if (!fm[y0][x0] || lab[y0][x0] >= 0 || ng >= 900) continue;
    int sp = 0, nc = 0, foot = y0, n0 = vox_n, g = 3000 + ng++; lab[y0][x0] = (int16_t)g; stk[sp++] = y0 * WW + x0;
    while (sp) { int j = stk[--sp], x = j % WW, y = j / WW; cmp[nc++] = j;
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int X = x + dx, Y = y + dy;
        if (X < 0 || Y < 0 || X >= WW || Y >= WH || !fm[Y][X] || lab[Y][X] >= 0) continue; lab[Y][X] = (int16_t)g; stk[sp++] = Y * WW + X; } }
    for (int k = 0; k < nc; k++) { int y = cmp[k] / WW; if (!bgk[y][cmp[k] % WW] && y > foot) foot = y; }
    /* 8.11: bottom row first; past the app's block limit the rest stays flat in the picture (it used to be taken out of
       the picture and never drawn: holes) */
    { static int rc[UT_H / 2 + 1]; memset(rc, 0, sizeof rc);   /* by row, bottom first (counting sort into stk) */
      for (int k = 0; k < nc; k++) rc[WH - 1 - cmp[k] / WW + 1]++;
      for (int r = 1; r <= WH; r++) rc[r] += rc[r - 1];
      for (int k = 0; k < nc; k++) stk[rc[WH - 1 - cmp[k] / WW]++] = cmp[k]; }
    for (int k = 0; k < nc; k++) { int y = stk[k] / WW, x = stk[k] % WW;
      if (bgk[y][x] || lclear[y][x] || vox_n >= APP_MAX || vox_n >= VOX_LIST) continue;
      uint32_t p; LF_PIX(x, y, p); if (!(p >> 24)) continue;
      int i = (y * 2) * UT_W + x * 2; UtVoxel *v = &vox_list[vox_n++]; v->x = (int16_t)x; v->y = (int16_t)y; v->group = (int16_t)g;
      v->r = (p >> 16) & 255; v->g = (p >> 8) & 255; v->b = p & 255; v->a = 255; F[i] = F[i + 1] = F[i + UT_W] = F[i + UT_W + 1] = 0; }
    for (int i = n0; i < vox_n; i++) { vox_list[i].foot = (int16_t)foot; if (room_lifts_panels() && foot - vox_list[i].y + 1 > panel_lift_px) panel_lift_px = foot - vox_list[i].y + 1; } }
#undef LF_PIX
}
static void walls_build(void) {
  panel_lift_px = 0;
  enum { WW = UT_W / 2, WH = UT_H / 2 };
  wall_n = 0; wall_ln = 0; wall_back = 0;
  if (!walls_on || !S.views_enabled) return;
  const LayoutRoom *LR = layout_for(S.room >= 0 ? D.room[S.room].name : NULL);      /* the editor's layout for this room */
  if (room_area() == AREA_INTERIOR && !LR) return;                                  /* interiors stay flat */
  RoomView *V = NULL; for (int v = 0; v < 8; v++) if (S.view[v].enabled && S.view[v].wv > 0) { V = &S.view[v]; break; }
  if (!V || V->wv != WW || V->hv != WH || V->wp != UT_W || V->hp != UT_H) return;   /* the usual 320x240 view only */
  if (layout_prefetching) { if (LR && layout_prefetching == 1) layout_paint(LR, V); return; }   /* taking a picture: no walls; 2 = a texture: the original picture */
  static int obj_pl = -2; if (obj_pl == -2) obj_pl = find_object("obj_mainchara");
  Inst *pl = NULL; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == obj_pl) { pl = S.inst[i]; break; }
  if (LR) { layout_paint(LR, V); layout_figures(LR, V); }   /* placed textures first: the walls take their colours from the picture */
  int autow = auto_walls && pl && (!LR || LR->keep_auto) && room_area() != AREA_INTERIOR;
  if (!autow) { nf = nr = 0; nex = 0; wkey_room = -1; }
  if (!autow && !LR) return;
  if (autow) {
  /* redo the analysis when the room, the camera or the blockers changed (or the player jumped far) */
  uint32_t sum = 0; int n = 0;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated || !(D.obj[in->obj].wall || D.obj[in->obj].trigger)) continue;
    n++; sum = sum * 31u + (uint32_t)(int)in->x * 7u + (uint32_t)(int)in->y * 13u + (uint32_t)(in->xscale * 64) + (uint32_t)(in->yscale * 4096); }
  if (S.room != wkey_room || V->xv != wkey_x || V->yv != wkey_y || n != wkey_n || sum != wkey_sum || fabs(pl->x - wkey_px) + fabs(pl->y - wkey_py) > 40) {
    if (!walls_analyse(V, pl)) { nf = nr = 0; nex = 0; }
    wkey_room = S.room; wkey_x = V->xv; wkey_y = V->yv; wkey_n = n; wkey_sum = sum; wkey_px = pl->x; wkey_py = pl->y;
  } }
  uint32_t *F = planes[UT_PL_FLOOR];
#define FPX(x, y) F[((y) * 2) * UT_W + (x) * 2]
  /* objects mounted on a standing wall (switches, signs on it): a voxel figure whose base is inside a wall front and
     not on walkable floor is painted onto that front instead (a character's feet are on the floor: it stays a figure) */
  { static uint8_t fm[UT_H / 2][UT_W / 2]; memset(fm, 0, sizeof fm);
    for (int i = 0; i < nf; i++) if (fh[i] > 0) for (int k = ffoot[i] - fh[i]; k < ffoot[i]; k++) if (k >= 0) fm[k][fx[i]] = 1;
    static uint8_t mount[4096]; memset(mount, 0, sizeof mount); int any = 0;
    for (int g = 0; g < 2048; g++) if (grp_wall[g]) { mount[g] = 1; any = 1; }   /* the editor said: on the wall */
    /* 8.5: a figure standing inside one of the editor's Stand up walls (Ruins switches, the marks pointing at them) is
       on that wall: it goes into the wall's picture. Not when the editor said Pop out / Flat for that object. */
    if (LR) for (int i = 0; i < vox_n; i++) { UtVoxel *v = &vox_list[i]; int g = v->group;
      if (g < 0 || g >= 2048 || mount[g] || grp_mode[g] == O_STAND || grp_mode[g] == O_FLAT || v->y != v->foot) continue;
      int rx = v->x + V->xv, ry = v->foot + V->yv;
      for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si];
        if (sh->type == L_STAND && rx >= sh->x && rx < sh->x + sh->w && ry >= sh->y && ry < sh->y + sh->h) { mount[g] = 1; any = 1; break; } } }
    for (int i = 0; i < vox_n; i++) { UtVoxel *v = &vox_list[i]; if (v->group < 0 || v->group >= 4096 || v->y != v->foot) continue;
      if (v->x >= 0 && v->x < WW && v->foot >= 0 && v->foot < WH && fm[v->foot][v->x] && !wwalk[v->foot][v->x]) { mount[v->group] = 1; any = 1; } }
    if (any) { int n = 0;
      for (int i = 0; i < vox_n; i++) { UtVoxel *v = &vox_list[i];
        if (v->group >= 0 && v->group < 4096 && mount[v->group]) {
          if (v->x >= 0 && v->x < WW && v->y >= 0 && v->y < WH) { int j = (v->y * 2) * UT_W + v->x * 2; uint32_t c = 0xFF000000u | (uint32_t)v->r << 16 | (uint32_t)v->g << 8 | v->b;
            F[j] = F[j + 1] = F[j + UT_W] = F[j + UT_W + 1] = c; }
          continue; }
        vox_list[n++] = *v; }
      vox_n = n; } }
  /* the editor's shapes: which shape owns each view pixel (the last one drawn wins); the automatic walls stay out of them */
  static int16_t cov[UT_H / 2][UT_W / 2]; int ncov = 0;
  if (LR && LR->nshape) { memset(cov, 0, sizeof cov);
    for (int si = 0; si < LR->nshape; si++) { const LayoutShape *sh = &LR->shape[si]; if (sh->type == L_PAINT || sh->type == L_BLACK || sh->type == L_CLEAR) continue;   /* colour / see-through only: the walls under them stay theirs */
      for (int y = sh->y - V->yv; y < sh->y + sh->h - V->yv; y++) if (y >= 0 && y < WH) for (int x = sh->x - V->xv; x < sh->x + sh->w - V->xv; x++) if (x >= 0 && x < WW) { cov[y][x] = (int16_t)(si + 1); ncov++; } } }
#define COV(x, y) (ncov && (x) >= 0 && (y) >= 0 && (x) < WW && (y) < WH && cov[y][x])
  memset(wused, 0, sizeof wused);
  for (int i = 0; i < nf; i++) {
    int x = fx[i], foot = ffoot[i], h = fh[i]; if (h <= 0) continue;
    if (ncov) { int c = 0; for (int k = foot - h; k < foot; k++) c += COV(x, k) ? 1 : 0; if (c) continue; }
    if (fgate[i]) {   /* gateway / door: a voxel front, its dark doorway pitch black like the game shows it (never see-through) */
      for (int k = foot - h; k < foot; k++) { uint32_t p = FPX(x, k); wused[k][x] = 1; wall_add(x, k, foot, -5, (p >> 24) ? p : 0, 255); }
      continue; }
    for (int k = foot - h; k < foot; k++) { uint32_t p = FPX(x, k); wall_add(x, k, foot, -1, backdrop && !(p >> 24) ? 0 : p, 255); wused[k][x] = 1; }   /* scenery: solid (black where nothing is drawn) */
    if (fend[i]) continue;   /* an end column: the textured side is its body */
    uint32_t t = FPX(x, foot - h); uint32_t tr = ((t >> 16) & 255) * 3 / 4, tg = ((t >> 8) & 255) * 3 / 4, tb = (t & 255) * 3 / 4;
    wall_add(x, foot - h, foot, -3, tr << 16 | tg << 8 | tb, h < WALL_BODY ? h : WALL_BODY);
  }
  /* raised walls: a body in one even colour per height (their sides read as one wall, not as posts), and the picture
     as a 1 px skin on top (group -4) */
  static uint32_t hsr[256], hsg[256], hsb[256], hsn[256]; memset(hsn, 0, sizeof hsn); memset(hsr, 0, sizeof hsr); memset(hsg, 0, sizeof hsg); memset(hsb, 0, sizeof hsb);
  if (ncov) { int m = 0; for (int i = 0; i < nr; i++) if (!COV(rx[i], ry[i])) { rx[m] = rx[i]; ry[m] = ry[i]; rh[m] = rh[i]; m++; } nr = m; }
  for (int i = 0; i < nr; i++) { uint32_t p = FPX(rx[i], ry[i]); int h = rh[i]; hsr[h] += (p >> 16) & 255; hsg[h] += (p >> 8) & 255; hsb[h] += p & 255; hsn[h]++; }
  for (int i = 0; i < nr;) {   /* body runs: same row, next to each other, same height */
    int x = rx[i], y = ry[i], len = 1;
    while (i + len < nr && ry[i + len] == y && rx[i + len] == x + len && len < 255 && rh[i + len] == rh[i]) len++;
    int h = rh[i], n = hsn[h] ? (int)hsn[h] : 1;
    uint32_t c = (hsr[h] / n * 85 / 100) << 16 | (hsg[h] / n * 85 / 100) << 8 | (hsb[h] / n * 85 / 100);
    if (h > 1) wall_add(x, y, h - 1, -2, c, len);
    i += len;
  }
  for (int i = 0; i < nr;) {   /* skin runs: same row, next to each other, same colour and height */
    int x = rx[i], y = ry[i]; uint32_t c = FPX(x, y) & 0xFFFFFF; int len = 1;
    while (i + len < nr && ry[i + len] == y && rx[i + len] == x + len && len < 255 && rh[i + len] == rh[i] && (FPX(x + len, y) & 0xFFFFFF) == c) len++;
    wall_add(x, y, rh[i], -4, c, len); for (int k = 0; k < len; k++) wused[y][x + k] = 2;
    i += len;
  }
  /* area-rule blocks; flat skins in a row with the same colour and height are joined */
#define EXC(j) (exsx[j] < 0 ? excol[j] : (FPX(exsx[j], exsy[j]) & 0xFFFFFF))
  for (int i = 0; i < nex;) {
    if (COV(exx[i], exy[i]) || (exsx[i] >= 0 && COV(exsx[i], exsy[i]))) { i++; continue; }
    uint32_t c = EXC(i);
    if (exdark[i]) c = (((c >> 16) & 255) * 6 / 10) << 16 | (((c >> 8) & 255) * 6 / 10) << 8 | ((c & 255) * 6 / 10);
    int len = 1;
    if (exg[i] == -6)   /* side pixels: a stack of the same colour is one block */
      while (i + len < nex && len < 255 && exg[i + len] == -6 && exx[i + len] == exx[i] && exy[i + len] == exy[i] && exf[i + len] == exf[i] + len &&
             EXC(i + len) == EXC(i)) len++;
    if (exg[i] == -4 || exg[i] == -2)
      while (i + len < nex && len < 255 && exg[i + len] == exg[i] && exy[i + len] == exy[i] && exx[i + len] == exx[i] + len && exf[i + len] == exf[i] && exdark[i + len] == exdark[i] &&
             EXC(i + len) == EXC(i)) len++;
    wall_add(exx[i], exy[i], exf[i], exg[i], c, exg[i] == -4 || exg[i] == -2 || exg[i] == -6 ? len : 255);
    if (exg[i] == -4) for (int k = 0; k < len; k++) if (exsx[i + k] >= 0) wused[exsy[i + k]][exsx[i + k]] = exf[i] < 0 ? 3 : 2;   /* off the flat floor (3: sunk, see down into it) */
    if (exg[i] == -2) for (int k = 0; k < len; k++) if (exsx[i + k] >= 0 && exsx[i + k] == exx[i + k] && exsy[i + k] == exy[i + k] && !wused[exy[i + k]][exx[i + k]]) wused[exy[i + k]][exx[i + k]] = 2;
    i += len;
  }
  if (ncov) layout_emit(LR, V, F, cov, wused);
#undef COV
  uint32_t *Bk = planes[UT_PL_BACK];
  for (int y = 0; y < WH; y++) for (int x = 0; x < WW; x++) if (wused[y][x]) { int i = (y * 2) * UT_W + x * 2; F[i] = F[i + 1] = F[i + UT_W] = F[i + UT_W + 1] = 0;
    if (wused[y][x] == 3) Bk[i] = Bk[i + 1] = Bk[i + UT_W] = Bk[i + UT_W + 1] = 0; }   /* the black backing too, over sunk water */
#undef FPX
}
int ut_walls(UtVoxel *out, int max) { int n = wall_n < max ? wall_n : max; memcpy(out, wall_list, sizeof(UtVoxel) * n);
  int m = wall_ln < max - n ? wall_ln : max - n; if (m > 0) memcpy(out + n, wall_low, sizeof(UtVoxel) * m);   /* backs / ends: as many as fit */
  return n + (m > 0 ? m : 0); }
void ut_set_walls(int on) { walls_on = on; }

/* Build 5: the windows layer without the letters / small sprites that pop out as blocks (they'd show twice). Each removed
   pixel takes the colour of the nearest kept pixel around it (the box's black, the bubble's white), so no holes. */
void ut_win_layer_cut(uint32_t *out) {
  const uint32_t *P = planes[UT_PL_WIN];
  for (int i = 0; i < UT_W * UT_H; i++) {
    uint32_t p = P[i]; int pop = winpop[i] == 2 || (winpop[i] == 1 && (((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) >= 60);
    if (!pop || (p >> 24) < 128) { out[i] = p; continue; }
    int x = i % UT_W, y = i / UT_W; uint32_t fill = 0;
    for (int d = 1; d <= 8 && !fill; d++) {
      const int nx[4] = { x - d, x + d, x, x }, ny[4] = { y, y, y - d, y + d };
      for (int k = 0; k < 4; k++) { if (nx[k] < 0 || ny[k] < 0 || nx[k] >= UT_W || ny[k] >= UT_H) continue; int j = ny[k] * UT_W + nx[k];
        uint32_t q = P[j]; int qpop = winpop[j] == 2 || (winpop[j] == 1 && (((q >> 16) & 255) + ((q >> 8) & 255) + (q & 255)) >= 60);
        if (!qpop) { fill = q; break; } }
    }
    out[i] = fill;
  }
}
