// ut_builtins.c - built-in variables and the GameMaker functions Undertale calls (instances, maths, strings, ds_map, rooms,
// keyboard, collision, motion, paths, drawing wrappers, misc). Files/saves: ut_files.c. Sound: ut_audio.c.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <ctype.h>

#define NOONE -4
static double A(int argc, Value *v, int i) { return i < argc ? val_real(&v[i]) : 0; }
static const char *AS(int argc, Value *v, int i, char *tmp) { return i < argc ? val_cstr(&v[i], tmp, 64) : ""; }
#define ARG(i) A(argc, argv, i)
#define ARGS(i) AS(argc, argv, i, tmp##i)
#define TMP char tmp0[64], tmp1[64], tmp2[64], tmp3[64]; (void)tmp0; (void)tmp1; (void)tmp2; (void)tmp3
#define RET(x) (*ret = V_real(x))
#define F(name) static void name(Ctx *c, Value *ret, int argc, Value *argv)
#define UNUSED (void)c; (void)ret; (void)argc; (void)argv

/* ================= built-in variables ================= */
enum { B_x, B_y, B_xprevious, B_yprevious, B_xstart, B_ystart, B_hspeed, B_vspeed, B_speed, B_direction, B_friction, B_gravity,
  B_gravity_direction, B_sprite_index, B_image_index, B_image_speed, B_image_xscale, B_image_yscale, B_image_angle, B_image_alpha,
  B_image_blend, B_image_number, B_sprite_width, B_sprite_height, B_bbox_left, B_bbox_right, B_bbox_top, B_bbox_bottom, B_depth,
  B_visible, B_solid, B_persistent, B_object_index, B_id, B_alarm, B_mask_index, B_path_position, B_path_speed, B_path_index,
  B_room, B_room_width, B_room_height, B_room_speed, B_room_persistent, B_room_first, B_room_last, B_fps, B_current_time,
  B_current_day, B_current_hour, B_current_month, B_current_weekday, B_current_year, B_current_minute, B_current_second,
  B_view_xview, B_view_yview, B_view_wview, B_view_hview, B_view_xport, B_view_yport, B_view_wport, B_view_hport, B_view_angle,
  B_view_current, B_view_visible, B_view_object, B_view_hborder, B_view_vborder, B_view_enabled,
  B_background_alpha, B_background_blend, B_background_color, B_background_foreground, B_background_height, B_background_hspeed,
  B_background_htiled, B_background_index, B_background_visible, B_background_vspeed, B_background_vtiled, B_background_width,
  B_background_x, B_background_y, B_keyboard_lastchar, B_keyboard_key, B_mouse_x, B_mouse_y, B_os_type, B_working_directory,
  B_argument, B_argument0, B_argument_count = B_argument0 + 16, B_async_load, B_application_surface, B_undefined, B_instance_count,
  B_COUNT };
static const char *bnames[B_COUNT];
static void bn_init(void) {
  static int done; if (done) return; done = 1;
  const char *n[] = { "x","y","xprevious","yprevious","xstart","ystart","hspeed","vspeed","speed","direction","friction","gravity",
    "gravity_direction","sprite_index","image_index","image_speed","image_xscale","image_yscale","image_angle","image_alpha",
    "image_blend","image_number","sprite_width","sprite_height","bbox_left","bbox_right","bbox_top","bbox_bottom","depth",
    "visible","solid","persistent","object_index","id","alarm","mask_index","path_position","path_speed","path_index",
    "room","room_width","room_height","room_speed","room_persistent","room_first","room_last","fps","current_time",
    "current_day","current_hour","current_month","current_weekday","current_year","current_minute","current_second",
    "view_xview","view_yview","view_wview","view_hview","view_xport","view_yport","view_wport","view_hport","view_angle",
    "view_current","view_visible","view_object","view_hborder","view_vborder","view_enabled",
    "background_alpha","background_blend","background_color","background_foreground","background_height","background_hspeed",
    "background_htiled","background_index","background_visible","background_vspeed","background_vtiled","background_width",
    "background_x","background_y","keyboard_lastchar","keyboard_key","mouse_x","mouse_y","os_type","working_directory",
    "argument" };
  for (int i = 0; i < (int)(sizeof n / sizeof *n); i++) bnames[i] = n[i];
  static char an[16][12]; for (int i = 0; i < 16; i++) { snprintf(an[i], 12, "argument%d", i); bnames[B_argument0 + i] = an[i]; }
  bnames[B_argument_count] = "argument_count"; bnames[B_async_load] = "async_load"; bnames[B_application_surface] = "application_surface";
  bnames[B_undefined] = "undefined"; bnames[B_instance_count] = "instance_count";
}
int builtin_var_id(const char *name) { bn_init(); for (int i = 0; i < B_COUNT; i++) if (bnames[i] && !strcmp(bnames[i], name)) return i; return -1; }

static double now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }
static double t0_ms = -1;

