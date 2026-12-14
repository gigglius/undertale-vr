// ut_game.c - instances, events (with parent inheritance), rooms (incl. persistent ones), motion, collisions, the frame loop.
#include "ut_internal.h"
void audio_stop_music(void);   /* ut_audio.c */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <time.h>

State S;
static char logbuf[1 << 16]; static int loglen;
void ut_log(const char *fmt, ...) {
  char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  fprintf(stderr, "[ut] f%d %s\n", S.frame, b);
  int l = (int)strlen(b); if (loglen + l + 2 < (int)sizeof logbuf) { memcpy(logbuf + loglen, b, l); loglen += l; logbuf[loglen++] = '\n'; logbuf[loglen] = 0; }
}
void ut_log_quiet(const char *fmt, ...) {
  char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  int l = (int)strlen(b); if (loglen + l + 2 < (int)sizeof logbuf) { memcpy(logbuf + loglen, b, l); loglen += l; logbuf[loglen++] = '\n'; logbuf[loglen] = 0; }
}
const char *ut_messages(void) { return logbuf; }
void ut_halt(const char *fmt, ...) {
  if (S.halted) return;
  va_list ap; va_start(ap, fmt); vsnprintf(S.halt_msg, sizeof S.halt_msg, fmt, ap); va_end(ap);
  S.halted = 1; ut_log("HALT: %s", S.halt_msg);
}
double ut_random(void) { S.rng ^= S.rng << 13; S.rng ^= S.rng >> 17; S.rng ^= S.rng << 5; return (S.rng >> 8) / 16777216.0; }

/* ---------------- id -> instance table ---------------- */
static Inst **idt; static int idcap;
static void id_put(Inst *in) {
  if (!idcap) { idcap = 1 << 16; idt = calloc(idcap, sizeof(Inst *)); }
  unsigned h = (unsigned)in->id * 2654435761u;
  for (unsigned i = h & (idcap - 1);; i = (i + 1) & (idcap - 1)) if (!idt[i] || idt[i] == in) { idt[i] = in; return; }
}
static void id_rebuild(void) {
  memset(idt, 0, sizeof(Inst *) * idcap);
  for (int i = 0; i < S.ninst; i++) id_put(S.inst[i]);
}
Inst *inst_by_id(int id) {
  if (!idcap) return NULL;
  unsigned h = (unsigned)id * 2654435761u;
  for (unsigned i = h & (idcap - 1);; i = (i + 1) & (idcap - 1)) { Inst *n = idt[i]; if (!n) return NULL; if (n->id == id) return n->alive && !n->deactivated ? n : NULL; }
}
static Inst *inst_by_id_any(int id) {
  if (!idcap) return NULL; unsigned h = (unsigned)id * 2654435761u;
  for (unsigned i = h & (idcap - 1);; i = (i + 1) & (idcap - 1)) { Inst *n = idt[i]; if (!n) return NULL; if (n->id == id) return n; }
}

int obj_is(int obj, int anc) { int g = 0; while (obj >= 0 && g++ < 64) { if (obj == anc) return 1; obj = D.obj[obj].parent; } return 0; }

/* ---------------- events ---------------- */
static ObjEvent *find_ev(int obj, int type, int sub) {
  Object *o = &D.obj[obj];
  for (int i = 0; i < o->nev; i++) if (o->ev[i].type == type && o->ev[i].sub == sub) return &o->ev[i];
  return NULL;
}
int event_run_obj(Inst *in, int obj, int type, int sub) {
  int g = 0;
  while (obj >= 0 && g++ < 64) {
    ObjEvent *e = find_ev(obj, type, sub);
    if (e) {
      EvCtx ev = { obj, type, sub };
      for (int k = 0; k < e->ncode && in->alive && !S.halted; k++) vm_run(e->code[k], in, in, NULL, 0, NULL, ev);
      return 1;
    }
    obj = D.obj[obj].parent;
  }
  return 0;
}
void event_run(Inst *in, int type, int sub) { if (in->alive) event_run_obj(in, in->obj, type, sub); }
static int has_event(int obj, int type, int sub) { int g = 0; while (obj >= 0 && g++ < 64) { if (find_ev(obj, type, sub)) return 1; obj = D.obj[obj].parent; } return 0; }

/* ---------------- instances ---------------- */
static Inst *inst_alloc(int id, int obj, double x, double y) {
  Inst *in = calloc(1, sizeof(Inst));
  in->id = id; in->obj = obj; in->alive = 1; in->x = in->xstart = in->xprev = x; in->y = in->ystart = in->yprev = y;
  Object *o = &D.obj[obj];
  in->sprite = o->sprite; in->mask = o->mask; in->visible = (uint8_t)o->visible; in->solid = (uint8_t)o->solid;
  in->persistent = (uint8_t)o->persistent; in->depth = o->depth;
  in->image_speed = 1; in->xscale = in->yscale = 1; in->alpha = 1; in->blend = 0xFFFFFF; in->gravdir = 270;
  for (int k = 0; k < UT_MAXALARM; k++) in->alarm[k] = -1;
  in->path = -1; in->path_scale = 1; in->path_speed = 0;
  in->order = S.ordc++; in->win = D.obj[obj].winobj; in->creator = -1;
  if (S.ninst >= S.cap) { S.cap = S.cap ? S.cap * 2 : 256; S.inst = realloc(S.inst, sizeof(Inst *) * S.cap); }
  S.inst[S.ninst++] = in; id_put(in);
  return in;
}
/* Which instances belong to the windows layer. 6.1 rule (Itamar: Omega Flowey's eyes and bullets were black holes): an object
   made by a window object is part of the window only if the creator is a window object itself (not one that only inherited
   it) and the new object is drawn on top of it (depth no deeper) - like a talking face inside a text box (-555 over -500).
   Before, everything Omega Flowey's master (a window object: it writes his text) made, and all they made, went on the
   windows layer, covering the 3D figures. */
static int win_rule(int obj, Inst *cr) {
  if (D.obj[obj].winobj) return 1;
  if (D.obj[obj].proj) return 0;   /* 6.3: a projectile is never part of a window */
  return cr && cr->alive && D.obj[cr->obj].winobj && D.obj[obj].depth <= cr->depth;
}

Inst *inst_create(double x, double y, int obj, int run_create) {
  if (obj < 0 || obj >= D.nobj) { ut_log("instance_create of bad object %d", obj); return NULL; }
  Inst *in = inst_alloc(S.nextid++, obj, x, y);
  Inst *cr = vm_cur_self; in->creator = cr ? cr->id : -1;
  in->win = (uint8_t)win_rule(obj, cr);
  if (run_create) event_run(in, 0, 0);
  in->created = 1;
  return in;
}
void inst_destroy(Inst *in, int run_event) {
  if (!in || !in->alive) return;
  if (run_event) event_run(in, 1, 0);
  in->alive = 0;
}
static void inst_free(Inst *in) { vm_clear(&in->vars); free(in); }
static void compact(void) {
  int j = 0, changed = 0;
  for (int i = 0; i < S.ninst; i++) { if (S.inst[i]->alive) S.inst[j++] = S.inst[i]; else { inst_free(S.inst[i]); changed = 1; } }
  S.ninst = j; if (changed) id_rebuild();
}

void inst_set_hv(Inst *i) { double r = i->dir * M_PI / 180; i->hspeed = i->speed * cos(r); i->vspeed = -i->speed * sin(r);
  if (fabs(i->hspeed) < 1e-9) i->hspeed = 0; if (fabs(i->vspeed) < 1e-9) i->vspeed = 0; }
void inst_set_speed(Inst *i) { i->speed = sqrt(i->hspeed * i->hspeed + i->vspeed * i->vspeed);
  if (i->hspeed != 0 || i->vspeed != 0) { double d = atan2(-i->vspeed, i->hspeed) * 180 / M_PI; if (d < 0) d += 360; i->dir = d; } }

int target_list(Ctx *c, double target, int **out) {
  int t = (int)lrint(target); int cap = 16, n = 0; int *ids = malloc(sizeof(int) * cap);
  #define ADD(x) do { if (n >= cap) { cap *= 2; ids = realloc(ids, sizeof(int) * cap); } ids[n++] = (x); } while (0)
  if (t == -1) { if (c->self) ADD(c->self->id); }
  else if (t == -2) { if (c->other) ADD(c->other->id); }
  else if (t == -3) { for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && !S.inst[i]->deactivated) ADD(S.inst[i]->id); }
  else if (t >= UT_IDBASE) { if (inst_by_id(t)) ADD(t); }
  else if (t >= 0 && t < D.nobj) { for (int i = 0; i < S.ninst; i++) { Inst *n2 = S.inst[i]; if (n2->alive && !n2->deactivated && obj_is(n2->obj, t)) ADD(n2->id); } }
  *out = ids; return n;
}

