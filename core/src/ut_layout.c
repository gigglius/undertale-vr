// Hand-made room layouts (Itamar's level editor) and the editor's paused mode.
// A layout says, per room, which shapes stand up as walls / are raised / lowered / black / flat, and which objects
// stand, stay flat or sit on a wall. It holds only shapes and numbers (room coordinates), never the game's art.
// The app sends it as text through the console ("layout" + one line per item):
//   room  <room> <keep automatic walls 0/1>
//   shape <room> <type 1 stand | 2 raise | 3 lower | 4 black | 5 flat | 6 paint | 7 clear | 8 figure> <x> <y> <w> <h> <height>
//         <tex x> <tex y> <tex w> <tex h> [<lift> [<picture from x> <y> [<depth>]]]   (a moved shape carries its own picture)
//   obj   <room> <object name> <mode 1 stand | 2 flat | 3 on the wall>
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>

static LayoutRoom *lrooms; static int nlrooms, caplrooms;

/* pictures / textures already taken stay taken when the layout is sent again (every edit sends it) */
typedef struct { char room[64]; unsigned kind; int x, y, w, h; uint32_t *buf; } Grab;   /* kind: 0 texture / 1 picture, + the room's placed textures (a change there = taken again) */
enum { NGRAB = 512 };
static Grab grabs[NGRAB]; static int ngrab, grab_next;
static void grab_keep(const char *room, unsigned kind, int x, int y, int w, int h, uint32_t *buf) {
  if (!buf) return;
  Grab *g = ngrab < NGRAB ? &grabs[ngrab++] : &grabs[grab_next++ % NGRAB];
  if (g->buf) free(g->buf);
  snprintf(g->room, sizeof g->room, "%s", room); g->kind = kind; g->x = x; g->y = y; g->w = w; g->h = h; g->buf = buf; }
static uint32_t *grab_find(const char *room, unsigned kind, int x, int y, int w, int h) {
  for (int i = 0; i < ngrab; i++) { Grab *g = &grabs[i];
    if (g->buf && g->kind == kind && g->x == x && g->y == y && g->w == w && g->h == h && !strcmp(g->room, room)) {
      uint32_t *b = malloc(sizeof(uint32_t) * w * h); memcpy(b, g->buf, sizeof(uint32_t) * w * h); return b; } }
  return NULL; }

static unsigned paint_sig(const LayoutRoom *r) {
  unsigned h = 2166136261u;
  for (int i = 0; i < r->nshape; i++) { const LayoutShape *q = &r->shape[i]; if (q->type != L_PAINT && q->type != L_CLEAR && q->type != L_BLACK) continue;
    int v[13] = { q->type, q->x, q->y, q->w, q->h, q->tx, q->ty, q->tw, q->th, q->cw, q->ch, (int)(q->drot * 100), (int)(q->dcx * 16 + q->dcy * 4096) };
    for (int k = 0; k < 13; k++) { h ^= (unsigned)v[k]; h *= 16777619u; } }
  return h & ~1u; }

static void layout_free(void) {
  for (int i = 0; i < nlrooms; i++) { for (int s = 0; s < lrooms[i].nshape; s++) { LayoutShape *sh = &lrooms[i].shape[s];
      unsigned sig = paint_sig(&lrooms[i]);
      if (sh->tex_ok) grab_keep(lrooms[i].name, sig | 0, sh->tx, sh->ty, sh->tw, sh->th, sh->tex); else free(sh->tex);
      if (sh->pic_ok) grab_keep(lrooms[i].name, sig | 1, sh->sx, sh->sy, sh->w, sh->h, sh->pic); else free(sh->pic); }
    free(lrooms[i].shape); free(lrooms[i].obj); }
  free(lrooms); lrooms = NULL; nlrooms = caplrooms = 0;
}
static LayoutRoom *room_get(const char *name, int make) {
  for (int i = 0; i < nlrooms; i++) if (!strcmp(lrooms[i].name, name)) return &lrooms[i];
  if (!make) return NULL;
  if (nlrooms == caplrooms) { caplrooms = caplrooms ? caplrooms * 2 : 16; lrooms = realloc(lrooms, sizeof(LayoutRoom) * caplrooms); }
  LayoutRoom *r = &lrooms[nlrooms++]; memset(r, 0, sizeof *r); snprintf(r->name, sizeof r->name, "%s", name); r->keep_auto = 1; return r;
}
const LayoutRoom *layout_for(const char *room) { return room ? room_get(room, 0) : NULL; }