int bv_get(Ctx *c, Inst *i, int b, int idx, Value *out) {
  int k = idx < 0 ? 0 : idx; if (k > 7 && b >= B_view_xview && b <= B_background_y) k = 7;
  RoomView *V = &S.view[k]; RoomBg *G = &S.bg[k];
  time_t tt = time(NULL); struct tm *tm = localtime(&tt);
  switch (b) {
    case B_room: *out = V_real(S.room); return 1;
    case B_room_width: *out = V_real(S.room_w); return 1;
    case B_room_height: *out = V_real(S.room_h); return 1;
    case B_room_speed: *out = V_real(S.room_speed); return 1;
    case B_room_persistent: *out = V_real(S.room_persistent); return 1;
    case B_room_first: *out = V_real(D.nroomorder ? D.roomorder[0] : 0); return 1;
    case B_room_last: *out = V_real(D.nroomorder ? D.roomorder[D.nroomorder - 1] : 0); return 1;
    case B_fps: *out = V_real(S.room_speed); return 1;
    case B_current_time: if (t0_ms < 0) t0_ms = now_ms(); *out = V_real((double)S.frame * 1000.0 / 30.0); return 1;
    case B_current_day: *out = V_real(tm->tm_mday); return 1;
    case B_current_hour: *out = V_real(tm->tm_hour); return 1;
    case B_current_minute: *out = V_real(tm->tm_min); return 1;
    case B_current_second: *out = V_real(tm->tm_sec); return 1;
    case B_current_month: *out = V_real(tm->tm_mon + 1); return 1;
    case B_current_year: *out = V_real(tm->tm_year + 1900); return 1;
    case B_current_weekday: *out = V_real(tm->tm_wday); return 1;
    case B_view_xview: *out = V_real(V->xv); return 1; case B_view_yview: *out = V_real(V->yv); return 1;
    case B_view_wview: *out = V_real(V->wv); return 1; case B_view_hview: *out = V_real(V->hv); return 1;
    case B_view_xport: *out = V_real(V->xp); return 1; case B_view_yport: *out = V_real(V->yp); return 1;
    case B_view_wport: *out = V_real(V->wp); return 1; case B_view_hport: *out = V_real(V->hp); return 1;
    case B_view_angle: *out = V_real(view_ang[idx < 0 ? 0 : idx > 7 ? 7 : idx]); return 1;
    case B_view_current: *out = V_real(S.view_current); return 1;
    case B_view_visible: *out = V_real(V->enabled); return 1;
    case B_view_object: *out = V_real(V->obj); return 1;
    case B_view_hborder: *out = V_real(V->hb); return 1; case B_view_vborder: *out = V_real(V->vb); return 1;
    case B_view_enabled: *out = V_real(S.views_enabled); return 1;
    case B_background_color: *out = V_real(S.bgcolor); return 1;
    case B_background_visible: *out = V_real(G->enabled); return 1;
    case B_background_index: *out = V_real(G->bg); return 1;
    case B_background_x: *out = V_real(S.bgx[k]); return 1; case B_background_y: *out = V_real(S.bgy[k]); return 1;
    case B_background_hspeed: *out = V_real(G->hspeed); return 1; case B_background_vspeed: *out = V_real(G->vspeed); return 1;
    case B_background_htiled: *out = V_real(G->htiled); return 1; case B_background_vtiled: *out = V_real(G->vtiled); return 1;
    case B_background_foreground: *out = V_real(G->fg); return 1;
    case B_background_alpha: *out = V_real(1); return 1; case B_background_blend: *out = V_real(0xFFFFFF); return 1;
    case B_background_width: case B_background_height: { int bg = G->bg; int tp = bg >= 0 && bg < D.nbg ? D.bg[bg].tpag : -1;
      *out = V_real(tp < 0 ? 0 : b == B_background_width ? D.tp[tp].bw : D.tp[tp].bh); return 1; }
    case B_keyboard_lastchar: *out = V_str(""); return 1;
    case B_keyboard_key: *out = V_real(S.lastkey); return 1;
    case B_mouse_x: case B_mouse_y: *out = V_real(0); return 1;
    case B_os_type: *out = V_real(0); return 1;              /* os_windows: the game takes its PC code paths */
    case B_working_directory: *out = V_str(""); return 1;
    case B_argument: if (c && idx >= 0 && idx < c->argc) { val_copy(out, &c->args[idx]); return 1; } *out = V_undef(); return 1;
    case B_argument_count: *out = V_real(c ? c->argc : 0); return 1;
    case B_async_load: *out = V_real(-1); return 1;
    case B_application_surface: *out = V_real(UT_APP_SURFACE); return 1;   /* the 640x480 picture (writers scale text by its width) */
    case B_undefined: *out = V_undef(); return 1;
    case B_instance_count: *out = V_real(ut_instance_count()); return 1;
  }
  if (b >= B_argument0 && b < B_argument0 + 16) { int a = b - B_argument0; if (c && a < c->argc) { val_copy(out, &c->args[a]); return 1; } *out = V_undef(); return 1; }
  if (!i) { static int n; if (n++ < 20) ut_log("built-in %s read without instance (in %s)", bnames[b], vm_last_code); *out = V_real(0); return 1; }
  double l, t, r, bb;
  switch (b) {
    case B_x: *out = V_real(i->x); return 1; case B_y: *out = V_real(i->y); return 1;
    case B_xprevious: *out = V_real(i->xprev); return 1; case B_yprevious: *out = V_real(i->yprev); return 1;
    case B_xstart: *out = V_real(i->xstart); return 1; case B_ystart: *out = V_real(i->ystart); return 1;
    case B_hspeed: *out = V_real(i->hspeed); return 1; case B_vspeed: *out = V_real(i->vspeed); return 1;
    case B_speed: *out = V_real(i->speed); return 1; case B_direction: *out = V_real(i->dir); return 1;
    case B_friction: *out = V_real(i->friction); return 1; case B_gravity: *out = V_real(i->gravity); return 1;
    case B_gravity_direction: *out = V_real(i->gravdir); return 1;
    case B_sprite_index: *out = V_real(i->sprite); return 1; case B_image_index: *out = V_real(i->image_index); return 1;
    case B_image_speed: *out = V_real(i->image_speed); return 1;
    case B_image_xscale: *out = V_real(i->xscale); return 1; case B_image_yscale: *out = V_real(i->yscale); return 1;
    case B_image_angle: *out = V_real(i->angle); return 1; case B_image_alpha: *out = V_real(i->alpha); return 1;
    case B_image_blend: *out = V_real(i->blend); return 1;
    case B_image_number: *out = V_real(i->sprite >= 0 && i->sprite < D.nspr ? D.spr[i->sprite].nframes : 0); return 1;
    case B_sprite_width: *out = V_real(i->sprite >= 0 && i->sprite < D.nspr ? D.spr[i->sprite].w * i->xscale : 0); return 1;
    case B_sprite_height: *out = V_real(i->sprite >= 0 && i->sprite < D.nspr ? D.spr[i->sprite].h * i->yscale : 0); return 1;
    case B_bbox_left: inst_bbox(i, &l, &t, &r, &bb); *out = V_real(floor(l)); return 1;
    case B_bbox_right: inst_bbox(i, &l, &t, &r, &bb); *out = V_real(ceil(r) - 1); return 1;
    case B_bbox_top: inst_bbox(i, &l, &t, &r, &bb); *out = V_real(floor(t)); return 1;
    case B_bbox_bottom: inst_bbox(i, &l, &t, &r, &bb); *out = V_real(ceil(bb) - 1); return 1;
    case B_depth: *out = V_real(i->depth); return 1; case B_visible: *out = V_real(i->visible); return 1;
    case B_solid: *out = V_real(i->solid); return 1; case B_persistent: *out = V_real(i->persistent); return 1;
    case B_object_index: *out = V_real(i->obj); return 1; case B_id: *out = V_real(i->id); return 1;
    case B_alarm: *out = V_real(idx >= 0 && idx < UT_MAXALARM ? i->alarm[idx] : -1); return 1;
    case B_mask_index: *out = V_real(i->mask); return 1;
    case B_path_position: *out = V_real(i->path_pos); return 1; case B_path_speed: *out = V_real(i->path_speed); return 1;
    case B_path_index: *out = V_real(i->path); return 1;
  }
  *out = V_real(0); return 0;
}

int bv_set(Ctx *c, Inst *i, int b, int idx, const Value *v) {
  /* Build 13.1: a script may assign to its own arguments (argument2 = 1; argument[0] = ...) - Undyne's spear script
     scr_sr fixes 0 timers / speeds and picks random directions that way; we dropped those writes and her green-soul
     turns threw one spear and stopped */
  if (b >= B_argument0 && b < B_argument0 + 16) { int a = b - B_argument0;
    if (c && a < c->argc) { val_free(&c->args[a]); val_copy(&c->args[a], v); } return 1; }
  if (b == B_argument) { if (c && idx >= 0 && idx < c->argc) { val_free(&c->args[idx]); val_copy(&c->args[idx], v); } return 1; }
  double x = val_real(v); int k = idx < 0 ? 0 : idx; if (k > 7) k = 7;
  RoomView *V = &S.view[k]; RoomBg *G = &S.bg[k];
  switch (b) {
    case B_room: S.pending_room = (int)x; return 1;
    case B_room_speed: S.room_speed = (int)x; return 1;
    case B_room_persistent: S.room_persistent = (int)x; return 1;
    case B_view_xview: V->xv = (int)floor(x); return 1; case B_view_yview: V->yv = (int)floor(x); return 1;
    case B_view_wview: V->wv = (int)x; return 1; case B_view_hview: V->hv = (int)x; return 1;
    case B_view_xport: V->xp = (int)x; return 1; case B_view_yport: V->yp = (int)x; return 1;
    case B_view_wport: V->wp = (int)x; return 1; case B_view_hport: V->hp = (int)x; return 1;
    case B_view_visible: V->enabled = (int)x; return 1; case B_view_object: V->obj = (int)x; return 1;
    case B_view_hborder: V->hb = (int)x; return 1; case B_view_vborder: V->vb = (int)x; return 1;
    case B_view_enabled: S.views_enabled = (int)x; return 1; case B_view_angle: view_ang[k] = x; return 1;
    case B_background_color: S.bgcolor = (int)x; return 1;
    case B_background_visible: G->enabled = (int)x; return 1; case B_background_index: G->bg = (int)x; return 1;
    case B_background_x: S.bgx[k] = x; return 1; case B_background_y: S.bgy[k] = x; return 1;
    case B_background_hspeed: G->hspeed = (int)x; return 1; case B_background_vspeed: G->vspeed = (int)x; return 1;
    case B_background_htiled: G->htiled = (int)x; return 1; case B_background_vtiled: G->vtiled = (int)x; return 1;
    case B_background_foreground: G->fg = (int)x; return 1;
    case B_background_alpha: case B_background_blend: return 1;
    case B_keyboard_lastchar: case B_keyboard_key: return 1;
  }
  if (!i) return 0;
  switch (b) {
    case B_x: i->x = x; return 1; case B_y: i->y = x; return 1;
    case B_xprevious: i->xprev = x; return 1; case B_yprevious: i->yprev = x; return 1;
    case B_xstart: i->xstart = x; return 1; case B_ystart: i->ystart = x; return 1;
    case B_hspeed: i->hspeed = x; inst_set_speed(i); return 1; case B_vspeed: i->vspeed = x; inst_set_speed(i); return 1;
    case B_speed: i->speed = x; inst_set_hv(i); return 1;
    case B_direction: i->dir = fmod(fmod(x, 360) + 360, 360); inst_set_hv(i); return 1;
    case B_friction: i->friction = x; return 1; case B_gravity: i->gravity = x; return 1; case B_gravity_direction: i->gravdir = x; return 1;
    case B_sprite_index: if ((int)x != i->sprite) { i->sprite = (int)x; } return 1;
    case B_image_index: i->image_index = x; return 1; case B_image_speed: i->image_speed = x; return 1;
    case B_image_xscale: i->xscale = x; return 1; case B_image_yscale: i->yscale = x; return 1;
    case B_image_angle: i->angle = x; return 1; case B_image_alpha: i->alpha = x; return 1; case B_image_blend: i->blend = (int)x; return 1;
    case B_depth: i->depth = x; return 1; case B_visible: i->visible = (uint8_t)(x >= 0.5); return 1;
    case B_solid: i->solid = (uint8_t)(x >= 0.5); return 1; case B_persistent: i->persistent = (uint8_t)(x >= 0.5); return 1;
    case B_alarm: if (idx >= 0 && idx < UT_MAXALARM) i->alarm[idx] = x; return 1;
    case B_mask_index: i->mask = (int)x; return 1;
    case B_path_position: i->path_pos = x; return 1; case B_path_speed: i->path_speed = x; return 1;
  }
  static int n; if (n++ < 20) ut_log("write to read-only built-in %s (in %s)", bnames[b], vm_last_code);
  return 0;
}