/* ---------------- collision ---------------- */
static int coll_sprite(Inst *i) { return i->mask >= 0 ? i->mask : i->sprite; }
void inst_bbox(Inst *i, double *l, double *t, double *r, double *b) {
  int s = coll_sprite(i);
  if (s < 0 || s >= D.nspr) { *l = *r = i->x; *t = *b = i->y; return; }
  Sprite *sp = &D.spr[s];
  double x0 = (sp->ml - sp->ox) * i->xscale, x1 = (sp->mr + 1 - sp->ox) * i->xscale;
  double y0 = (sp->mt - sp->oy) * i->yscale, y1 = (sp->mb + 1 - sp->oy) * i->yscale;
  if (i->angle == 0) {
    *l = i->x + fmin(x0, x1); *r = i->x + fmax(x0, x1); *t = i->y + fmin(y0, y1); *b = i->y + fmax(y0, y1);
  } else {
    double a = -i->angle * M_PI / 180, ca = cos(a), sa = sin(a), xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
    *l = *t = 1e18; *r = *b = -1e18;
    for (int k = 0; k < 4; k++) { double X = i->x + xs[k] * ca - ys[k] * sa, Y = i->y + xs[k] * sa + ys[k] * ca;
      if (X < *l) *l = X; if (X > *r) *r = X; if (Y < *t) *t = Y; if (Y > *b) *b = Y; }
  }
}
/* is world point (px,py) inside instance's mask (pixel accurate) */
static int mask_at(Inst *i, double px, double py) {
  int s = coll_sprite(i); if (s < 0 || s >= D.nspr) return 0; Sprite *sp = &D.spr[s];
  double dx = px - i->x, dy = py - i->y;
  if (i->angle != 0) { double a = i->angle * M_PI / 180, ca = cos(a), sa = sin(a); double rx = dx * ca - dy * sa, ry = dx * sa + dy * ca; dx = rx; dy = ry; }
  if (i->xscale == 0 || i->yscale == 0) return 0;
  double lx = dx / i->xscale + sp->ox, ly = dy / i->yscale + sp->oy;
  int ix = (int)floor(lx), iy = (int)floor(ly);
  if (ix < sp->ml || ix > sp->mr || iy < sp->mt || iy > sp->mb) return 0;
  if (ix < 0 || iy < 0 || ix >= sp->w || iy >= sp->h) return 0;
  if (sp->nmasks <= 0) return 1;
  int f = sp->nmasks > 1 ? ((int)floor(i->image_index) % sp->nmasks + sp->nmasks) % sp->nmasks : 0;
  const uint8_t *m = sp->masks[f]; int rowb = (sp->w + 7) / 8;
  return (m[iy * rowb + ix / 8] >> (7 - (ix & 7))) & 1;
}
int inst_collide_point(Inst *i, double x, double y, int prec) {
  double l, t, r, b; inst_bbox(i, &l, &t, &r, &b);
  if (x < l || x >= r || y < t || y >= b) return 0;
  return prec ? mask_at(i, x, y) : 1;
}
int inst_collide_rect(Inst *i, double x1, double y1, double x2, double y2, int prec) {
  if (x1 > x2) { double t = x1; x1 = x2; x2 = t; } if (y1 > y2) { double t = y1; y1 = y2; y2 = t; }
  double l, t, r, b; inst_bbox(i, &l, &t, &r, &b);
  if (x2 < l || x1 >= r || y2 < t || y1 >= b) return 0;
  if (!prec) return 1;
  double L = fmax(l, x1), R = fmin(r, x2 + 1), T = fmax(t, y1), B = fmin(b, y2 + 1);
  for (double y = floor(T); y < B; y++) for (double x = floor(L); x < R; x++) if (mask_at(i, x + 0.5 > R ? x : x + 0.0, y)) return 1;
  return 0;
}
int inst_collide_inst(Inst *a, Inst *b) {
  double al, at, ar, ab, bl, bt, br, bb; inst_bbox(a, &al, &at, &ar, &ab); inst_bbox(b, &bl, &bt, &br, &bb);
  if (ar <= bl || br <= al || ab <= bt || bb <= at) return 0;
  double L = fmax(al, bl), R = fmin(ar, br), T = fmax(at, bt), B = fmin(ab, bb);
  for (double y = floor(T); y < B; y++) for (double x = floor(L); x < R; x++) if (mask_at(a, x, y) && mask_at(b, x, y)) return 1;
  return 0;
}

/* ---------------- rooms ---------------- */
typedef struct SavedRoom { int room; Inst **inst; int n; RoomTile *tiles; int ntiles; RoomBg bg[8]; RoomView view[8]; struct SavedRoom *next; } SavedRoom;
static void room_load(int r) {
  Room *R = &D.room[r]; S.room = r; S.room_w = R->w; S.room_h = R->h; S.room_speed = R->speed; S.room_persistent = R->persistent;
  memcpy(S.bg, R->bg, sizeof S.bg); memcpy(S.view, R->view, sizeof S.view); memset(view_ang, 0, sizeof view_ang); S.views_enabled = R->flags & 1;
  for (int k = 0; k < 8; k++) { S.bgx[k] = R->bg[k].x; S.bgy[k] = R->bg[k].y; }
  S.bgcolor = R->bgcol; S.drawbg = R->drawbg;
  S.ntile_layer = 0;
  SavedRoom **pp = (SavedRoom **)&S.saved, *sv = NULL;
  while (*pp) { if ((*pp)->room == r) { sv = *pp; *pp = sv->next; break; } pp = &(*pp)->next; }
  free(S.tiles);
  if (sv) {
    S.tiles = sv->tiles; S.ntiles = sv->ntiles; memcpy(S.bg, sv->bg, sizeof S.bg); memcpy(S.view, sv->view, sizeof S.view); memset(view_ang, 0, sizeof view_ang);
    for (int i = 0; i < sv->n; i++) { Inst *in = sv->inst[i];
      if (S.ninst >= S.cap) { S.cap = S.cap ? S.cap * 2 : 256; S.inst = realloc(S.inst, sizeof(Inst *) * S.cap); }
      S.inst[S.ninst++] = in; id_put(in); }
    free(sv->inst); free(sv);
    for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 4);   /* room start */
    return;
  }
  S.ntiles = R->ntile; S.tiles = malloc(sizeof(RoomTile) * (R->ntile + 1)); memcpy(S.tiles, R->tile, sizeof(RoomTile) * R->ntile);
  int first = S.ninst;   /* persistent instances carried over stay before */
  Inst **made = malloc(sizeof(Inst *) * (R->ninst + 1)); int nm = 0;
  for (int k = 0; k < R->ninst; k++) {
    RoomInst *ri = &R->inst[k];
    if (ri->obj < 0 || ri->obj >= D.nobj) continue;
    if (inst_by_id_any(ri->id)) continue;               /* a persistent instance with this id already exists */
    Inst *in = inst_alloc(ri->id, ri->obj, ri->x, ri->y);
    in->xscale = ri->sx; in->yscale = ri->sy; in->angle = ri->rot; in->blend = (int)(ri->col & 0xFFFFFF);
    made[nm++] = in;
    if (ri->id >= S.nextid) S.nextid = ri->id + 1;
  }
  for (int k = 0, m = 0; k < R->ninst && m < nm; k++) {
    RoomInst *ri = &R->inst[k]; if (made[m]->id != ri->id) continue;
    Inst *in = made[m++];
    event_run(in, 0, 0);
    if (ri->ccode >= 0 && in->alive) { EvCtx ev = { in->obj, 0, 0 }; vm_run(ri->ccode, in, in, NULL, 0, NULL, ev); }
    in->created = 1;
  }
  free(made); (void)first;
  if (S.room_first_frame) { for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 2); S.room_first_frame = 0; }  /* game start */
  if (R->ccode >= 0) { EvCtx ev = { -1, 0, 0 }; Inst *dummy = S.ninst ? S.inst[0] : NULL; vm_run(R->ccode, dummy, dummy, NULL, 0, NULL, ev); }
  for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 4);   /* room start */
}

void room_goto_now(int r) {
  if (r < 0 || r >= D.nroom) { ut_log("room_goto to bad room %d", r); return; }
  for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 5);   /* room end */
  compact();
  int old = S.room;
  if (S.room_persistent && old >= 0) {
    SavedRoom *sv = calloc(1, sizeof *sv); sv->room = old; sv->inst = malloc(sizeof(Inst *) * (S.ninst + 1));
    int j = 0;
    for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->persistent) S.inst[j++] = in; else sv->inst[sv->n++] = in; }
    S.ninst = j; sv->tiles = S.tiles; sv->ntiles = S.ntiles; S.tiles = NULL; memcpy(sv->bg, S.bg, sizeof S.bg); memcpy(sv->view, S.view, sizeof S.view);
    sv->next = S.saved; S.saved = sv;
  } else {
    int j = 0; for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->persistent) S.inst[j++] = in; else inst_free(in); } S.ninst = j;
  }
  id_rebuild();
  room_load(r);
}