int layout_parse(const char *text) {
  layout_free(); int n = 0;
  const char *p = text;
  while (*p) {
    const char *e = strchr(p, '\n'); size_t L = e ? (size_t)(e - p) : strlen(p);
    char line[512]; if (L >= sizeof line) L = sizeof line - 1; memcpy(line, p, L); line[L] = 0;
    char kind[16], room[64], a[64]; int v[10];
    if (sscanf(line, "%15s", kind) == 1) {
      if (!strcmp(kind, "room") && sscanf(line, "%*s %63s %d", room, &v[0]) == 2) { room_get(room, 1)->keep_auto = v[0]; n++; }
      else if (!strcmp(kind, "shape") && sscanf(line, "%*s %63s %d %d %d %d %d %d %d %d %d %d", room, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) == 11) {
        int lift = 0, sx = v[1], sy = v[2], depth = 0; sscanf(line, "%*s %*s %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %d %d %d %d", &lift, &sx, &sy, &depth);
        LayoutRoom *r = room_get(room, 1);
        if (r->nshape == r->capshape) { r->capshape = r->capshape ? r->capshape * 2 : 16; r->shape = realloc(r->shape, sizeof(LayoutShape) * r->capshape); }
        LayoutShape *s = &r->shape[r->nshape++]; memset(s, 0, sizeof *s);
        s->lift = lift < -200 ? -200 : lift > 200 ? 200 : lift; s->sx = sx; s->sy = sy; s->depth = depth < 0 ? 0 : depth > 250 ? 250 : depth;
        s->type = v[0]; s->x = v[1]; s->y = v[2]; s->w = v[3]; s->h = v[4]; s->hgt = v[5]; s->tx = v[6]; s->ty = v[7]; s->tw = v[8]; s->th = v[9];
        if (s->w < 1) s->w = 1; if (s->h < 1) s->h = 1; if (s->hgt < 1) s->hgt = 1; if (s->hgt > 250) s->hgt = 250;
        if (s->tw > 256) s->tw = 256; if (s->th > 256) s->th = 256;   /* (Join walls: a whole wall is the texture) */
        { const char *rp = strstr(line, " rot "); if (rp) sscanf(rp + 5, "%f", &s->rot); }   /* a spun wall (8.4) */
        { int cw = 0, ch = 0; float sr = 0, dr = 0, scx = 0, scy = 0, dcx = 0, dcy = 0;   /* the Copier's paste (8.3) */
          if (sscanf(line, "%*s %*s %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %*d %d %d %f %f %f %f %f %f", &cw, &ch, &sr, &dr, &scx, &scy, &dcx, &dcy) == 8 && cw > 0 && ch > 0) {
            s->cw = cw > 256 ? 256 : cw; s->ch = ch > 256 ? 256 : ch; s->srot = sr; s->drot = dr; s->scx = scx; s->scy = scy; s->dcx = dcx; s->dcy = dcy; } }

        n++; }
      else if (!strcmp(kind, "obj") && sscanf(line, "%*s %63s %63s %d", room, a, &v[0]) == 3) {
        LayoutRoom *r = room_get(room, 1); int o = find_object(a); if (o < 0) goto next;
        if (r->nobj == r->capobj) { r->capobj = r->capobj ? r->capobj * 2 : 8; r->obj = realloc(r->obj, sizeof(LayoutObj) * r->capobj); }
        r->obj[r->nobj].obj = o; r->obj[r->nobj].mode = v[0]; r->nobj++; n++; }
    }
  next:
    if (!e) break; p = e + 1;
  }
  return n;
}
int layout_obj_mode(const LayoutRoom *r, int obj) {
  if (!r) return 0;
  for (int i = r->nobj - 1; i >= 0; i--) if (obj_is(obj, r->obj[i].obj)) return r->obj[i].mode;
  return 0;
}

/* ---- the editor's paused mode: no game logic runs, the view goes where the editor puts it ---- */
int ed_on, ed_x, ed_y;

/* "edit ..." console commands; returns the reply length */
int layout_console(const char *line, char *out, int len) {
  char cmd[16], a1[64] = ""; int x = 0, y = 0;
  sscanf(line, "%*s %15s %63s", cmd, a1);
  if (!strcmp(cmd, "on")) { ed_on = 1; for (int v = 0; v < 8; v++) if (S.view[v].enabled) { ed_x = S.view[v].xv; ed_y = S.view[v].yv; break; } return snprintf(out, len, "editor on"); }
  if (!strcmp(cmd, "off")) { ed_on = 0; return snprintf(out, len, "editor off"); }
  if (!strcmp(cmd, "view") && sscanf(line, "%*s %*s %d %d", &x, &y) == 2) { ed_x = x; ed_y = y; return snprintf(out, len, "ok"); }
  if (!strcmp(cmd, "info")) {
    RoomView *V = NULL; for (int v = 0; v < 8; v++) if (S.view[v].enabled && S.view[v].wv > 0) { V = &S.view[v]; break; }
    return snprintf(out, len, "%s %d %d %d %d", S.room >= 0 ? D.room[S.room].name : "?", S.room_w, S.room_h, V ? V->xv : 0, V ? V->yv : 0); }
  if (!strcmp(cmd, "at") && sscanf(line, "%*s %*s %d %d", &x, &y) == 2) {   /* view pixel (320 x 240) -> the object drawn there */
    int id = ut_owner_at(x * 2, y * 2); Inst *in = id >= 0 ? inst_by_id(id) : NULL;
    return snprintf(out, len, "%s", in ? D.obj[in->obj].name : ""); }
  return snprintf(out, len, "edit on | off | view <x> <y> | info | at <x> <y>");
}