/* ================= functions ================= */
void reg(const char *name, BuiltinFn fn) {
  for (int i = 0; i < D.nfunc; i++) if (D.func[i].kind != FN_SCRIPT && !strcmp(D.func[i].name, name)) { D.func[i].kind = FN_BUILTIN; D.func[i].fn = fn; }
}

/* ---- instances ---- */
F(f_instance_create) { UNUSED; Inst *n = inst_create(ARG(0), ARG(1), (int)ARG(2), 1); RET(n ? n->id : NOONE); }
F(f_instance_destroy) { UNUSED; if (c->self) inst_destroy(c->self, 1); }
F(f_action_kill_object) { UNUSED; if (c->self) inst_destroy(c->self, 1); }
static int match(Inst *n, int t) { if (!n->alive || n->deactivated) return 0; if (t == -3) return 1; if (t >= UT_IDBASE) return n->id == t; return t >= 0 && obj_is(n->obj, t); }
F(f_instance_exists) { UNUSED; int t = (int)ARG(0); if (t == -1) { RET(c->self != NULL); return; }
  for (int i = 0; i < S.ninst; i++) if (match(S.inst[i], t)) { RET(1); return; } RET(0); }
F(f_instance_number) { UNUSED; int t = (int)ARG(0), n = 0; for (int i = 0; i < S.ninst; i++) n += match(S.inst[i], t); RET(n); }
F(f_instance_find) { UNUSED; int t = (int)ARG(0), k = (int)ARG(1);
  for (int i = 0; i < S.ninst; i++) if (match(S.inst[i], t) && k-- == 0) { RET(S.inst[i]->id); return; } RET(NOONE); }
F(f_instance_position) { UNUSED; double x = ARG(0), y = ARG(1); int t = (int)ARG(2);
  for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (match(n, t) && inst_collide_point(n, x, y, 1)) { RET(n->id); return; } } RET(NOONE); }
F(f_instance_change) { UNUSED; Inst *i = c->self; if (!i) return; int perf = (int)ARG(1);
  if (perf) event_run(i, 1, 0); int o = (int)ARG(0); if (o < 0 || o >= D.nobj) return;
  i->obj = o; Object *ob = &D.obj[o]; i->sprite = ob->sprite; i->mask = ob->mask; i->visible = (uint8_t)ob->visible; i->solid = (uint8_t)ob->solid;
  i->persistent = (uint8_t)ob->persistent; i->depth = ob->depth;
  if (perf) event_run(i, 0, 0); }
F(f_instance_activate_all) { UNUSED; for (int i = 0; i < S.ninst; i++) S.inst[i]->deactivated = 0; }
F(f_instance_activate_object) { UNUSED; int t = (int)ARG(0);
  for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (!n->alive) continue; if (t == -3 || (t >= UT_IDBASE ? n->id == t : t >= 0 && obj_is(n->obj, t))) n->deactivated = 0; } }
F(f_instance_deactivate_all) { UNUSED; int notme = (int)ARG(0); for (int i = 0; i < S.ninst; i++) if (!(notme && S.inst[i] == c->self)) S.inst[i]->deactivated = 1; }

/* ---- collisions ---- */
static int coll_any(Ctx *c, int t, int notme, int (*test)(Inst *, void *), void *arg) {
  for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (!match(n, t)) continue; if (notme && n == c->self) continue; if (test(n, arg)) return n->id; }
  return NOONE;
}
typedef struct { double a, b, c, d; int prec; } CA;
static int t_rect(Inst *n, void *p) { CA *a = p; return inst_collide_rect(n, a->a, a->b, a->c, a->d, a->prec); }
static int t_point(Inst *n, void *p) { CA *a = p; return inst_collide_point(n, a->a, a->b, a->prec); }
static int t_line(Inst *n, void *p) { CA *a = p; double l, t, r, b; inst_bbox(n, &l, &t, &r, &b);
  double len = hypot(a->c - a->a, a->d - a->b); int steps = (int)ceil(len) + 1;
  for (int k = 0; k <= steps; k++) { double f = steps ? (double)k / steps : 0, x = a->a + (a->c - a->a) * f, y = a->b + (a->d - a->b) * f;
    if (x >= l && x < r && y >= t && y < b && (!a->prec || inst_collide_point(n, x, y, 1))) return 1; }
  return 0; }
static int t_circle(Inst *n, void *p) { CA *a = p; double l, t, r, b; inst_bbox(n, &l, &t, &r, &b);
  double cx = fmax(l, fmin(a->a, r)), cy = fmax(t, fmin(a->b, b)); if (hypot(cx - a->a, cy - a->b) > a->c) return 0;
  if (!a->prec) return 1;
  for (double y = floor(fmax(t, a->b - a->c)); y < fmin(b, a->b + a->c + 1); y++) for (double x = floor(fmax(l, a->a - a->c)); x < fmin(r, a->a + a->c + 1); x++)
    if (hypot(x - a->a, y - a->b) <= a->c && inst_collide_point(n, x, y, 1)) return 1;
  return 0; }
F(f_collision_rectangle) { UNUSED; CA a = { ARG(0), ARG(1), ARG(2), ARG(3), (int)ARG(5) }; RET(coll_any(c, (int)ARG(4), (int)ARG(6), t_rect, &a)); }
F(f_collision_point) { UNUSED; CA a = { ARG(0), ARG(1), 0, 0, (int)ARG(3) }; RET(coll_any(c, (int)ARG(2), (int)ARG(4), t_point, &a)); }
F(f_collision_line) { UNUSED; CA a = { ARG(0), ARG(1), ARG(2), ARG(3), (int)ARG(5) }; RET(coll_any(c, (int)ARG(4), (int)ARG(6), t_line, &a)); }
F(f_collision_circle) { UNUSED; CA a = { ARG(0), ARG(1), ARG(2), 0, (int)ARG(4) }; RET(coll_any(c, (int)ARG(3), (int)ARG(5), t_circle, &a)); }
F(f_distance_to_point) { UNUSED; if (!c->self) { RET(0); return; } double l, t, r, b; inst_bbox(c->self, &l, &t, &r, &b);
  double x = ARG(0), y = ARG(1), dx = x < l ? l - x : x > r ? x - r : 0, dy = y < t ? t - y : y > b ? y - b : 0; RET(hypot(dx, dy)); }
F(f_distance_to_object) { UNUSED; if (!c->self) { RET(0); return; } int t = (int)ARG(0); double best = 1e10;
  double l, tt, r, b; inst_bbox(c->self, &l, &tt, &r, &b);
  for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (!match(n, t) || n == c->self) continue; double L, T, R, B; inst_bbox(n, &L, &T, &R, &B);
    double dx = L > r ? L - r : l > R ? l - R : 0, dy = T > b ? T - b : tt > B ? tt - B : 0; double d = hypot(dx, dy); if (d < best) best = d; }
  RET(best); }

/* ---- motion ---- */
F(f_move_towards_point) { UNUSED; Inst *i = c->self; if (!i) return; double dx = ARG(0) - i->x, dy = ARG(1) - i->y;
  i->dir = atan2(-dy, dx) * 180 / M_PI; if (i->dir < 0) i->dir += 360; i->speed = ARG(2); inst_set_hv(i); }
F(f_move_snap) { UNUSED; Inst *i = c->self; if (!i) return; double h = ARG(0), v = ARG(1);
  if (h > 0) i->x = floor(i->x / h + 0.5) * h; if (v > 0) i->y = floor(i->y / v + 0.5) * v; }