/* ---------------- motion / paths ---------------- */
static void path_prep(Path *p) {
  if (p->cum) return; p->cum = malloc(sizeof(double) * (p->npts + 2)); p->cum[0] = 0;
  int segs = p->closed ? p->npts : p->npts - 1;
  for (int k = 0; k < segs; k++) { int a = k, b = (k + 1) % p->npts; double dx = p->pts[b * 3] - p->pts[a * 3], dy = p->pts[b * 3 + 1] - p->pts[a * 3 + 1];
    p->cum[k + 1] = p->cum[k] + sqrt(dx * dx + dy * dy); }
  p->len = segs > 0 ? p->cum[segs] : 0;
}
static void path_point(Path *p, double pos, double *x, double *y) {
  path_prep(p); if (p->npts <= 0) { *x = *y = 0; return; }
  if (p->npts == 1 || p->len <= 0) { *x = p->pts[0]; *y = p->pts[1]; return; }
  double d = pos * p->len; int segs = p->closed ? p->npts : p->npts - 1; int k = 0;
  while (k < segs - 1 && p->cum[k + 1] < d) k++;
  double sl = p->cum[k + 1] - p->cum[k], f = sl > 0 ? (d - p->cum[k]) / sl : 0; int a = k, b = (k + 1) % p->npts;
  *x = p->pts[a * 3] + (p->pts[b * 3] - p->pts[a * 3]) * f; *y = p->pts[a * 3 + 1] + (p->pts[b * 3 + 1] - p->pts[a * 3 + 1]) * f;
}
static void do_path(Inst *in) {
  if (in->path < 0 || in->path >= D.npath) return;
  Path *p = &D.path[in->path]; path_prep(p); if (p->len <= 0) return;
  in->path_posprev = in->path_pos;
  in->path_pos += in->path_speed / (p->len * in->path_scale);
  int ended = 0;
  /* an end is reached only by moving past it: forward past 1, or backward past 0 (GameMaker). Standing at the start
     with speed 0 is not the end - Toriel starts her walk that way and speeds up when the player comes close */
  if ((in->path_pos >= 1 && in->path_speed > 0) || (in->path_pos <= 0 && in->path_speed < 0)) {
    int over = in->path_pos >= 1;
    switch (in->path_end) {
      case 0: in->path_pos = over ? 1 : 0; ended = 1; break;
      case 1: in->path_pos = over ? in->path_pos - 1 : in->path_pos + 1; break;
      case 2: { double x0, y0, x1, y1; path_point(p, 0, &x0, &y0); path_point(p, 1, &x1, &y1);
        in->path_xstart += (x1 - x0) * (over ? 1 : -1) * in->path_scale; in->path_ystart += (y1 - y0) * (over ? 1 : -1) * in->path_scale;
        in->path_pos = over ? in->path_pos - 1 : in->path_pos + 1; break; }
      case 3: in->path_pos = over ? 2 - in->path_pos : -in->path_pos; in->path_speed = -in->path_speed; break;
    }
  }
  if (in->path_pos < 0) in->path_pos = 0; if (in->path_pos > 1) in->path_pos = 1;
  double px, py; path_point(p, in->path_pos, &px, &py);
  in->x = in->path_xstart + px * in->path_scale; in->y = in->path_ystart + py * in->path_scale;
  if (ended) { in->path = -1; event_run(in, 7, 8); }
}

static void views_follow(void) {
  for (int v = 0; v < 8; v++) {
    RoomView *V = &S.view[v]; if (!V->enabled || V->obj < 0) continue;
    Inst *t = NULL;
    if (V->obj >= UT_IDBASE) t = inst_by_id(V->obj);
    else for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && !S.inst[i]->deactivated && obj_is(S.inst[i]->obj, V->obj)) { t = S.inst[i]; break; }
    if (!t) continue;
    double x = t->x, y = t->y;
    /* Build 13.2: GameMaker centres the view on the object when its border is at least half the view (Undyne's zoom-ins
       in undynefinal: 160x120 view with borders 160 / 100 - we pushed her to the left edge) */
    if (2 * V->hb >= V->wv) V->xv = (int)(x - V->wv / 2.0);
    else { if (x - V->xv < V->hb) V->xv = (int)(x - V->hb); if (V->xv + V->wv - x < V->hb) V->xv = (int)(x - V->wv + V->hb); }
    if (2 * V->vb >= V->hv) V->yv = (int)(y - V->hv / 2.0);
    else { if (y - V->yv < V->vb) V->yv = (int)(y - V->vb); if (V->yv + V->hv - y < V->vb) V->yv = (int)(y - V->hv + V->vb); }
    if (V->xv < 0) V->xv = 0; if (V->xv > S.room_w - V->wv) V->xv = S.room_w - V->wv;
    if (V->yv < 0) V->yv = 0; if (V->yv > S.room_h - V->hv) V->yv = S.room_h - V->hv;
  }
}

/* ---------------- keyboard events ---------------- */
static void key_events(void) {
  int any = 0, anyp = 0, anyr = 0;
  for (int k = 1; k < 256; k++) { if (S.key[k]) any = 1; if (S.key[k] && !S.key_prev[k]) anyp = 1; if (!S.key[k] && S.key_prev[k]) anyr = 1; }
  for (int i = 0; i < S.ninst && !S.halted; i++) {
    Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue;
    for (int k = 0; k < 256; k++) {
      int down = k == 1 ? any : k == 0 ? !any : S.key[k];
      int pressed = k == 1 ? anyp : (k > 1 && S.key[k] && !S.key_prev[k]);
      int rel = k == 1 ? anyr : (k > 1 && !S.key[k] && S.key_prev[k]);
      if (down && has_event(in->obj, 5, k)) event_run(in, 5, k);
      if (pressed && has_event(in->obj, 9, k)) event_run(in, 9, k);
      if (rel && has_event(in->obj, 10, k)) event_run(in, 10, k);
    }
  }
}

/* ---------------- the frame ---------------- */
/* ghost (cheat): a viewing mode - the player walks anywhere (through walls and objects), talks to no one, starts no
   cutscene or battle; doors still work (their collision with the player still runs) */
int cheat_ghost;
static int gh_pl = -2, gh_spr[4];
static int ghost_skip(Inst *in) { return cheat_ghost && in->obj == gh_pl; }
static double gh_x, gh_y; static Inst *gh_in;
static void ghost_move(void) {
  if (gh_pl == -2) { gh_pl = find_object("obj_mainchara"); const char *nm[4] = { "spr_maincharad", "spr_maincharau", "spr_maincharal", "spr_maincharar" }; for (int k = 0; k < 4; k++) gh_spr[k] = find_sprite(nm[k]); }
  int fast = S.key[88] || S.key[16];
  for (int k = 0; k < 256; k++) if (k < 37 || k > 40) S.key[k] = 0;   /* no Z / X / C / Enter: nothing to talk to, no menu */
  gh_in = NULL;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated || in->obj != gh_pl) continue;
    gh_in = in;
    int dx = (S.key[39] ? 1 : 0) - (S.key[37] ? 1 : 0), dy = (S.key[40] ? 1 : 0) - (S.key[38] ? 1 : 0); double sp = fast ? 6 : 3;
    in->hspeed = in->vspeed = 0; in->speed = 0;
    if (dx || dy) { in->x += dx * sp; in->y += dy * sp;
      if (in->x < 0) in->x = 0; if (in->y < 0) in->y = 0; if (in->x > S.room_w - 1) in->x = S.room_w - 1; if (in->y > S.room_h - 1) in->y = S.room_h - 1;
      int d = dy > 0 ? 0 : dy < 0 ? 1 : dx < 0 ? 2 : 3; if (gh_spr[d] >= 0 && in->sprite != gh_spr[d]) { in->sprite = gh_spr[d]; in->image_index = 0; }
      in->image_speed = 0.2; }
    else { in->image_speed = 0; in->image_index = 0; }
    gh_x = in->x; gh_y = in->y;   /* the player's own step still runs (it is what opens doors), but this is where it stays */
    break; }
}
/* Build 8.1: GameMaker (1.4) runs an event object by object, in the order of the objects in the game file, and only
   within one object in the order the instances were made. We ran all instances in the order they were made, so an
   object made earlier could act before one with a lower number. That broke Napstablook in the Ruins: his Step runs
   before the text box's in GameMaker, after it here, so the game never gave the player back control after talking to
   him (global.interact stayed 1). ord = this step's instances in GameMaker's order. */
static Inst **ord; static int ordcap;
static int ord_cmp(const void *pa, const void *pb) { const Inst *a = *(Inst *const *)pa, *b = *(Inst *const *)pb;
  if (a->obj != b->obj) return a->obj < b->obj ? -1 : 1; return a->id < b->id ? -1 : a->id > b->id; }   /* same object: made first, first */