/* entering a room (or a new layout): the textures its shapes need are taken from the room's own picture, wherever in
   the room they are - the view is put over each one and the picture drawn once (no walls), then the view goes back */
void layout_prefetch(void) {
  if (S.room < 0) return;
  LayoutRoom *r = room_get(D.room[S.room].name, 0); if (!r) return;
  RoomView *V = NULL; for (int v = 0; v < 8; v++) if (S.view[v].enabled && S.view[v].wv > 0) { V = &S.view[v]; break; }
  layout_pf_ok = 0;
  if (!V || V->wv != UT_W / 2 || V->hv != UT_H / 2) return;
  layout_pf_ok = 1;
  unsigned sig = paint_sig(r);   /* taken before (and the placed textures are the same): no need to draw again */
  for (int s = 0; s < r->nshape; s++) { LayoutShape *q = &r->shape[s];
    if (q->tw > 0 && q->th > 0 && !q->tex_ok && (q->tex = grab_find(r->name, sig | 0, q->tx, q->ty, q->tw, q->th))) q->tex_ok = 1;
    if (LAYOUT_MOVED(q) && !q->pic_ok && q->w * q->h <= 400000 && (q->pic = grab_find(r->name, sig | 1, q->sx, q->sy, q->w, q->h))) q->pic_ok = 1; }
  int need = 0; for (int s = 0; s < r->nshape; s++) { LayoutShape *q = &r->shape[s];
    if ((q->tw > 0 && q->th > 0 && !q->tex_ok) || (LAYOUT_MOVED(q) && !q->pic_ok && q->w * q->h <= 400000)) need = 1; }
  if (!need) return;
  int ox = V->xv, oy = V->yv;
  for (int s = 0; s < r->nshape; s++) { LayoutShape *sh = &r->shape[s]; if (sh->tw <= 0 || sh->th <= 0 || sh->tex_ok) continue;
    int x = sh->tx - (V->wv - sh->tw) / 2, y = sh->ty - (V->hv - sh->th) / 2;
    if (x > S.room_w - V->wv) x = S.room_w - V->wv; if (y > S.room_h - V->hv) y = S.room_h - V->hv; if (x < 0) x = 0; if (y < 0) y = 0;
    /* 8.6 (Itamar: "make it stay"): a texture is taken from the room's ORIGINAL picture - no placed textures, Black,
       See-through or pastes - so nothing done later anywhere can change a texture already used */
    V->xv = x; V->yv = y; layout_prefetching = 2; draw_frame(); layout_prefetching = 0;
    const uint32_t *F = ut_layer_argb(UT_PL_FLOOR); if (!sh->tex) sh->tex = malloc(sizeof(uint32_t) * sh->tw * sh->th);
    for (int k = 0; k < sh->th; k++) for (int u = 0; u < sh->tw; u++) { int px = sh->tx + u - x, py = sh->ty + k - y; uint32_t c = 0;
      if (px >= 0 && py >= 0 && px < V->wv && py < V->hv) { c = F[(py * 2) * UT_W + px * 2]; if (!(c >> 24)) c = 0; }
      sh->tex[k * sh->tw + u] = c & 0xFFFFFF; }
    sh->tex_ok = 1;
    /* every shape with the same texture rectangle shares it */
    for (int s2 = s + 1; s2 < r->nshape; s2++) { LayoutShape *o = &r->shape[s2];
      if (!o->tex_ok && o->tx == sh->tx && o->ty == sh->ty && o->tw == sh->tw && o->th == sh->th) { o->tex = malloc(sizeof(uint32_t) * o->tw * o->th); memcpy(o->tex, sh->tex, sizeof(uint32_t) * o->tw * o->th); o->tex_ok = 1; } } }
  /* moved shapes: their pictures (placed textures included), after the textures are in */
  for (int s = 0; s < r->nshape; s++) { LayoutShape *sh = &r->shape[s]; if (!LAYOUT_MOVED(sh) || sh->pic_ok || sh->w * sh->h > 400000) continue;
    sh->pic = calloc((size_t)sh->w * sh->h, sizeof(uint32_t));
    for (int by = sh->sy; by < sh->sy + sh->h; by += V->hv) for (int bx = sh->sx; bx < sh->sx + sh->w; bx += V->wv) {
      int x = bx, y = by; if (x > S.room_w - V->wv) x = S.room_w - V->wv; if (y > S.room_h - V->hv) y = S.room_h - V->hv; if (x < 0) x = 0; if (y < 0) y = 0;
      V->xv = x; V->yv = y; layout_prefetching = 1; draw_frame(); layout_prefetching = 0;
      const uint32_t *F = ut_layer_argb(UT_PL_FLOOR);
      for (int k = by; k < by + V->hv && k < sh->sy + sh->h; k++) for (int u = bx; u < bx + V->wv && u < sh->sx + sh->w; u++) {
        int px = u - x, py = k - y; if (px < 0 || py < 0 || px >= V->wv || py >= V->hv) continue;
        sh->pic[(k - sh->sy) * sh->w + (u - sh->sx)] = F[(py * 2) * UT_W + px * 2]; } }
    sh->pic_ok = 1; }
  V->xv = ox; V->yv = oy;
}