static int rel_flag;
F(f_action_set_relative) { UNUSED; rel_flag = (int)ARG(0); }
F(f_action_move) { TMP; UNUSED; Inst *i = c->self; if (!i) return; const char *d = ARGS(0); static const int dirs[9] = { 225, 270, 315, 180, -1, 0, 135, 90, 45 };
  int pick[9], n = 0; for (int k = 0; k < 9 && d[k]; k++) if (d[k] == '1') pick[n++] = k; if (!n) return;
  int k = pick[(int)(ut_random() * n)]; if (dirs[k] < 0) { i->speed = 0; } else { i->dir = dirs[k]; i->speed = rel_flag ? i->speed + ARG(1) : ARG(1); } inst_set_hv(i); }
F(f_action_move_point) { UNUSED; Inst *i = c->self; if (!i) return; double x = ARG(0), y = ARG(1); if (rel_flag) { x += i->x; y += i->y; }
  i->dir = atan2(-(y - i->y), x - i->x) * 180 / M_PI; if (i->dir < 0) i->dir += 360; i->speed = ARG(2); inst_set_hv(i); }
F(f_action_move_to) { UNUSED; Inst *i = c->self; if (!i) return; if (rel_flag) { i->x += ARG(0); i->y += ARG(1); } else { i->x = ARG(0); i->y = ARG(1); } }
F(f_action_set_alarm) { UNUSED; Inst *i = c->self; if (!i) return; int a = (int)ARG(1); if (a >= 0 && a < UT_MAXALARM) i->alarm[a] = rel_flag ? i->alarm[a] + ARG(0) : ARG(0); }
F(f_action_set_friction) { UNUSED; if (c->self) c->self->friction = rel_flag ? c->self->friction + ARG(0) : ARG(0); }
F(f_action_set_gravity) { UNUSED; if (c->self) { c->self->gravdir = ARG(0); c->self->gravity = rel_flag ? c->self->gravity + ARG(1) : ARG(1); } }
F(f_action_set_hspeed) { UNUSED; if (c->self) { c->self->hspeed = rel_flag ? c->self->hspeed + ARG(0) : ARG(0); inst_set_speed(c->self); } }
F(f_action_set_motion) { UNUSED; Inst *i = c->self; if (!i) return; if (rel_flag) { double r = ARG(0) * M_PI / 180; i->hspeed += ARG(1) * cos(r); i->vspeed -= ARG(1) * sin(r); inst_set_speed(i); }
  else { i->dir = ARG(0); i->speed = ARG(1); inst_set_hv(i); } }
F(f_action_create_object) { UNUSED; double x = ARG(1), y = ARG(2); if (rel_flag && c->self) { x += c->self->x; y += c->self->y; } inst_create(x, y, (int)ARG(0), 1); }
F(f_action_previous_room) { UNUSED; for (int k = 1; k < D.nroomorder; k++) if (D.roomorder[k] == S.room) { S.pending_room = D.roomorder[k - 1]; return; } }
F(f_path_start) { UNUSED; Inst *i = c->self; if (!i) return; int p = (int)ARG(0); if (p < 0 || p >= D.npath) return;
  Path *pa = &D.path[p]; i->path = p; i->path_speed = ARG(1); i->path_end = (int)ARG(2); i->path_pos = 0; i->path_scale = 1;
  double x0 = pa->npts ? pa->pts[0] : 0, y0 = pa->npts ? pa->pts[1] : 0;
  if ((int)ARG(3)) { i->path_xstart = 0; i->path_ystart = 0; i->x = x0; i->y = y0; } else { i->path_xstart = i->x - x0; i->path_ystart = i->y - y0; }
  i->speed = 0; inst_set_hv(i); }
F(f_path_end) { UNUSED; if (c->self) c->self->path = -1; }

/* ---- maths ---- */
F(f_abs) { UNUSED; RET(fabs(ARG(0))); } F(f_floor) { UNUSED; RET(floor(ARG(0))); } F(f_ceil) { UNUSED; RET(ceil(ARG(0))); }
F(f_round) { UNUSED; RET(nearbyint(ARG(0))); } F(f_sqr) { UNUSED; RET(ARG(0) * ARG(0)); } F(f_sqrt) { UNUSED; RET(sqrt(ARG(0))); }
F(f_power) { UNUSED; RET(pow(ARG(0), ARG(1))); } F(f_sin) { UNUSED; RET(sin(ARG(0))); } F(f_cos) { UNUSED; RET(cos(ARG(0))); }
F(f_degtorad) { UNUSED; RET(ARG(0) * M_PI / 180); }
F(f_darctan2) { UNUSED; RET(atan2(ARG(0), ARG(1)) * 180 / M_PI); }
F(f_min) { UNUSED; double m = argc ? ARG(0) : 0; for (int i = 1; i < argc; i++) if (ARG(i) < m) m = ARG(i); RET(m); }
F(f_max) { UNUSED; double m = argc ? ARG(0) : 0; for (int i = 1; i < argc; i++) if (ARG(i) > m) m = ARG(i); RET(m); }
F(f_random) { UNUSED; RET(ut_random() * ARG(0)); }
F(f_irandom) { UNUSED; RET(floor(ut_random() * (floor(ARG(0)) + 1))); }
F(f_randomize) { UNUSED; S.rng = getenv("UT_FIXED_SEED") ? (uint32_t)atoi(getenv("UT_FIXED_SEED")) | 1 : ((uint32_t)time(NULL) | 1); }
F(f_choose) { UNUSED; if (!argc) { RET(0); return; } val_copy(ret, &argv[(int)(ut_random() * argc) % argc]); }
F(f_point_direction) { UNUSED; double d = atan2(-(ARG(3) - ARG(1)), ARG(2) - ARG(0)) * 180 / M_PI; if (d < 0) d += 360; RET(d); }
F(f_point_distance) { UNUSED; RET(hypot(ARG(2) - ARG(0), ARG(3) - ARG(1))); }
F(f_lengthdir_x) { UNUSED; RET(ARG(0) * cos(ARG(1) * M_PI / 180)); }
F(f_lengthdir_y) { UNUSED; RET(-ARG(0) * sin(ARG(1) * M_PI / 180)); }
F(f_make_color_rgb) { UNUSED; RET((int)ARG(0) | ((int)ARG(1) << 8) | ((int)ARG(2) << 16)); }
F(f_make_color_hsv) { UNUSED; double h = ARG(0) / 255 * 360, s = ARG(1) / 255, v = ARG(2) / 255; double cc = v * s, x = cc * (1 - fabs(fmod(h / 60, 2) - 1)), m = v - cc, r, g, b;
  if (h < 60) { r = cc; g = x; b = 0; } else if (h < 120) { r = x; g = cc; b = 0; } else if (h < 180) { r = 0; g = cc; b = x; }
  else if (h < 240) { r = 0; g = x; b = cc; } else if (h < 300) { r = x; g = 0; b = cc; } else { r = cc; g = 0; b = x; }
  RET((int)lrint((r + m) * 255) | ((int)lrint((g + m) * 255) << 8) | ((int)lrint((b + m) * 255) << 16)); }