static int ev_order(void) {
  int n = S.ninst;
  if (n > ordcap) { ordcap = n + 256; ord = realloc(ord, sizeof(Inst *) * ordcap); }
  for (int i = 0; i < n; i++) ord[i] = S.inst[i];
  qsort(ord, (size_t)n, sizeof(Inst *), ord_cmp);
  return n;
}
int game_step(void) {
  int n;
  if (cheat_ghost) ghost_move();
  /* GameMaker remembers every instance's position at the start of the step (xprevious / yprevious) */
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && !in->deactivated) { in->xprev = in->x; in->yprev = in->y; } }
  /* begin step */
  n = ev_order(); for (int i = 0; i < n && !S.halted; i++) { Inst *in = ord[i]; if (in->alive && !in->deactivated) event_run(in, 3, 1); }
  /* alarms */
  n = ev_order(); for (int i = 0; i < n && !S.halted; i++) { Inst *in = ord[i]; if (!in->alive || in->deactivated) continue;
    for (int a = 0; a < UT_MAXALARM; a++) if (in->alarm[a] > 0) { in->alarm[a] -= 1; if (in->alarm[a] <= 0) { in->alarm[a] = -1; event_run(in, 2, a); } } }
  key_events();
  /* step */
  n = ev_order(); for (int i = 0; i < n && !S.halted; i++) { Inst *in = ord[i]; if (in->alive && !in->deactivated) event_run(in, 3, 0); }
  /* motion + paths */
  n = S.ninst; for (int i = 0; i < n; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue;
    if (in->friction != 0 && in->speed != 0) { double s = in->speed; s = s > 0 ? fmax(0, s - in->friction) : fmin(0, s + in->friction); in->speed = s; inst_set_hv(in); }
    if (in->gravity != 0) { double r = in->gravdir * M_PI / 180; in->hspeed += in->gravity * cos(r); in->vspeed -= in->gravity * sin(r); inst_set_speed(in); }
    if (in->path >= 0) do_path(in);
    in->x += in->hspeed; in->y += in->vspeed; }
  /* outside room (7,0) and intersect boundary (7,1): fired when the state begins */
  n = S.ninst; for (int i = 0; i < n && !S.halted; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue;
    double l, t, r, b; if (in->sprite >= 0 || in->mask >= 0) inst_bbox(in, &l, &t, &r, &b); else { l = r = in->x; t = b = in->y; }
    int out = r < 0 || b < 0 || l >= S.room_w || t >= S.room_h;
    if (r == l && b == t) out = in->x < 0 || in->y < 0 || in->x >= S.room_w || in->y >= S.room_h;
    int bnd = !out && (l < 0 || t < 0 || r > S.room_w || b > S.room_h);
    if (out && !in->was_outside) event_run(in, 7, 0);
    if (bnd && !in->was_boundary) event_run(in, 7, 1);
    in->was_outside = (uint8_t)out; in->was_boundary = (uint8_t)bnd; }
  /* collisions */
  n = S.ninst;
  for (int i = 0; i < n && !S.halted; i++) {
    Inst *a = S.inst[i]; if (!a->alive || a->deactivated) continue;
    for (int o = a->obj, g = 0; o >= 0 && g < 64; o = D.obj[o].parent, g++) {
      Object *ob = &D.obj[o];
      for (int e = 0; e < ob->nev; e++) { if (ob->ev[e].type != 4) continue; int tgt = ob->ev[e].sub;
        /* only the nearest definition counts: skip if a child already defines collision with tgt */
        int shadowed = 0; for (int c2 = a->obj; c2 != o; c2 = D.obj[c2].parent) if (find_ev(c2, 4, tgt)) { shadowed = 1; break; }
        if (shadowed) continue;
        for (int j = 0; j < n; j++) { Inst *b = S.inst[j]; if (b == a || !b->alive || b->deactivated || !obj_is(b->obj, tgt)) continue;
          if (!a->alive) break;
          if ((ghost_skip(a) && D.obj[b->obj].trigger != 2) || (ghost_skip(b) && D.obj[a->obj].trigger != 2)) continue;   /* ghost: only doors */
          if (inst_collide_inst(a, b)) {
            /* GameMaker: when either is solid, BOTH go back to their previous places before the event (Build 11: Sans's
               goodbye trigger in tundra2 is solid with the player; only it went back, the player stayed inside and the
               talk started again every frame - the text boxes piled up) */
            if ((a->solid || b->solid) && !ghost_skip(a)) { a->x = a->xprev; a->y = a->yprev; }
            if ((a->solid || b->solid) && !ghost_skip(b)) { b->x = b->xprev; b->y = b->yprev; }
            EvCtx ev = { o, 4, tgt }; for (int k = 0; k < ob->ev[e].ncode && a->alive; k++) vm_run(ob->ev[e].code[k], a, b, NULL, 0, NULL, ev);
          } }
      }
    }
  }
  if (cheat_ghost && gh_in && gh_in->alive) { gh_in->x = gh_x; gh_in->y = gh_y; gh_in->hspeed = gh_in->vspeed = gh_in->speed = 0; }   /* ghost: where it walked */
  /* end step */
  n = ev_order(); for (int i = 0; i < n && !S.halted; i++) { Inst *in = ord[i]; if (in->alive && !in->deactivated) event_run(in, 3, 2); }
  /* animation */
  n = S.ninst; for (int i = 0; i < n; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue;
    int s = in->sprite; if (s < 0 || s >= D.nspr) continue; int nf = D.spr[s].nframes; if (nf <= 0) continue;
    in->image_index += in->image_speed;
    if (in->image_index >= nf) { in->image_index -= nf; event_run(in, 7, 7); }
    else if (in->image_index < 0) { in->image_index += nf; event_run(in, 7, 7); } }
  views_follow();
  compact();
  return 0;
}

/* ---------------- public API ---------------- */
static int inited;
static void reset_state(void) {
  for (int i = 0; i < S.ninst; i++) inst_free(S.inst[i]);
  S.ninst = 0;
  while (S.saved) { SavedRoom *sv = S.saved; S.saved = sv->next; for (int i = 0; i < sv->n; i++) inst_free(sv->inst[i]); free(sv->inst); free(sv->tiles); free(sv); }
  for (int i = 0; i < S.nglob; i++) val_free(&S.glob[i]);
  if (idcap) memset(idt, 0, sizeof(Inst *) * idcap);
  S.draw_color = 0xFFFFFF; S.draw_alpha = 1; S.draw_font = -1; S.halign = S.valign = 0; S.circle_prec = 24;
  for (int r = 0; r < D.nroom; r++) D.room[r].persistent = D.room[r].persistent0;
  S.room = -1; S.pending_room = -1; S.room_first_frame = 1; S.game_ended = 0; S.restart_req = 0;
  int maxid = 0; for (int r = 0; r < D.nroom; r++) for (int k = 0; k < D.room[r].ninst; k++) if (D.room[r].inst[k].id > maxid) maxid = D.room[r].inst[k].id;
  S.nextid = maxid + 1;
  audio_reset();
}
int ut_init(const char *game_dir, const char *save_dir) {
  char p[1024], err[256];
  memset(&S, 0, sizeof S); S.rng = 0x12345678;
  builtins_register();   /* builtin_var_id needs its table before data_load maps variable names */
  snprintf(p, sizeof p, "%s/data.win", game_dir);
  if (data_load(p, err, sizeof err)) { snprintf(S.halt_msg, sizeof S.halt_msg, "%s", err); S.halted = 1; return -1; }
  vm_init();
  builtins_register();
  classify_objects();   /* now binds the built-in functions to the game's function table */
  fn_files_register(); fn_audio_register();
  S.nglob = D.ninstvars + 64; S.glob = calloc(S.nglob, sizeof(Value)); for (int i = 0; i < S.nglob; i++) S.glob[i] = V_undef();
  snprintf(S.data_dir, sizeof S.data_dir, "%s", game_dir);
  files_init(save_dir); audio_init();
  reset_state();
  inited = 1;
  int first = D.nroomorder > 0 ? D.roomorder[0] : 0;
  room_load(first);
  return S.halted ? -2 : 0;
}
void ut_set_key(int vk, int down) { if (vk > 0 && vk < 256) S.key[vk] = (uint8_t)(down ? 1 : 0); }
void cheat_after_frame(void);
void ut_run_frame(void) {
  if (!inited || S.halted || S.game_ended) return;
  if (S.restart_req) { S.restart_req = 0; reset_state(); room_load(D.nroomorder > 0 ? D.roomorder[0] : 0); }
  layout_prefetch();
  if (ed_on) {   /* the level editor: no game logic, only the picture, with the view where the editor puts it */
    if (S.pending_room >= 0) { int r = S.pending_room; S.pending_room = -1; room_goto_now(r); }
    for (int v = 0; v < 8; v++) { RoomView *V = &S.view[v]; if (!V->enabled) continue;
      int x = ed_x, y = ed_y; if (x > S.room_w - V->wv) x = S.room_w - V->wv; if (y > S.room_h - V->hv) y = S.room_h - V->hv; if (x < 0) x = 0; if (y < 0) y = 0;
      V->xv = x; V->yv = y; break; }
    draw_frame(); S.frame++; files_flush(); return; }
  struct timespec t0_, t1_, t2_; clock_gettime(CLOCK_MONOTONIC, &t0_);
  game_step(); clock_gettime(CLOCK_MONOTONIC, &t1_);
  draw_frame(); clock_gettime(CLOCK_MONOTONIC, &t2_);
  { double a = (t1_.tv_sec - t0_.tv_sec) * 1e3 + (t1_.tv_nsec - t0_.tv_nsec) / 1e6, b = (t2_.tv_sec - t1_.tv_sec) * 1e3 + (t2_.tv_nsec - t1_.tv_nsec) / 1e6;
    if (getenv("UT_SLOW") && a + b > atof(getenv("UT_SLOW"))) ut_log("slow frame: step %.1f ms draw %.1f ms (room %s, %d instances, %d tiles)", a, b, D.room[S.room].name, S.ninst, S.ntiles); }
  memcpy(S.key_prev, S.key, sizeof S.key);   /* a press counts for the whole frame, draw events included */
  cheat_after_frame();
  audio_step(1.0 / (S.room_speed > 0 ? S.room_speed : 30));
  S.frame++;
  if (S.pending_room >= 0 && !S.game_ended) { int r = S.pending_room; S.pending_room = -1; struct timespec a_, b_; clock_gettime(CLOCK_MONOTONIC, &a_); room_goto_now(r); clock_gettime(CLOCK_MONOTONIC, &b_);
    double ms = (b_.tv_sec - a_.tv_sec) * 1e3 + (b_.tv_nsec - a_.tv_nsec) / 1e6; if (getenv("UT_SLOW") && ms > atof(getenv("UT_SLOW"))) ut_log("slow room change to %s: %.1f ms", D.room[r].name, ms); }
  if (getenv("UT_SLOW")) { static struct timespec lt; struct timespec nt; clock_gettime(CLOCK_MONOTONIC, &nt); (void)lt; (void)nt; }
  files_flush();
}
static int obj_player = -2, obj_battle = -2;
int ut_status(void) {
  if (obj_player == -2) { obj_player = find_object("obj_mainchara"); obj_battle = find_object("obj_battlecontroller"); }
  int map = 0, battle = 0;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->deactivated) continue;
    if (in->obj == obj_player) map = 1; if (in->obj == obj_battle) battle = 1; }
  extern int draw_win_pixels; extern int ed_on; int room_flat_screen(void);
  if (map && !ed_on && room_flat_screen()) map = 0;   /* 8.13: interiors on the flat screen */
  /* Build 12.1: the opera; 13.4 (Itamar): Mettaton's cooking show, news report and the shoot-the-guy minigame rooms */
  static const char *const flatpic_rooms[] = { "room_fire_operatest", "room_fire_cookingshow", "room_fire_newsreport", "room_fire_shootguy_1",
    "room_fire_shootguy_2", "room_fire_shootguy_3", "room_fire_shootguy_4", "room_fire_shootguy_5", NULL };
  int flatpic = 0; if (S.room >= 0) for (int i = 0; flatpic_rooms[i]; i++) if (!strcmp(D.room[S.room].name, flatpic_rooms[i])) flatpic = 1;
  return (S.game_ended ? UT_ST_ENDED : 0) | (S.halted ? UT_ST_HALTED : 0) | (map && !battle ? UT_ST_MAP : 0) | (battle ? UT_ST_BATTLE : 0) | (draw_win_pixels ? UT_ST_WINDOW : 0) | (flatpic && !battle ? UT_ST_FLATPIC : 0);
}
const char *ut_halt_message(void) { return S.halt_msg; }
int ut_frame_count(void) { return S.frame; }
int ut_room(void) { return S.room; }
const char *ut_room_name(void) { return S.room >= 0 && S.room < D.nroom ? D.room[S.room].name : "?"; }
int ut_instance_count(void) { int n = 0; for (int i = 0; i < S.ninst; i++) n += S.inst[i]->alive; return n; }
void ut_restart(void) { S.game_ended = 0; S.halted = 0; reset_state(); room_load(D.nroomorder > 0 ? D.roomorder[0] : 0); }
void ut_shutdown(void) { files_flush(); }
const char *ut_unknown_functions(void) {
  static char b[8192]; int l = 0; b[0] = 0;
  for (int i = 0; i < D.nfunc; i++) if (D.func[i].kind == FN_NONE) l += snprintf(b + l, sizeof b - l > 0 ? sizeof b - l : 0, "%s%s", l ? "," : "", D.func[i].name);
  return b;
}