F(f_merge_color) { UNUSED; int a = (int)ARG(0), b = (int)ARG(1); double t = ARG(2); int r = 0;
  for (int s = 0; s < 24; s += 8) { double x = ((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t; r |= ((int)x & 255) << s; } RET(r); }
F(f_is_undefined) { UNUSED; RET(argc && argv[0].t == VT_UNDEF); }
F(f_real) { UNUSED; if (argc && argv[0].t == VT_STR) RET(atof(argv[0].s->s)); else RET(ARG(0)); }
F(f_date_current_datetime) { UNUSED; RET((double)time(NULL) / 86400.0 + 25569.0); }

/* ---- strings ---- */
F(f_string) { UNUSED; char t[64]; if (argc && argv[0].t == VT_STR) val_copy(ret, &argv[0]); else *ret = V_str(argc ? val_cstr(&argv[0], t, 64) : ""); }
static Value strv(Value *v, int argc, int i) { if (i < argc && v[i].t == VT_STR) return v[i]; static Value e; static Str es = { -1, 0 }; e.t = VT_STR; e.s = &es; return e; }
#define SV(i) strv(argv, argc, i).s
F(f_string_length) { UNUSED; RET(SV(0)->len); }
F(f_string_byte_length) { UNUSED; RET(SV(0)->len); }
F(f_string_char_at) { UNUSED; Str *s = SV(0); int i = (int)nearbyint(ARG(1)); if (i < 1) i = 1; if (i > s->len) { *ret = V_str(""); return; } *ret = V_strn(str_new(s->s + i - 1, 1)); }
F(f_string_copy) { UNUSED; Str *s = SV(0); int i = (int)nearbyint(ARG(1)), n = (int)nearbyint(ARG(2)); if (i < 1) i = 1; if (i > s->len) { *ret = V_str(""); return; }
  if (n < 0) n = 0; if (i - 1 + n > s->len) n = s->len - i + 1; *ret = V_strn(str_new(s->s + i - 1, n)); }
F(f_string_delete) { UNUSED; Str *s = SV(0); int i = (int)nearbyint(ARG(1)), n = (int)nearbyint(ARG(2)); if (i < 1 || i > s->len || n <= 0) { val_copy(ret, &argv[0]); return; }
  if (i - 1 + n > s->len) n = s->len - i + 1; Str *r = str_new(s->s, i - 1); Str *r2 = str_fmt("%s%s", r->s, s->s + i - 1 + n); str_unref(r); *ret = V_strn(r2); }
F(f_string_pos) { UNUSED; Str *sub = SV(0), *s = SV(1); if (!sub->len) { RET(0); return; } const char *p = strstr(s->s, sub->s); RET(p ? (double)(p - s->s + 1) : 0); }
F(f_string_replace_all) { UNUSED; Str *s = SV(0), *a = SV(1), *b = SV(2); if (!a->len) { val_copy(ret, &argv[0]); return; }
  size_t cap = s->len + 16, n = 0; char *o = malloc(cap); const char *p = s->s;
  for (;;) { const char *q = strstr(p, a->s); size_t seg = q ? (size_t)(q - p) : strlen(p); size_t need = n + seg + b->len + 1; if (need > cap) { cap = need * 2; o = realloc(o, cap); }
    memcpy(o + n, p, seg); n += seg; if (!q) break; memcpy(o + n, b->s, b->len); n += b->len; p = q + a->len; }
  *ret = V_strn(str_new(o, (int)n)); free(o); }
F(f_string_lower) { UNUSED; Str *s = str_new(SV(0)->s, SV(0)->len); for (int i = 0; i < s->len; i++) s->s[i] = (char)tolower((unsigned char)s->s[i]); *ret = V_strn(s); }
F(f_string_upper) { UNUSED; Str *s = str_new(SV(0)->s, SV(0)->len); for (int i = 0; i < s->len; i++) s->s[i] = (char)toupper((unsigned char)s->s[i]); *ret = V_strn(s); }
F(f_string_repeat) { UNUSED; Str *s = SV(0); int n = (int)ARG(1); if (n < 0) n = 0; Str *r = malloc(sizeof(Str) + (size_t)s->len * n + 1); r->refc = 1; r->len = 0;
  for (int i = 0; i < n; i++) { memcpy(r->s + r->len, s->s, s->len); r->len += s->len; } r->s[r->len] = 0; *ret = V_strn(r); }
F(f_chr) { UNUSED; char b[2] = { (char)(int)ARG(0), 0 }; *ret = V_strn(str_new(b, 1)); }
F(f_ord) { UNUSED; Str *s = SV(0); RET(s->len ? (unsigned char)s->s[0] : 0); }
F(f_string_width) { UNUSED; char t[64]; RET(text_width(argc ? val_cstr(&argv[0], t, 64) : "")); }
F(f_string_height) { UNUSED; char t[64]; RET(text_height(argc ? val_cstr(&argv[0], t, 64) : "")); }

/* ---- ds_map ---- */
typedef struct { Value *k, *v; int n, cap; int used; } DsMap;
static DsMap *maps; static int nmaps;
static int key_eq(const Value *a, const Value *b) { if (a->t != b->t) return 0; if (a->t == VT_STR) return a->s->len == b->s->len && !memcmp(a->s->s, b->s->s, a->s->len); return a->r == b->r; }
/* maps are small except the game's text table: index by a hash for speed */
typedef struct { int *slot; int cap; } MapIdx; static MapIdx *midx;
static unsigned key_hash(const Value *k) { if (k->t == VT_STR) { unsigned h = 2166136261u; for (int i = 0; i < k->s->len; i++) h = (h ^ (unsigned char)k->s->s[i]) * 16777619u; return h; }
  uint64_t b; memcpy(&b, &k->r, 8); return (unsigned)(b ^ (b >> 29)) * 2654435761u; }
static void midx_rebuild(int m) { DsMap *M = &maps[m]; MapIdx *X = &midx[m]; free(X->slot); X->cap = 16; while (X->cap < M->n * 2 + 8) X->cap *= 2;
  X->slot = malloc(sizeof(int) * X->cap); for (int i = 0; i < X->cap; i++) X->slot[i] = -1;
  for (int i = 0; i < M->n; i++) { unsigned h = key_hash(&M->k[i]) & (X->cap - 1); while (X->slot[h] >= 0) h = (h + 1) & (X->cap - 1); X->slot[h] = i; } }
static int map_find(int m, const Value *k) { if (m < 0 || m >= nmaps || !maps[m].used) return -2; MapIdx *X = &midx[m]; if (!X->cap) return -1;
  unsigned h = key_hash(k) & (X->cap - 1); while (X->slot[h] >= 0) { if (key_eq(&maps[m].k[X->slot[h]], k)) return X->slot[h]; h = (h + 1) & (X->cap - 1); } return -1; }
static void map_put(int m, const Value *k, const Value *v, int replace) {
  int i = map_find(m, k); if (i == -2) { static int n; if (n++ < 10) ut_log("ds_map %d does not exist", m); return; }
  DsMap *M = &maps[m];
  if (i >= 0) { if (replace) { val_free(&M->v[i]); val_copy(&M->v[i], v); } return; }
  if (M->n >= M->cap) { M->cap = M->cap ? M->cap * 2 : 16; M->k = realloc(M->k, sizeof(Value) * M->cap); M->v = realloc(M->v, sizeof(Value) * M->cap); }
  val_copy(&M->k[M->n], k); val_copy(&M->v[M->n], v); M->n++;
  MapIdx *X = &midx[m]; if (M->n * 2 >= X->cap) midx_rebuild(m);
  else { unsigned h = key_hash(k) & (X->cap - 1); while (X->slot[h] >= 0) h = (h + 1) & (X->cap - 1); X->slot[h] = M->n - 1; }
}
F(f_ds_map_create) { UNUSED; int m = -1; for (int i = 0; i < nmaps; i++) if (!maps[i].used) { m = i; break; }
  if (m < 0) { m = nmaps++; maps = realloc(maps, sizeof(DsMap) * nmaps); midx = realloc(midx, sizeof(MapIdx) * nmaps); }
  memset(&maps[m], 0, sizeof(DsMap)); memset(&midx[m], 0, sizeof(MapIdx)); maps[m].used = 1; midx_rebuild(m); RET(m); }
F(f_ds_map_add) { UNUSED; if (argc >= 3) map_put((int)ARG(0), &argv[1], &argv[2], 0); }
F(f_ds_map_set) { UNUSED; if (argc >= 3) map_put((int)ARG(0), &argv[1], &argv[2], 1); }
F(f_ds_map_find_value) { UNUSED; int m = (int)ARG(0); int i = argc >= 2 ? map_find(m, &argv[1]) : -1; if (i >= 0) val_copy(ret, &maps[m].v[i]); else *ret = V_undef(); }
F(f_ds_map_delete) { UNUSED; int m = (int)ARG(0); int i = argc >= 2 ? map_find(m, &argv[1]) : -1; if (i < 0) return; DsMap *M = &maps[m];
  val_free(&M->k[i]); val_free(&M->v[i]); M->k[i] = M->k[M->n - 1]; M->v[i] = M->v[M->n - 1]; M->n--; midx_rebuild(m); }
F(f_ds_map_destroy) { UNUSED; int m = (int)ARG(0); if (m < 0 || m >= nmaps || !maps[m].used) return; DsMap *M = &maps[m];
  for (int i = 0; i < M->n; i++) { val_free(&M->k[i]); val_free(&M->v[i]); } free(M->k); free(M->v); free(midx[m].slot); memset(M, 0, sizeof *M); memset(&midx[m], 0, sizeof(MapIdx)); }

/* ---- scripts / events ---- */
F(f_script_execute) { UNUSED; int s = (int)ARG(0); if (s < 0 || s >= D.nscr) { RET(0); return; }
  vm_run(D.scr[s].ccode, c->self, c->other, argv + 1, argc - 1, ret, c->ev); }
F(f_event_user) { UNUSED; if (c->self) event_run(c->self, 7, 10 + (int)ARG(0)); }
F(f_event_perform) { UNUSED; if (c->self) event_run(c->self, (int)ARG(0), (int)ARG(1)); }
F(f_event_inherited) { UNUSED; if (!c->self || c->ev.obj < 0) return; int p = D.obj[c->ev.obj].parent; if (p >= 0) event_run_obj(c->self, p, c->ev.type, c->ev.sub); }

/* ---- rooms / game ---- */
static int order_pos(int r) { for (int k = 0; k < D.nroomorder; k++) if (D.roomorder[k] == r) return k; return -1; }
F(f_room_goto) { UNUSED; S.pending_room = (int)ARG(0); }
F(f_room_goto_next) { UNUSED; int k = order_pos(S.room); if (k >= 0 && k + 1 < D.nroomorder) S.pending_room = D.roomorder[k + 1]; }
F(f_room_goto_previous) { UNUSED; int k = order_pos(S.room); if (k > 0) S.pending_room = D.roomorder[k - 1]; }
F(f_room_next) { UNUSED; int k = order_pos((int)ARG(0)); RET(k >= 0 && k + 1 < D.nroomorder ? D.roomorder[k + 1] : -1); }
F(f_room_previous) { UNUSED; int k = order_pos((int)ARG(0)); RET(k > 0 ? D.roomorder[k - 1] : -1); }
F(f_room_restart) { UNUSED; S.pending_room = S.room; }
F(f_room_get_name) { UNUSED; int r = (int)ARG(0); *ret = V_str(r >= 0 && r < D.nroom ? D.room[r].name : ""); }
F(f_room_set_persistent) { UNUSED; int r = (int)ARG(0); if (r == S.room) S.room_persistent = (int)ARG(1); if (r >= 0 && r < D.nroom) D.room[r].persistent = (int)ARG(1); }
F(f_game_end) { UNUSED; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 3); S.game_ended = 1; files_flush(); ut_log("game_end called"); }
F(f_game_restart) { UNUSED; for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive) event_run(S.inst[i], 7, 3); S.restart_req = 1; ut_log("game_restart called"); }

/* ---- keyboard / pads ---- */
F(f_keyboard_check) { UNUSED; int k = (int)ARG(0); if (k == 1) { for (int i = 2; i < 256; i++) if (S.key[i]) { RET(1); return; } RET(0); return; }
  if (k == 0) { for (int i = 2; i < 256; i++) if (S.key[i]) { RET(0); return; } RET(1); return; }
  RET(k > 0 && k < 256 ? S.key[k] : 0); }
F(f_keyboard_check_pressed) { UNUSED; int k = (int)ARG(0); if (k == 1) { for (int i = 2; i < 256; i++) if (S.key[i] && !S.key_prev[i]) { RET(1); return; } RET(0); return; }
  RET(k > 1 && k < 256 ? (S.key[k] && !S.key_prev[k]) : 0); }
F(f_keyboard_check_released) { UNUSED; int k = (int)ARG(0); RET(k > 1 && k < 256 ? (!S.key[k] && S.key_prev[k]) : 0); }
F(f_keyboard_clear) { UNUSED; int k = (int)ARG(0); if (k > 0 && k < 256) { S.key[k] = 0; S.key_prev[k] = 0; } }
F(f_keyboard_key_press) { UNUSED; int k = (int)ARG(0); if (k > 0 && k < 256) { S.key[k] = 1; } }
F(f_keyboard_key_release) { UNUSED; int k = (int)ARG(0); if (k > 0 && k < 256) { S.key[k] = 0; } }
F(f_zero) { UNUSED; RET(0); }
F(f_minus1) { UNUSED; RET(-1); }
F(f_noop) { UNUSED; }

/* ---- window / os ---- */
F(f_window_get_width) { UNUSED; RET(UT_W); } F(f_window_get_height) { UNUSED; RET(UT_H); }
F(f_os_get_language) { UNUSED; *ret = V_str("en"); } F(f_os_get_region) { UNUSED; *ret = V_str("US"); }
F(f_get_string_async) { UNUSED; RET(-1); }
F(f_variable_global_exists) { TMP; UNUSED; const char *n = ARGS(0);
  for (int i = 0; i < D.nvar; i++) if (D.var[i].insttype == -5 && !strcmp(D.var[i].name, n)) { int id = D.var[i].varid; RET(id >= 0 && id < S.nglob && S.glob[id].t != VT_UNDEF); return; }
  RET(0); }

/* ---- sprites / backgrounds / tiles ---- */
F(f_sprite_get_width) { UNUSED; int s = (int)ARG(0); RET(s >= 0 && s < D.nspr ? D.spr[s].w : 0); }
F(f_sprite_get_height) { UNUSED; int s = (int)ARG(0); RET(s >= 0 && s < D.nspr ? D.spr[s].h : 0); }
F(f_sprite_get_name) { UNUSED; int s = (int)ARG(0); *ret = V_str(s >= 0 && s < D.nspr ? D.spr[s].name : ""); }
F(f_sprite_exists) { UNUSED; int s = (int)ARG(0); RET(s >= 0 && s < D.nspr); }
F(f_sprite_replace) { TMP; UNUSED; static int n; if (n++ < 5) ut_log("sprite_replace(%d, \"%s\") ignored", (int)ARG(0), ARGS(1)); }
F(f_background_get_width) { UNUSED; int b = (int)ARG(0); int tp = b >= 0 && b < D.nbg ? D.bg[b].tpag : -1; RET(tp >= 0 ? D.tp[tp].bw : 0); }
F(f_background_get_height) { UNUSED; int b = (int)ARG(0); int tp = b >= 0 && b < D.nbg ? D.bg[b].tpag : -1; RET(tp >= 0 ? D.tp[tp].bh : 0); }
static int layer_has(double d) { for (int i = 0; i < S.ntiles; i++) if (S.tiles[i].depth == (int)d) return 1; return 0; }
F(f_tile_layer_shift) { UNUSED; int d = (int)ARG(0); double dx = ARG(1), dy = ARG(2); (void)layer_has;
  for (int i = 0; i < S.ntiles; i++) if (S.tiles[i].depth == d) { S.tiles[i].x += (int)dx; S.tiles[i].y += (int)dy; } }
F(f_tile_layer_hide) { UNUSED; int d = (int)ARG(0); for (int i = 0; i < S.ntiles; i++) if (S.tiles[i].depth == d) S.tiles[i].id |= (int)0x80000000; }
F(f_tile_layer_show) { UNUSED; int d = (int)ARG(0); for (int i = 0; i < S.ntiles; i++) if (S.tiles[i].depth == d) S.tiles[i].id &= 0x7FFFFFFF; }

/* ---- drawing wrappers ---- */
static double img_of(Ctx *c, double sub) { return sub < 0 && c->self ? c->self->image_index : sub; }
F(f_draw_sprite) { UNUSED; draw_sprite_gm((int)ARG(0), img_of(c, ARG(1)), ARG(2), ARG(3), 1, 1, 0, 0xFFFFFF, S.draw_alpha); }
F(f_draw_sprite_ext) { UNUSED; draw_sprite_gm((int)ARG(0), img_of(c, ARG(1)), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), (uint32_t)ARG(7), ARG(8)); }
F(f_draw_sprite_part) { UNUSED; draw_sprite_part_gm((int)ARG(0), img_of(c, ARG(1)), (int)ARG(2), (int)ARG(3), (int)ARG(4), (int)ARG(5), ARG(6), ARG(7), 1, 1, 0xFFFFFF, S.draw_alpha); }
F(f_draw_sprite_part_ext) { UNUSED; draw_sprite_part_gm((int)ARG(0), img_of(c, ARG(1)), (int)ARG(2), (int)ARG(3), (int)ARG(4), (int)ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), (uint32_t)ARG(10), ARG(11)); }
F(f_draw_sprite_stretched) { UNUSED; int s = (int)ARG(0); if (s < 0 || s >= D.nspr) return; Sprite *sp = &D.spr[s];
  double xs = sp->w ? ARG(4) / sp->w : 1, ys = sp->h ? ARG(5) / sp->h : 1;
  draw_sprite_gm(s, img_of(c, ARG(1)), ARG(2) + sp->ox * xs, ARG(3) + sp->oy * ys, xs, ys, 0, 0xFFFFFF, S.draw_alpha); }