/* debug: print the variables of the first instance of an object (or "global") into buf */
int ut_debug_vars(const char *obj, char *buf, int len) {
  int l = 0; buf[0] = 0;
  if (!strcmp(obj, "global")) {
    for (int v = 0; v < D.nvar && l < len - 100; v++) { if (D.var[v].insttype != -5) continue; int id = D.var[v].varid; if (id < 0 || id >= S.nglob || S.glob[id].t == VT_UNDEF) continue;
      char t[64]; Value *x = &S.glob[id]; l += snprintf(buf + l, len - l, "%s=%s ", D.var[v].name, x->t == VT_ARR ? "[arr]" : val_cstr(x, t, 64)); }
    return l;
  }
  int o = find_object(obj); if (o < 0) return 0;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive || in->obj != o) continue;
    l += snprintf(buf + l, len - l, "#%d x=%.0f y=%.0f spr=%d img=%.1f : ", in->id, in->x, in->y, in->sprite, in->image_index);
    for (int k = 0; k < in->vars.cap && l < len - 100; k++) { if (in->vars.key[k] < 0) continue; int vid = in->vars.key[k]; const char *nm = "?";
      for (int v = 0; v < D.nvar; v++) if (D.var[v].insttype == -1 && D.var[v].varid == vid) { nm = D.var[v].name; break; }
      char t[64]; Value *x = &in->vars.val[k];
      if (x->t == VT_ARR) { l += snprintf(buf + l, len - l, "%s=[", nm);   /* debug: the first 16 entries */
        for (int e = 0; e < 16 && l < len - 40; e++) { Value *q = arr_get(x->a, e); l += snprintf(buf + l, len - l, "%s%s", e ? "," : "", q ? val_cstr(q, t, 64) : "_"); }
        l += snprintf(buf + l, len - l, "] "); }
      else l += snprintf(buf + l, len - l, "%s=%s ", nm, val_cstr(x, t, 64)); }
    l += snprintf(buf + l, len - l, "alarm0=%g ", in->alarm[0]);
    break; }
  return l;
}
int ut_debug_coll(const char *obj, const char *other, char *buf, int len) {
  int a = find_object(obj), b = find_object(other); int l = 0; buf[0] = 0; if (a < 0 || b < 0) return 0;
  Inst *p = NULL; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == a) { p = S.inst[i]; break; } if (!p) return 0;
  double L, T, R, B; inst_bbox(p, &L, &T, &R, &B); int sp = p->mask >= 0 ? p->mask : p->sprite;
  l += snprintf(buf + l, len - l, "player bbox %.0f,%.0f-%.0f,%.0f mask=%d spr=%d (w%d h%d m %d %d %d %d nm%d) | ", L, T, R, B, p->mask, p->sprite,
    sp >= 0 ? D.spr[sp].w : 0, sp >= 0 ? D.spr[sp].h : 0, sp >= 0 ? D.spr[sp].ml : 0, sp >= 0 ? D.spr[sp].mt : 0, sp >= 0 ? D.spr[sp].mr : 0, sp >= 0 ? D.spr[sp].mb : 0, sp >= 0 ? D.spr[sp].nmasks : 0);
  int n = 0;
  for (int i = 0; i < S.ninst && l < len - 200; i++) { Inst *q = S.inst[i]; if (!q->alive || !obj_is(q->obj, b)) continue; n++;
    if (n <= 6) { inst_bbox(q, &L, &T, &R, &B); l += snprintf(buf + l, len - l, "[%s %.0f,%.0f-%.0f,%.0f spr%d sc%.1f,%.1f hit%d] ", D.obj[q->obj].name, L, T, R, B, q->sprite, q->xscale, q->yscale, inst_collide_inst(p, q)); } }
  l += snprintf(buf + l, len - l, " total %d", n); return l;
}

int ut_debug_list(char *buf, int len) {
  int l = 0; buf[0] = 0;
  for (int i = 0; i < S.ninst && l < len - 200; i++) { Inst *q = S.inst[i]; if (!q->alive) continue; double L, T, R, B; inst_bbox(q, &L, &T, &R, &B);
    l += snprintf(buf + l, len - l, "%s(d%.0f v%d) %.0f,%.0f-%.0f,%.0f\n", D.obj[q->obj].name, q->depth, q->visible, L, T, R, B); }
  return l;
}

/* ================= quick saves =================
   The whole running game in one file: globals, every instance (also those of persistent rooms kept in memory), tiles,
   views, backgrounds, ds_maps, sounds, random state. Written by this build of the app for this build: the header holds
   a layout check, an older file is refused with a message instead of loading garbage. */