F(f_draw_self) { UNUSED; Inst *i = c->self; if (i) draw_sprite_gm(i->sprite, i->image_index, i->x, i->y, i->xscale, i->yscale, i->angle, (uint32_t)i->blend, i->alpha); }
F(f_draw_background) { UNUSED; int b = (int)ARG(0); if (b >= 0 && b < D.nbg) draw_tpag(D.bg[b].tpag, ARG(1), ARG(2), 1, 1, 0, 0xFFFFFF, S.draw_alpha, 0, 0); }
F(f_draw_background_stretched) { UNUSED; int b = (int)ARG(0); if (b < 0 || b >= D.nbg || D.bg[b].tpag < 0) return; Tpag *t = &D.tp[D.bg[b].tpag];
  draw_tpag(D.bg[b].tpag, ARG(1), ARG(2), t->bw ? ARG(3) / t->bw : 1, t->bh ? ARG(4) / t->bh : 1, 0, 0xFFFFFF, S.draw_alpha, 0, 0); }
F(f_draw_background_part_ext) { UNUSED; int b = (int)ARG(0); if (b < 0 || b >= D.nbg) return;
  draw_tpag_part(D.bg[b].tpag, (int)ARG(1), (int)ARG(2), (int)ARG(3), (int)ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), (uint32_t)ARG(9), ARG(10)); }
F(f_draw_set_color) { UNUSED; S.draw_color = (uint32_t)ARG(0) & 0xFFFFFF; }
F(f_draw_set_alpha) { UNUSED; S.draw_alpha = ARG(0); }
F(f_draw_set_font) { UNUSED; S.draw_font = (int)ARG(0); }
F(f_draw_set_halign) { UNUSED; S.halign = (int)ARG(0); }
F(f_draw_set_circle_precision) { UNUSED; S.circle_prec = (int)ARG(0); }
static const char *txt(int argc, Value *argv, int i, char *t) { return i < argc ? val_cstr(&argv[i], t, 64) : ""; }
F(f_draw_text) { UNUSED; char t[64]; draw_text_gm(ARG(0), ARG(1), txt(argc, argv, 2, t), 1, 1, 0, S.draw_color, S.draw_alpha, -1, -1); }
F(f_draw_text_ext) { UNUSED; char t[64]; draw_text_gm(ARG(0), ARG(1), txt(argc, argv, 2, t), 1, 1, 0, S.draw_color, S.draw_alpha, (int)ARG(3), (int)ARG(4)); }
F(f_draw_text_transformed) { UNUSED; char t[64]; draw_text_gm(ARG(0), ARG(1), txt(argc, argv, 2, t), ARG(3), ARG(4), ARG(5), S.draw_color, S.draw_alpha, -1, -1); }
F(f_draw_text_transformed_color) { UNUSED; char t[64]; draw_text_gm(ARG(0), ARG(1), txt(argc, argv, 2, t), ARG(3), ARG(4), ARG(5), (uint32_t)ARG(6), ARG(10), -1, -1); }
F(f_draw_rectangle) { UNUSED; draw_rect(ARG(0), ARG(1), ARG(2), ARG(3), S.draw_color, S.draw_alpha, (int)ARG(4)); }
F(f_draw_rectangle_color) { UNUSED; draw_rect(ARG(0), ARG(1), ARG(2), ARG(3), (uint32_t)ARG(4), S.draw_alpha, (int)ARG(8)); }
F(f_draw_roundrect) { UNUSED; draw_rect(ARG(0), ARG(1), ARG(2), ARG(3), S.draw_color, S.draw_alpha, (int)ARG(4)); }
F(f_draw_circle) { UNUSED; draw_circle_gm(ARG(0), ARG(1), ARG(2), S.draw_color, S.draw_alpha, (int)ARG(3)); }
F(f_draw_ellipse_color) { UNUSED; draw_ellipse_gm(ARG(0), ARG(1), ARG(2), ARG(3), (uint32_t)ARG(4), (uint32_t)ARG(5), S.draw_alpha, (int)ARG(6)); }
F(f_draw_line) { UNUSED; draw_line_w(ARG(0), ARG(1), ARG(2), ARG(3), 1, S.draw_color, S.draw_color, S.draw_alpha); }
F(f_draw_line_color) { UNUSED; draw_line_w(ARG(0), ARG(1), ARG(2), ARG(3), 1, (uint32_t)ARG(4), (uint32_t)ARG(5), S.draw_alpha); }
F(f_draw_line_width) { UNUSED; draw_line_w(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), S.draw_color, S.draw_color, S.draw_alpha); }
F(f_draw_line_width_color) { UNUSED; draw_line_w(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), (uint32_t)ARG(5), (uint32_t)ARG(6), S.draw_alpha); }
F(f_draw_point_color) { UNUSED; draw_rect(ARG(0), ARG(1), ARG(0), ARG(1), (uint32_t)ARG(2), S.draw_alpha, 0); }
F(f_draw_triangle) { UNUSED; draw_tri(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), S.draw_color, S.draw_alpha, (int)ARG(6)); }
F(f_draw_triangle_color) { UNUSED; draw_tri(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), (uint32_t)ARG(6), S.draw_alpha, (int)ARG(9)); }
F(f_draw_clear_alpha) { UNUSED; draw_clear((uint32_t)ARG(0), ARG(1)); }
F(f_draw_getpixel) { UNUSED; RET(draw_getpixel((int)ARG(0), (int)ARG(1))); }
F(f_surface_create) { UNUSED; RET(surf_create((int)ARG(0), (int)ARG(1))); }
F(f_surface_free) { UNUSED; surf_free((int)ARG(0)); }
F(f_surface_get_width) { UNUSED; RET(surf_w((int)ARG(0))); } F(f_surface_get_height) { UNUSED; RET(surf_h((int)ARG(0))); }
F(f_surface_set_target) { UNUSED; RET(surf_set_target((int)ARG(0))); }
F(f_surface_reset_target) { UNUSED; surf_reset_target(); RET(1); }
F(f_draw_surface) { UNUSED; draw_surface_gm((int)ARG(0), ARG(1), ARG(2), 1, 1, 0, 0xFFFFFF, S.draw_alpha); }
F(f_draw_surface_ext) { UNUSED; draw_surface_gm((int)ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), (uint32_t)ARG(6), ARG(7)); }
F(f_sprite_delete) { UNUSED; sprite_delete_dyn((int)ARG(0)); RET(0); }
F(f_sprite_create_from_screen) { UNUSED; RET(sprite_from_screen((int)ARG(0), (int)ARG(1), (int)ARG(2), (int)ARG(3), (int)ARG(4), (int)ARG(6), (int)ARG(7))); }
F(f_sprite_create_from_surface) { UNUSED; RET(sprite_from_surface((int)ARG(0), (int)ARG(1), (int)ARG(2), (int)ARG(3), (int)ARG(4), (int)ARG(7), (int)ARG(8))); }