#define QS_MAGIC "UTQS"
#define QS_VERSION 1
void val_write(FILE *f, const Value *v) {
  uint8_t t = v->t; fwrite(&t, 1, 1, f);
  if (t == VT_REAL) fwrite(&v->r, 8, 1, f);
  else if (t == VT_STR) { fwrite(&v->s->len, 4, 1, f); fwrite(v->s->s, 1, v->s->len, f); }
  else if (t == VT_ARR) { Arr *a = v->a; fwrite(&a->nrows, 4, 1, f);
    for (int r = 0; r < a->nrows; r++) { fwrite(&a->rows[r].n, 4, 1, f); for (int i = 0; i < a->rows[r].n; i++) val_write(f, &a->rows[r].v[i]); } }
}
int val_read(FILE *f, Value *v) {
  uint8_t t; if (fread(&t, 1, 1, f) != 1) return -1; *v = V_undef();
  if (t == VT_REAL) { double r; if (fread(&r, 8, 1, f) != 1) return -1; *v = V_real(r); }
  else if (t == VT_STR) { int n; if (fread(&n, 4, 1, f) != 1 || n < 0 || n > (1 << 26)) return -1; Str *s = malloc(sizeof(Str) + n + 1); s->refc = 1; s->len = n;
    if (fread(s->s, 1, n, f) != (size_t)n) { free(s); return -1; } s->s[n] = 0; *v = V_strn(s); }
  else if (t == VT_ARR) { int nr; if (fread(&nr, 4, 1, f) != 1 || nr < 0 || nr > 100000) return -1; Arr *a = arr_new();
    for (int r = 0; r < nr; r++) { int n; if (fread(&n, 4, 1, f) != 1 || n < 0 || n > 32000) { arr_unref(a); return -1; }
      for (int i = 0; i < n; i++) { Value e; if (val_read(f, &e)) { arr_unref(a); return -1; } Value *d = arr_slot(a, r * 32000 + i); val_free(d); *d = e; } }
    if (!nr) { a->nrows = 0; }
    v->t = VT_ARR; v->gm = 5; v->a = a; }
  else if (t != VT_UNDEF) return -1;
  return 0;
}
static void inst_write(FILE *f, Inst *in) {
  Inst c = *in; memset(&c.vars, 0, sizeof c.vars); fwrite(&c, sizeof c, 1, f);
  int n = 0; for (int k = 0; k < in->vars.cap; k++) if (in->vars.key[k] != -1) n++;
  fwrite(&n, 4, 1, f); for (int k = 0; k < in->vars.cap; k++) if (in->vars.key[k] != -1) { fwrite(&in->vars.key[k], 4, 1, f); val_write(f, &in->vars.val[k]); }
}
static Inst *inst_read(FILE *f) {
  Inst *in = calloc(1, sizeof(Inst)); int n;
  if (fread(in, sizeof *in, 1, f) != 1 || fread(&n, 4, 1, f) != 1 || n < 0 || n > 1000000) { free(in); return NULL; }
  memset(&in->vars, 0, sizeof in->vars);
  for (int k = 0; k < n; k++) { int id; Value v; if (fread(&id, 4, 1, f) != 1 || val_read(f, &v)) { vm_clear(&in->vars); free(in); return NULL; } *vm_set(&in->vars, id) = v; }
  return in;
}
void builtins_state_write(FILE *f); int builtins_state_read(FILE *f);
void audio_state_write(FILE *f); int audio_state_read(FILE *f);
static void write_bmp_thumb(const char *path) {
  int W = 160, H = 120; FILE *f = fopen(path, "wb"); if (!f) return; int rs = W * 3, sz = 54 + rs * H;
  uint8_t h[54] = { 'B', 'M' }; h[2] = sz; h[3] = sz >> 8; h[4] = sz >> 16; h[10] = 54; h[14] = 40; h[18] = W; h[22] = H; h[26] = 1; h[28] = 24;
  fwrite(h, 1, 54, f); const uint32_t *p = ut_frame_argb();
  for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) { uint32_t c = p[(y * 4) * UT_W + x * 4]; uint8_t b[3] = { c & 255, (c >> 8) & 255, (c >> 16) & 255 }; fwrite(b, 1, 3, f); }
  fclose(f);
}
int ut_save_state(const char *path, const char *label) {
  char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path); FILE *f = fopen(tmp, "wb"); if (!f) return -1;
  int v = QS_VERSION, si = (int)sizeof(Inst); int64_t t = (int64_t)time(NULL); char lab[64] = { 0 }; snprintf(lab, sizeof lab, "%s", label ? label : "");
  fwrite(QS_MAGIC, 1, 4, f); fwrite(&v, 4, 1, f); fwrite(&si, 4, 1, f); fwrite(&D.n, sizeof D.n, 1, f); fwrite(&t, 8, 1, f); fwrite(lab, 1, 64, f); fwrite(&S.frame, 4, 1, f);
  /* scalar state */
  fwrite(&S.room, 4, 1, f); fwrite(&S.room_w, 4, 1, f); fwrite(&S.room_h, 4, 1, f); fwrite(&S.room_speed, 4, 1, f); fwrite(&S.room_persistent, 4, 1, f);
  fwrite(S.view, sizeof S.view, 1, f); fwrite(&S.views_enabled, 4, 1, f); fwrite(S.bg, sizeof S.bg, 1, f); fwrite(S.bgx, sizeof S.bgx, 1, f); fwrite(S.bgy, sizeof S.bgy, 1, f);
  fwrite(&S.bgcolor, 4, 1, f); fwrite(&S.drawbg, 4, 1, f); fwrite(&S.draw_color, 4, 1, f); fwrite(&S.draw_alpha, 8, 1, f); fwrite(&S.draw_font, 4, 1, f);
  fwrite(&S.halign, 4, 1, f); fwrite(&S.valign, 4, 1, f); fwrite(&S.circle_prec, 4, 1, f); fwrite(&S.ordc, 8, 1, f); fwrite(&S.nextid, 4, 1, f); fwrite(&S.rng, 4, 1, f);
  fwrite(&S.room_first_frame, 4, 1, f);
  for (int r = 0; r < D.nroom; r++) { uint8_t p = (uint8_t)D.room[r].persistent; fwrite(&p, 1, 1, f); }
  fwrite(&S.nglob, 4, 1, f); for (int i = 0; i < S.nglob; i++) val_write(f, &S.glob[i]);
  fwrite(&S.ntiles, 4, 1, f); fwrite(S.tiles, sizeof(RoomTile), S.ntiles, f);
  int n = 0; for (int i = 0; i < S.ninst; i++) n += S.inst[i]->alive; fwrite(&n, 4, 1, f);
  for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) inst_write(f, S.inst[i]);
  int ns = 0; for (SavedRoom *sv = S.saved; sv; sv = sv->next) ns++; fwrite(&ns, 4, 1, f);
  for (SavedRoom *sv = S.saved; sv; sv = sv->next) { fwrite(&sv->room, 4, 1, f); fwrite(sv->bg, sizeof sv->bg, 1, f); fwrite(sv->view, sizeof sv->view, 1, f);
    fwrite(&sv->ntiles, 4, 1, f); fwrite(sv->tiles, sizeof(RoomTile), sv->ntiles, f); fwrite(&sv->n, 4, 1, f); for (int i = 0; i < sv->n; i++) inst_write(f, sv->inst[i]); }
  builtins_state_write(f); audio_state_write(f);
  fwrite("END!", 1, 4, f);
  int bad = ferror(f); if (fclose(f)) bad = 1;
  if (bad || rename(tmp, path)) { remove(tmp); return -1; }
  char bmp[1100]; snprintf(bmp, sizeof bmp, "%s.bmp", path); write_bmp_thumb(bmp);
  return 0;
}
int ut_peek_state(const char *path, int64_t *unix_time, char *label, int labellen, int *frame) {
  FILE *f = fopen(path, "rb"); if (!f) return -1; char m[4]; int v, si; size_t dn; int64_t t; char lab[64]; int fr;
  int ok = fread(m, 1, 4, f) == 4 && !memcmp(m, QS_MAGIC, 4) && fread(&v, 4, 1, f) == 1 && fread(&si, 4, 1, f) == 1 && fread(&dn, sizeof dn, 1, f) == 1 &&
           fread(&t, 8, 1, f) == 1 && fread(lab, 1, 64, f) == 64 && fread(&fr, 4, 1, f) == 1;
  fclose(f); if (!ok) return -2; if (v != QS_VERSION || si != (int)sizeof(Inst) || dn != D.n) return -3;
  lab[63] = 0; if (unix_time) *unix_time = t; if (label) snprintf(label, labellen, "%s", lab); if (frame) *frame = fr; return 0;
}
static int load_body(FILE *f) {
  #define RD(p, n) do { if (fread((p), (n), 1, f) != 1) return -4; } while (0)
  RD(&S.room, 4); RD(&S.room_w, 4); RD(&S.room_h, 4); RD(&S.room_speed, 4); RD(&S.room_persistent, 4);
  RD(S.view, sizeof S.view); RD(&S.views_enabled, 4); RD(S.bg, sizeof S.bg); RD(S.bgx, sizeof S.bgx); RD(S.bgy, sizeof S.bgy);
  RD(&S.bgcolor, 4); RD(&S.drawbg, 4); RD(&S.draw_color, 4); RD(&S.draw_alpha, 8); RD(&S.draw_font, 4);
  RD(&S.halign, 4); RD(&S.valign, 4); RD(&S.circle_prec, 4); RD(&S.ordc, 8); RD(&S.nextid, 4); RD(&S.rng, 4); RD(&S.room_first_frame, 4);
  for (int r = 0; r < D.nroom; r++) { uint8_t p; RD(&p, 1); D.room[r].persistent = p; }
  int ng; RD(&ng, 4); if (ng != S.nglob) return -4; for (int i = 0; i < ng; i++) { val_free(&S.glob[i]); if (val_read(f, &S.glob[i])) return -4; }
  RD(&S.ntiles, 4); if (S.ntiles < 0 || S.ntiles > 1000000) return -4; free(S.tiles); S.tiles = malloc(sizeof(RoomTile) * (S.ntiles + 1));
  if (S.ntiles && fread(S.tiles, sizeof(RoomTile), S.ntiles, f) != (size_t)S.ntiles) return -4;
  int n; RD(&n, 4); if (n < 0 || n > 1000000) return -4;
  for (int i = 0; i < n; i++) { Inst *in = inst_read(f); if (!in) return -4;
    if (S.ninst >= S.cap) { S.cap = S.cap ? S.cap * 2 : 256; S.inst = realloc(S.inst, sizeof(Inst *) * S.cap); } S.inst[S.ninst++] = in; }
  int ns; RD(&ns, 4); if (ns < 0 || ns > 10000) return -4;
  for (int k = 0; k < ns; k++) { SavedRoom *sv = calloc(1, sizeof *sv); sv->next = S.saved; S.saved = sv;
    RD(&sv->room, 4); RD(sv->bg, sizeof sv->bg); RD(sv->view, sizeof sv->view); RD(&sv->ntiles, 4); if (sv->ntiles < 0 || sv->ntiles > 1000000) return -4;
    sv->tiles = malloc(sizeof(RoomTile) * (sv->ntiles + 1)); if (sv->ntiles && fread(sv->tiles, sizeof(RoomTile), sv->ntiles, f) != (size_t)sv->ntiles) return -4;
    RD(&sv->n, 4); if (sv->n < 0 || sv->n > 1000000) return -4; sv->inst = malloc(sizeof(Inst *) * (sv->n + 1));
    for (int i = 0; i < sv->n; i++) { sv->inst[i] = inst_read(f); if (!sv->inst[i]) { sv->n = i; return -4; } } }
  if (builtins_state_read(f) || audio_state_read(f)) return -4;
  char e[4]; RD(e, 4); if (memcmp(e, "END!", 4)) return -4;
  return 0;
}
int ut_load_state(const char *path) {
  int rc = ut_peek_state(path, NULL, NULL, 0, NULL); if (rc) return rc;
  FILE *f = fopen(path, "rb"); if (!f) return -1;
  fseek(f, 4 + 4 + 4 + (long)sizeof(size_t) + 8 + 64, SEEK_SET); int fr; if (fread(&fr, 4, 1, f) != 1) { fclose(f); return -2; }
  reset_state();                       /* drops the running game (globals, instances, kept rooms) */
  rc = load_body(f); fclose(f);
  id_rebuild();
  if (rc) { ut_log("quick load failed (%d): starting the game again", rc); reset_state(); room_load(D.nroomorder > 0 ? D.roomorder[0] : 0); return rc; }
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i];   /* quick saves from before 6.1: the windows rule again */
    if (!in->alive || !in->win || D.obj[in->obj].winobj) continue;
    Inst *cr = NULL; for (int j = 0; j < S.ninst; j++) if (S.inst[j]->alive && S.inst[j]->id == in->creator) { cr = S.inst[j]; break; }
    if (cr) in->win = (uint8_t)win_rule(in->obj, cr); }
  S.frame = fr; S.game_ended = 0; S.halted = 0; S.pending_room = -1; S.restart_req = 0;
  memset(S.key, 0, sizeof S.key); memset(S.key_prev, 0, sizeof S.key_prev);
  return 0;
}
const char *ut_state_error(int code) {
  switch (code) { case 0: return "ok"; case -1: return "file not found"; case -2: return "not a quick save";
    case -3: return "made by another app build or another data.win"; default: return "damaged file"; }
}

/* the app ends the game (Options held 5 s): exactly like the game's own game_end - Game End events, then "ended" */
void ut_end_game(void) {
  if (!inited || S.game_ended) return;
  for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 3);
  S.game_ended = 1; files_flush();
}

/* ---- console (the app's cheats window) ---- */
static int find_room(const char *s) {
  char *e; long n = strtol(s, &e, 10); if (*s && !*e) return n >= 0 && n < D.nroom ? (int)n : -1;
  for (int r = 0; r < D.nroom; r++) if (!strcmp(D.room[r].name, s)) return r;
  for (int r = 0; r < D.nroom; r++) if (strstr(D.room[r].name, s)) return r;
  return -1;
}
/* ---- console cheats (Build 5): god, encounters on/off, checkpoint teleports. Not saved: a new session starts clean ---- */
static int cheat_god, cheat_noenc, gv_hp = -2, gv_enc = -2;
static int global_id(const char *name) { for (int v = 0; v < D.nvar; v++) if (D.var[v].insttype == -5 && !strcmp(D.var[v].name, name)) return D.var[v].varid; return -1; }
/* the game writes a global: god keeps global.hp from going down; encounters off keeps the step counter that starts
   random battles (global.encounter, counted up by scr_steps) at 0 */
void cheat_guard_global(int varid, const Value *cur, Value *v) {
  if (gv_hp == -2) { gv_hp = global_id("hp"); gv_enc = global_id("encounter"); }
  if (cheat_god && varid == gv_hp && v->t == VT_REAL && cur->t == VT_REAL && v->r < cur->r) v->r = cur->r;
  if ((cheat_noenc || cheat_ghost) && varid == gv_enc && v->t == VT_REAL) v->r = 0;
}
/* checkpoints = the rooms with a save point, in the game's room order (= story order) */
static int ncp = -1, cp_room[64], cur_cp = -1, tp_target = -1, tp_frames;
static void cp_init(void) {
  if (ncp >= 0) return; ncp = 0; int o = find_object("obj_savepoint");
  for (int r = 0; r < D.nroom && ncp < 64; r++) for (int i = 0; i < D.room[r].ninst; i++) if (D.room[r].inst[i].obj == o) { cp_room[ncp++] = r; break; }
}
/* the player next to the save point: south of it first, else north / east / west, wherever it doesn't stand in a wall */
static int cp_place(void) {
  int ps = find_object("obj_savepoint"), pm = find_object("obj_mainchara"); Inst *sp = NULL, *p = NULL;
  for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (!in->alive) continue; if (in->obj == ps && !sp) sp = in; if (in->obj == pm) p = in; }
  if (!p) return 0;
  static Inst *ghost; Room *R = &D.room[S.room];
  if (!sp) {   /* the game hasn't made this room's save point yet (it appears later in the story): use where the room places it */
    for (int i = 0; i < R->ninst && !sp; i++) if (R->inst[i].obj == ps) {
      if (!ghost) ghost = calloc(1, sizeof(Inst));
      Object *o = &D.obj[ps]; ghost->x = R->inst[i].x; ghost->y = R->inst[i].y; ghost->xscale = R->inst[i].sx; ghost->yscale = R->inst[i].sy;
      ghost->angle = R->inst[i].rot; ghost->sprite = o->sprite; ghost->mask = o->mask; ghost->obj = ps; sp = ghost; }
    if (!sp) return 0; }
  double sl, st, sr, sb, pl, pt, pr, pb; inst_bbox(sp, &sl, &st, &sr, &sb); inst_bbox(p, &pl, &pt, &pr, &pb);
  double ox = pl - p->x, oy = pt - p->y, w = pr - pl, h = pb - pt, cx = (sl + sr) / 2;
  const double cand[4][2] = { { cx - w / 2, sb + 3 }, { cx - w / 2, st - h - 3 }, { sr + 3, (st + sb) / 2 - h / 2 }, { sl - w - 3, (st + sb) / 2 - h / 2 } };
  double x0 = p->x, y0 = p->y;
  for (int c = 0; c < 4; c++) {
    p->x = cand[c][0] - ox; p->y = cand[c][1] - oy; int hit = 0;
    for (int i = 0; i < S.ninst && !hit; i++) { Inst *q = S.inst[i]; if (q != p && q->alive && (D.obj[q->obj].wall || q == sp) && inst_collide_inst(p, q)) hit = 1; }
    if (!hit) return 1; }
  p->x = x0; p->y = y0 + 0; p->x = cand[0][0] - ox; p->y = cand[0][1] - oy; return 1;   /* nothing free: south anyway */
}
void cheat_after_frame(void) {   /* each frame: finishes a checkpoint teleport once the room has started */
  if (tp_target < 0) return;
  if (S.room != cp_room[tp_target]) { if (++tp_frames > 120) tp_target = -1; return; }   /* still on the way */
  if (tp_frames < 1000) tp_frames = 1000;
  cp_place();                                     /* again for a few frames: the room's own start may move the player */
  if (++tp_frames >= 1004) tp_target = -1;
}
static int cp_go(int n, char *out, int len) {
  cp_init();
  if (n < 1 || n > ncp) return snprintf(out, len, "no checkpoint %d (1 to %d)", n, ncp);
  cur_cp = n - 1; tp_target = n - 1; tp_frames = 0; S.pending_room = cp_room[n - 1];
  return snprintf(out, len, "checkpoint %d: %s", n, D.room[cp_room[n - 1]].name);
}
int ut_console(const char *line, char *out, int len) {
  char cmd[64] = "", a1[128] = "", a2[128] = ""; out[0] = 0;
  sscanf(line, "%63s %127s %127s", cmd, a1, a2);
  if (!strcmp(cmd, "help") || !cmd[0])
    return snprintf(out, len, "god (on / off) | ghost (on / off) | encounters on / off | checkpoint <number> | checkpoint next / pre | map <room> | snapshot");
  if (!strcmp(cmd, "ghost")) { cheat_ghost = !strcmp(a1, "on") ? 1 : !strcmp(a1, "off") ? 0 : !cheat_ghost;
    return snprintf(out, len, "ghost %s", cheat_ghost ? "ON: walk anywhere, through everything; no talking, no cutscenes, no battles; doors still work" : "OFF"); }
  if (!strcmp(cmd, "god")) { cheat_god = !cheat_god; return snprintf(out, len, "god %s: %s", cheat_god ? "ON" : "OFF", cheat_god ? "you can't take damage" : "damage is back"); }
  if (!strcmp(cmd, "encounters")) {
    if (!strcmp(a1, "off")) cheat_noenc = 1; else if (!strcmp(a1, "on")) cheat_noenc = 0; else return snprintf(out, len, "encounters on / off (now %s)", cheat_noenc ? "off" : "on");
    return snprintf(out, len, "random encounters %s", cheat_noenc ? "OFF" : "ON"); }
  if (!strcmp(cmd, "checkpoint")) { cp_init();
    if (!strcmp(a1, "next") || !strcmp(a1, "pre")) {
      int c = cur_cp;
      if (c < 0) { c = -1; for (int k = 0; k < ncp; k++) if (cp_room[k] <= S.room) c = k; }   /* where am I: the last checkpoint at or before this room */
      int n = !strcmp(a1, "next") ? c + 2 : c;                                                   /* 1-based */
      if (c >= 0 && cp_room[c] != S.room && !strcmp(a1, "pre")) n = c + 1;                       /* past a checkpoint: "pre" goes back to it */
      return cp_go(n, out, len); }
    if (!a1[0]) { int l = snprintf(out, len, "checkpoints:"); for (int k = 0; k < ncp && l < len - 40; k++) l += snprintf(out + l, len - l, " %d %s%s", k + 1, D.room[cp_room[k]].name + (strncmp(D.room[cp_room[k]].name, "room_", 5) ? 0 : 5), k + 1 < ncp ? "," : ""); return l; }
    char *e; long n = strtol(a1, &e, 10); if (*e) return snprintf(out, len, "checkpoint <number> | checkpoint next / pre");
    return cp_go((int)n, out, len); }
  if (!strcmp(cmd, "layout")) { const char *nl = strchr(line, '\n'); int n = layout_parse(nl ? nl + 1 : ""); return snprintf(out, len, "layout: %d items", n); }
  if (!strcmp(cmd, "edit")) return layout_console(line, out, len);
  if (!strcmp(cmd, "autowalls")) { auto_walls = !strcmp(a1, "on"); return snprintf(out, len, "automatic wall rules %s", auto_walls ? "ON" : "OFF"); }
  if (!strcmp(cmd, "where")) {
    int pl = find_object("obj_mainchara"); Inst *p = NULL; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == pl) p = S.inst[i];
    return p ? snprintf(out, len, "room %d %s, player at %.0f, %.0f", S.room, D.room[S.room].name, p->x, p->y) : snprintf(out, len, "room %d %s", S.room, D.room[S.room].name); }
  if (!strcmp(cmd, "tp")) {   /* 8.13: tp x y - put the player there (testing) */
    int pl = find_object("obj_mainchara"); Inst *p = NULL; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == pl) p = S.inst[i];
    if (!p || !a1[0] || !a2[0]) return snprintf(out, len, "tp <x> <y> (room pixels)");
    p->x = atof(a1); p->y = atof(a2); return snprintf(out, len, "player at %.0f, %.0f", p->x, p->y); }
  if (!strcmp(cmd, "rooms")) { int l = 0, n = 0;
    for (int r = 0; r < D.nroom && l < len - 40; r++) if (!a1[0] || strstr(D.room[r].name, a1)) { l += snprintf(out + l, len - l, "%s%d %s", n ? ", " : "", r, D.room[r].name); n++; }
    return l; }
  if (!strcmp(cmd, "map")) {   /* Build 7 (Itamar): map <room> - go to that room, like picking it in the editor */
    if (!a1[0]) return snprintf(out, len, "map <room name or part of it>, e.g. map sanscorridor");
    int r = -1, nm = 0, l = 0;
    for (int k = 0; k < D.nroom; k++) if (!strcmp(D.room[k].name, a1) || (!strncmp(D.room[k].name, "room_", 5) && !strcmp(D.room[k].name + 5, a1))) r = k;
    if (r < 0) for (int k = 0; k < D.nroom; k++) if (strstr(D.room[k].name, a1)) { if (nm == 0) r = k; nm++; }
    if (r < 0) return snprintf(out, len, "no room called \"%s\"", a1);
    if (nm > 1) { l = snprintf(out, len, "%d rooms have \"%s\" - going to the first. Others:", nm, a1);
      for (int k = 0, shown = 0; k < D.nroom && shown < 8 && l < len - 60; k++) if (k != r && strstr(D.room[k].name, a1)) { l += snprintf(out + l, len - l, " %s", D.room[k].name); shown++; }
      l += snprintf(out + l, len - l, "\n"); }
    S.pending_room = r; audio_stop_music();   /* Build 19.1: the old room's music stops */
    return l + snprintf(out + l, len - l, "going to %s", D.room[r].name); }
  if (!strcmp(cmd, "goto")) { int r = find_room(a1); if (r < 0) return snprintf(out, len, "no room \"%s\"", a1); S.pending_room = r; audio_stop_music(); return snprintf(out, len, "going to %d %s", r, D.room[r].name); }   /* 19.1: the editor's room pick */
  if (!strcmp(cmd, "global")) {
    for (int v = 0; v < D.nvar; v++) if (D.var[v].insttype == -5 && !strcmp(D.var[v].name, a1)) { int id = D.var[v].varid; if (id < 0 || id >= S.nglob) break;
      if (a2[0]) { char *e; double x = strtod(a2, &e); val_free(&S.glob[id]); S.glob[id] = *e ? V_str(a2) : V_real(x); }
      char t[64]; return snprintf(out, len, "global.%s = %s", a1, S.glob[id].t == VT_ARR ? "(array)" : val_cstr(&S.glob[id], t, 64)); }
    return snprintf(out, len, "no global \"%s\"", a1); }
  if (!strcmp(cmd, "end")) { ut_end_game(); return snprintf(out, len, "game ended"); }
  if (!strcmp(cmd, "snapshot")) {   /* the runner's part of the app's snapshot report */
    extern int draw_snapshot(char *o, int len);
    int pl = find_object("obj_mainchara"); Inst *p = NULL; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == pl) p = S.inst[i];
    int l = snprintf(out, len, "RUNNER frame %d, room %d %s, %d instances, status %d%s\n", S.frame, S.room, D.room[S.room].name, ut_instance_count(), ut_status(), p ? "" : " (no player)");
    if (p) l += snprintf(out + l, len - l, "PLAYER at %.1f, %.1f depth %.0f\n", p->x, p->y, p->depth);
    int wins = 0, wvis = 0; for (int i = 0; i < S.ninst; i++) { Inst *in = S.inst[i]; if (in->alive && in->win) { wins++; wvis += in->visible; } }
    l += snprintf(out + l, len - l, "WINDOW OBJECTS alive %d (visible %d):", wins, wvis);
    for (int i = 0; i < S.ninst && l < len - 200; i++) { Inst *in = S.inst[i]; if (in->alive && in->win) l += snprintf(out + l, len - l, " %s(d%.0f%s)", D.obj[in->obj].name, in->depth, in->visible ? "" : ",hidden"); }
    l += snprintf(out + l, len - l, "\n");
    l += draw_snapshot(out + l, len - l);
    const char *m = ut_messages(); int ml = (int)strlen(m); if (ml > 3000) m += ml - 3000;
    l += snprintf(out + l, len - l, "RUNNER NOTES (last part):\n%s\n", m);
    return l; }
  if (!strcmp(cmd, "layers")) {   /* diagnostics: how full each plane is, and the text inside each window */
    const char *pn[] = { "floor", "figures", "top", "windows", "back" }; int l = 0;
    for (int p = 0; p < UT_PL_COUNT; p++) { const uint32_t *P = ut_layer_argb(p); int n = 0; for (int i = 0; i < UT_W * UT_H; i += 2) n += (P[i] >> 24) != 0;
      l += snprintf(out + l, len - l, "%s %.1f%%  ", pn[p], n * 200.0 / (UT_W * UT_H)); }
    static UtVoxel vb[40000]; int nv = ut_voxels(vb, 40000); int bx[64]; int nb = ut_window_boxes(bx, 16);
    l += snprintf(out + l, len - l, "| voxels %d | windows %d", nv, nb);
    const uint32_t *Wp = ut_layer_argb(UT_PL_WIN);
    for (int b = 0; b < nb && l < len - 80; b++) { int t = 0;
      for (int y = bx[b * 4 + 1] + 14; y < bx[b * 4 + 1] + bx[b * 4 + 3] - 14; y += 2) for (int x = bx[b * 4] + 14; x < bx[b * 4] + bx[b * 4 + 2] - 14; x += 2) { uint32_t c = Wp[y * UT_W + x]; t += (c >> 24) && (c & 0xFFFFFF); }
      l += snprintf(out + l, len - l, " [%dx%d text %d]", bx[b * 4 + 2] / 2, bx[b * 4 + 3] / 2, t); }
    return l; }
  return snprintf(out, len, "unknown command (type help)");
}