void builtins_register(void) {
  bn_init();
  if (!D.nfunc) return;
  reg("instance_create", f_instance_create); reg("instance_destroy", f_instance_destroy); reg("action_kill_object", f_action_kill_object);
  reg("instance_exists", f_instance_exists); reg("instance_number", f_instance_number); reg("instance_find", f_instance_find);
  reg("instance_position", f_instance_position); reg("instance_change", f_instance_change);
  reg("instance_activate_all", f_instance_activate_all); reg("instance_activate_object", f_instance_activate_object);
  reg("instance_deactivate_all", f_instance_deactivate_all);
  reg("collision_rectangle", f_collision_rectangle); reg("collision_point", f_collision_point); reg("collision_line", f_collision_line);
  reg("collision_circle", f_collision_circle); reg("distance_to_point", f_distance_to_point); reg("distance_to_object", f_distance_to_object);
  reg("move_towards_point", f_move_towards_point); reg("move_snap", f_move_snap);
  reg("action_set_relative", f_action_set_relative); reg("action_move", f_action_move); reg("action_move_point", f_action_move_point);
  reg("action_move_to", f_action_move_to); reg("action_set_alarm", f_action_set_alarm); reg("action_set_friction", f_action_set_friction);
  reg("action_set_gravity", f_action_set_gravity); reg("action_set_hspeed", f_action_set_hspeed); reg("action_set_motion", f_action_set_motion);
  reg("action_create_object", f_action_create_object); reg("action_previous_room", f_action_previous_room);
  reg("path_start", f_path_start); reg("path_end", f_path_end);
  reg("abs", f_abs); reg("floor", f_floor); reg("ceil", f_ceil); reg("round", f_round); reg("sqr", f_sqr); reg("sqrt", f_sqrt); reg("power", f_power);
  reg("sin", f_sin); reg("cos", f_cos); reg("degtorad", f_degtorad); reg("darctan2", f_darctan2); reg("min", f_min); reg("max", f_max);
  reg("random", f_random); reg("irandom", f_irandom); reg("randomize", f_randomize); reg("choose", f_choose);
  reg("point_direction", f_point_direction); reg("point_distance", f_point_distance); reg("lengthdir_x", f_lengthdir_x); reg("lengthdir_y", f_lengthdir_y);
  reg("make_color_rgb", f_make_color_rgb); reg("make_color_hsv", f_make_color_hsv); reg("merge_color", f_merge_color);
  reg("is_undefined", f_is_undefined); reg("real", f_real); reg("date_current_datetime", f_date_current_datetime);
  reg("string", f_string); reg("string_length", f_string_length); reg("string_byte_length", f_string_byte_length); reg("string_char_at", f_string_char_at);
  reg("string_copy", f_string_copy); reg("string_delete", f_string_delete); reg("string_pos", f_string_pos); reg("string_replace_all", f_string_replace_all);
  reg("string_lower", f_string_lower); reg("string_upper", f_string_upper); reg("string_repeat", f_string_repeat); reg("chr", f_chr); reg("ord", f_ord);
  reg("string_width", f_string_width); reg("string_height", f_string_height);
  reg("ds_map_create", f_ds_map_create); reg("ds_map_add", f_ds_map_add); reg("ds_map_set", f_ds_map_set); reg("ds_map_set_post", f_ds_map_set);
  reg("ds_map_find_value", f_ds_map_find_value); reg("ds_map_delete", f_ds_map_delete); reg("ds_map_destroy", f_ds_map_destroy);
  reg("script_execute", f_script_execute); reg("event_user", f_event_user); reg("event_perform", f_event_perform); reg("event_inherited", f_event_inherited);
  reg("room_goto", f_room_goto); reg("room_goto_next", f_room_goto_next); reg("room_goto_previous", f_room_goto_previous);
  reg("room_next", f_room_next); reg("room_previous", f_room_previous); reg("room_restart", f_room_restart); reg("room_get_name", f_room_get_name);
  reg("room_set_persistent", f_room_set_persistent); reg("game_end", f_game_end); reg("game_restart", f_game_restart);
  reg("keyboard_check", f_keyboard_check); reg("keyboard_check_direct", f_keyboard_check); reg("keyboard_check_pressed", f_keyboard_check_pressed);
  reg("keyboard_check_released", f_keyboard_check_released); reg("keyboard_clear", f_keyboard_clear);
  reg("keyboard_key_press", f_keyboard_key_press); reg("keyboard_key_release", f_keyboard_key_release);
  const char *zeros[] = { "joystick_exists", "joystick_buttons", "joystick_check_button", "joystick_direction", "joystick_has_pov", "joystick_pov",
    "joystick_xpos", "joystick_ypos", "gamepad_is_connected", "gamepad_get_device_count", "gamepad_button_check", "gamepad_axis_value",
    "window_get_fullscreen", "window_get_x", "window_get_y", "os_is_paused", "steam_initialised", "extension_stubfunc_real",
    "audio_channel_num" };
  for (unsigned i = 0; i < sizeof zeros / sizeof *zeros; i++) reg(zeros[i], f_zero);
  const char *noops[] = { "window_center", "window_set_caption", "window_set_fullscreen", "window_set_position", "draw_enable_alphablend",
    "texture_set_interpolation", "application_surface_draw_enable", "application_surface_enable", "sprite_prefetch",
    "sprite_collision_mask" };
  for (unsigned i = 0; i < sizeof noops / sizeof *noops; i++) reg(noops[i], f_noop);
  reg("window_get_width", f_window_get_width); reg("window_get_height", f_window_get_height);
  reg("os_get_language", f_os_get_language); reg("os_get_region", f_os_get_region); reg("get_string_async", f_get_string_async);
  reg("variable_global_exists", f_variable_global_exists);
  reg("sprite_get_width", f_sprite_get_width); reg("sprite_get_height", f_sprite_get_height); reg("sprite_get_name", f_sprite_get_name);
  reg("sprite_exists", f_sprite_exists); reg("sprite_replace", f_sprite_replace);
  reg("background_get_width", f_background_get_width); reg("background_get_height", f_background_get_height);
  reg("tile_layer_shift", f_tile_layer_shift); reg("tile_layer_hide", f_tile_layer_hide); reg("tile_layer_show", f_tile_layer_show);
  reg("draw_sprite", f_draw_sprite); reg("draw_sprite_ext", f_draw_sprite_ext); reg("draw_sprite_part", f_draw_sprite_part);
  reg("draw_sprite_part_ext", f_draw_sprite_part_ext); reg("draw_sprite_stretched", f_draw_sprite_stretched); reg("draw_self", f_draw_self);
  reg("draw_background", f_draw_background); reg("draw_background_stretched", f_draw_background_stretched); reg("draw_background_part_ext", f_draw_background_part_ext);
  reg("draw_set_color", f_draw_set_color); reg("draw_set_colour", f_draw_set_color); reg("draw_set_alpha", f_draw_set_alpha);
  reg("draw_set_font", f_draw_set_font); reg("draw_set_halign", f_draw_set_halign); reg("draw_set_circle_precision", f_draw_set_circle_precision);
  reg("draw_text", f_draw_text); reg("draw_text_ext", f_draw_text_ext); reg("draw_text_transformed", f_draw_text_transformed);
  reg("draw_text_transformed_color", f_draw_text_transformed_color);
  reg("draw_rectangle", f_draw_rectangle); reg("draw_rectangle_color", f_draw_rectangle_color); reg("draw_roundrect", f_draw_roundrect);
  reg("draw_circle", f_draw_circle); reg("draw_ellipse_color", f_draw_ellipse_color); reg("draw_line", f_draw_line); reg("draw_line_color", f_draw_line_color);
  reg("draw_line_width", f_draw_line_width); reg("draw_line_width_color", f_draw_line_width_color); reg("draw_point_color", f_draw_point_color);
  reg("draw_triangle", f_draw_triangle); reg("draw_triangle_color", f_draw_triangle_color); reg("draw_clear_alpha", f_draw_clear_alpha);
  reg("draw_getpixel", f_draw_getpixel);
  reg("surface_create", f_surface_create); reg("surface_free", f_surface_free); reg("surface_get_width", f_surface_get_width);
  reg("surface_get_height", f_surface_get_height); reg("surface_set_target", f_surface_set_target); reg("surface_reset_target", f_surface_reset_target);
  reg("draw_surface", f_draw_surface); reg("draw_surface_ext", f_draw_surface_ext); reg("sprite_create_from_surface", f_sprite_create_from_surface); reg("sprite_create_from_screen", f_sprite_create_from_screen); reg("sprite_delete", f_sprite_delete);
  (void)f_minus1;
}

/* ---- quick saves: ds_maps and the drag-and-drop 'relative' flag ---- */
void val_write(FILE *f, const Value *v);
int  val_read(FILE *f, Value *v);
void builtins_state_write(FILE *f) {
  fwrite(&rel_flag, 4, 1, f); fwrite(&nmaps, 4, 1, f);
  for (int m = 0; m < nmaps; m++) { DsMap *M = &maps[m]; fwrite(&M->used, 4, 1, f); fwrite(&M->n, 4, 1, f);
    for (int i = 0; i < M->n; i++) { val_write(f, &M->k[i]); val_write(f, &M->v[i]); } }
}
int builtins_state_read(FILE *f) {
  for (int m = 0; m < nmaps; m++) if (maps[m].used) { Value a = V_real(m); f_ds_map_destroy(NULL, NULL, 1, &a); }
  int n; if (fread(&rel_flag, 4, 1, f) != 1 || fread(&n, 4, 1, f) != 1 || n < 0 || n > 100000) return -1;
  free(maps); free(midx); nmaps = n; maps = calloc(n + 1, sizeof(DsMap)); midx = calloc(n + 1, sizeof(MapIdx));
  for (int m = 0; m < n; m++) { int used, cnt; if (fread(&used, 4, 1, f) != 1 || fread(&cnt, 4, 1, f) != 1 || cnt < 0) return -1;
    maps[m].used = used; if (!used) continue; midx_rebuild(m);
    for (int i = 0; i < cnt; i++) { Value k, v; if (val_read(f, &k) || val_read(f, &v)) return -1; map_put(m, &k, &v, 1); val_free(&k); val_free(&v); } }
  return 0;
}
