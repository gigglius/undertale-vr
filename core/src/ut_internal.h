// ut_internal.h - shared declarations of the Undertale runner core (our own GameMaker Studio 1.4 / bytecode 16 runner).
// Plain C, no OS code. Everything here is worked out from the user's own data.win.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include "ut_core.h"
#ifdef _WIN32   /* the PC test version: UTF-8 file names (ut_win32.c) */
FILE *ut_fopen(const char *path, const char *mode); int ut_remove(const char *path); int ut_rename(const char *a, const char *b);
int ut_mkdir(const char *path); int ut_is_file(const char *path);
#define fopen ut_fopen
#define remove ut_remove
#define rename ut_rename
#define UT_MKDIR(p) ut_mkdir(p)
#define UT_IS_FILE(p) ut_is_file(p)
#else
#include <sys/stat.h>
#define UT_MKDIR(p) mkdir(p, 0755)
static inline int ut_is_file_posix(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }
#define UT_IS_FILE(p) ut_is_file_posix(p)
#endif

#define UT_MAXALARM 12
#define UT_IDBASE   100000
#define UT_APP_SURFACE 1000           /* id of GameMaker's application_surface (the 640x480 picture) */            /* placed / created instance ids start here (GameMaker convention) */

/* ---------------- values ---------------- */
enum { VT_REAL = 0, VT_STR, VT_ARR, VT_UNDEF, VT_PTR };
typedef struct Str { int32_t refc; int32_t len; char s[]; } Str;    /* refc < 0 = immortal (data.win strings) */
struct Arr;
typedef struct Value { uint8_t t; uint8_t gm; union { double r; Str *s; struct Arr *a; void *p; }; } Value;
/* gm = the bytecode type the value was pushed as (0 double,2 int,3 int64,4 bool,5 variable,6 string,15 int16) - only
   used by 'dup', which counts bytes */
typedef struct ArrRow { int n, cap; Value *v; } ArrRow;
typedef struct Arr { int32_t refc; int nrows; ArrRow *rows; } Arr;     /* GM 1.4: index = row*32000 + col */

Str  *str_new(const char *s, int len);
Str  *str_fmt(const char *fmt, ...);
static inline void str_ref(Str *s) { if (s->refc >= 0) s->refc++; }
void  str_unref(Str *s);
void  val_free(Value *v);                 /* releases what v holds; v becomes undefined */
void  val_copy(Value *dst, const Value *src); /* dst must be empty/freed; adds a reference */
static inline Value V_real(double r) { Value v; v.t = VT_REAL; v.gm = 0; v.r = r; return v; }
static inline Value V_undef(void) { Value v; v.t = VT_UNDEF; v.gm = 5; v.r = 0; return v; }
Value V_str(const char *s);               /* new string value */
Value V_strn(Str *s);                     /* takes ownership of s */
double val_real(const Value *v);          /* strings -> 0 (logged), undefined -> 0 */
const char *val_cstr(const Value *v, char *tmp, int tmplen);  /* real -> GM 1.4 'string()' formatting */
int   val_truthy(const Value *v);
Arr  *arr_new(void);
void  arr_unref(Arr *a);
Value *arr_get(Arr *a, int idx);          /* NULL if missing */
Value *arr_slot(Arr *a, int idx);         /* creates */
int   arr_len(Arr *a, int row);

/* ---------------- loaded data ---------------- */
typedef struct { uint16_t sx, sy, sw, sh, tx, ty, tw, th, bw, bh, page; } Tpag;
typedef struct { const char *name; int w, h, ml, mr, mb, mt, ox, oy, bboxmode, sepmasks, nframes, nmasks;
                 int *frames; const uint8_t **masks; } Sprite;
typedef struct { const char *name; int tpag; } Background;
typedef struct { uint16_t ch, x, y, w, h; int16_t shift, off; } Glyph;
typedef struct { const char *name; int size, bold, italic, first, last, tpag, nglyph; float sx, sy; Glyph *g; int lineh;
                 int16_t map[256]; } Font;
typedef struct { const char *name, *file; int flags, group, audiofile; float vol, pitch; double length; } Sound;
typedef struct { int n; int16_t *code; } EvList;  /* code ids of the actions of one event */
typedef struct { int type, sub, ncode, *code; } ObjEvent;
typedef struct { const char *name; int sprite, visible, solid, depth, persistent, parent, mask;
                 int nev; ObjEvent *ev;
                 int ndesc, *desc;      /* this object and every object that inherits from it */
                 uint8_t hud, winobj, wall, trigger, proj;   /* wall: an invisible object the player's collisions block against */   /* draws relative to the camera; ... and draws text or boxes (a window) */ } Object;
typedef struct { int enabled, fg, bg, x, y, htiled, vtiled, hspeed, vspeed, stretch; } RoomBg;
typedef struct { int enabled, xv, yv, wv, hv, xp, yp, wp, hp, hb, vb, hs, vs, obj; } RoomView;
extern double view_ang[8];   /* Build 13.2: view_angle - kept outside RoomView so quick saves keep their layout */
typedef struct { int x, y, obj, id, ccode; float sx, sy; uint32_t col; float rot; } RoomInst;
typedef struct { int x, y, bg, sx_, sy_, w, h, depth, id; float scx, scy; uint32_t col; } RoomTile;
typedef struct { const char *name; int w, h, speed, persistent, persistent0, bgcol, drawbg, ccode, flags;
                 RoomBg bg[8]; RoomView view[8]; int ninst, ntile; RoomInst *inst; RoomTile *tile; } Room;
typedef struct { const char *name; int ccode; } Script;
typedef struct { int kind; int smooth, closed, precision, npts; double *pts; /* x,y,speed triples */ double len;
                 double *cum; } Path;

/* decoded instruction */
typedef struct Ins { uint8_t op, t1, t2, k; int16_t inst; int16_t pad; int32_t a; double d; } Ins;
/* op: bytecode opcode; for pushes: a = var index / string index, d = constant; branches: a = target index;
   call: a = function index, inst = argument count; k = compare kind / var ref type (0x00 array,0x80 stacktop,0xA0 normal) */
typedef struct { const char *name; uint32_t addr, len; int locals, args; Ins *ins; int nins; } Code;

enum { FN_NONE = 0, FN_SCRIPT, FN_BUILTIN };
typedef struct Ctx Ctx;
typedef void (*BuiltinFn)(Ctx *c, Value *ret, int argc, Value *argv);
typedef struct { const char *name; int kind, script; BuiltinFn fn; int warned; } Func;
typedef struct { const char *name; int insttype, varid, bltn; } VarInfo;

typedef struct {
  uint8_t *d; size_t n;
  int bytecode; char name[64];
  int ntp; Tpag *tp; int tpag_base;  /* TPAG entries indexed by our own index; pointer -> index via table */
  int nspr; Sprite *spr; int nbg; Background *bg; int nfont; Font *font; int nsnd; Sound *snd;
  int nobj; Object *obj; int nroom; Room *room; int nscr; Script *scr; int ncode; Code *code;
  int npath; Path *path;
  int nfunc; Func *func; int nvar; VarInfo *var; int ninstvars, maxlocals;
  int nstr; Str **str;
  int ntex; const uint8_t **texpng; size_t *texlen; uint8_t **texrgba; int *texw, *texh;
  int naudo; const uint8_t **audo; uint32_t *audolen;
  int nroomorder; int *roomorder;
  int win_w, win_h;
} Data;
extern Data D;
int  data_load(const char *path, char *err, int errlen);
const uint8_t *tex_rgba(int page, int *w, int *h);   /* decodes on first use */
int  png_decode_rgba(const uint8_t *d, size_t n, int *W, int *H, uint8_t **rgba);
int  code_prepare(int ci);                            /* decodes instructions of code entry ci */
int  find_object(const char *name);
int  find_sprite(const char *name);
void classify_objects(void);
void cheat_guard_global(int varid, const Value *cur, Value *v);   /* console cheats: god, encounters off */

/* ---------------- variables of an instance (open-addressed hash) ---------------- */
typedef struct { int32_t *key; Value *val; int cap, n; } VarMap;
Value *vm_get(VarMap *m, int id);                 /* NULL if not set */
Value *vm_set(VarMap *m, int id);                 /* creates (undefined) */
void   vm_clear(VarMap *m);

/* ---------------- instances ---------------- */
typedef struct Inst {
  int id, obj; uint8_t alive, deactivated, persistent, visible, solid, created;
  double x, y, xprev, yprev, xstart, ystart, hspeed, vspeed, speed, dir, friction, gravity, gravdir;
  int sprite, mask; double image_index, image_speed, xscale, yscale, angle, alpha; int blend; double depth;
  double alarm[UT_MAXALARM];
  int path; double path_pos, path_speed, path_scale, path_orient, path_xstart, path_ystart, path_posprev; int path_end;
  int path_absolute;
  VarMap vars;
  uint64_t order;             /* creation order */
  uint8_t was_outside, was_boundary, win; int creator;
} Inst;

/* ---------------- runtime state ---------------- */
typedef struct { int obj; int type, sub; } EvCtx;
struct Ctx {               /* one running piece of code */
  Inst *self, *other; Value *locals; int nlocals; Value *args; int argc; EvCtx ev;
};
typedef struct {
  Inst **inst; int ninst, cap; uint64_t ordc; int nextid;
  Value *glob; int nglob;
  int room, pending_room; int room_first_frame;
  int frame; int game_ended, restart_req, halted; char halt_msg[256];
  /* drawing state */
  uint32_t draw_color; double draw_alpha; int draw_font, halign, valign; int circle_prec;
  int view_current; RoomView view[8]; int views_enabled;
  RoomBg bg[8]; int bgcolor, drawbg; double bgx[8], bgy[8];
  int room_w, room_h, room_speed, room_persistent;
  int tile_hidden_n; double tile_hidden[64]; double tile_shift_x[64], tile_shift_y[64]; double tile_layer_depth[64]; int ntile_layer;
  RoomTile *tiles; int ntiles;   /* live copy of room tiles (shiftable) */
  /* input */
  uint8_t key[256], key_prev[256], key_press_ev[256], key_rel_ev[256]; int lastkey; uint8_t key_forced[256];
  /* persistent rooms: saved instances per room */
  struct SavedRoom *saved;
  char data_dir[512];
  uint32_t rng;
  int log_unknown;
} State;
extern State S;

/* vm */
int  vm_run(int code, Inst *self, Inst *other, Value *args, int argc, Value *ret, EvCtx ev);
void vm_init(void);
extern const char *vm_last_code;
const char *vm_backtrace(void);
/* game */
Inst *inst_create(double x, double y, int obj, int run_create);
Inst *inst_by_id(int id);
void  inst_destroy(Inst *i, int run_event);
int   obj_is(int obj, int ancestor);
void  event_run(Inst *i, int type, int sub);       /* with inheritance */
int   event_run_obj(Inst *i, int obj, int type, int sub);  /* starting at obj; 1 if an event existed */
void  inst_set_speed(Inst *i); void inst_set_hv(Inst *i);
void  inst_bbox(Inst *i, double *l, double *t, double *r, double *b);
int   inst_collide_rect(Inst *i, double x1, double y1, double x2, double y2, int prec);
int   inst_collide_point(Inst *i, double x, double y, int prec);
int   inst_collide_inst(Inst *a, Inst *b);
void  room_goto_now(int r);
int   game_step(void);
/* iteration helper: instance ids matching a target (-1 self, -2 other, -3 all, obj index, instance id) */
int   target_list(Ctx *c, double target, int **out);
/* builtins */
void builtins_register(void);
int  builtin_var_id(const char *name);
int  bv_get(Ctx *c, Inst *i, int b, int idx, Value *out);
int  bv_set(Ctx *c, Inst *i, int b, int idx, const Value *v);
/* draw */
void draw_begin_frame(void);
void draw_frame(void);
void draw_sprite_gm(int spr, double sub, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha);
void draw_sprite_part_gm(int spr, double sub, int l, int t, int w, int h, double x, double y, double xs, double ys, uint32_t col, double alpha);
void draw_tpag(int tp, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha, int ox, int oy);
void draw_tpag_part(int tp, int l, int t, int w, int h, double x, double y, double xs, double ys, uint32_t col, double alpha);
void draw_rect(double x1, double y1, double x2, double y2, uint32_t col, double alpha, int outline);
void draw_line_w(double x1, double y1, double x2, double y2, double w, uint32_t c1, uint32_t c2, double alpha);
void draw_circle_gm(double x, double y, double r, uint32_t col, double alpha, int outline);
void draw_ellipse_gm(double x1, double y1, double x2, double y2, uint32_t c1, uint32_t c2, double alpha, int outline);
void draw_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c, double alpha, int outline);
void draw_text_gm(double x, double y, const char *s, double xs, double ys, double ang, uint32_t col, double alpha, int sep, int w);
double text_width(const char *s); double text_height(const char *s);
void draw_clear(uint32_t col, double alpha);
uint32_t draw_getpixel(int x, int y);
int  surf_create(int w, int h); void surf_free(int s); int surf_exists(int s); int surf_w(int s); int surf_h(int s);
int  surf_set_target(int s); void surf_reset_target(void);
void draw_surface_gm(int s, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha);
int  sprite_from_surface(int s, int x, int y, int w, int h, int xo, int yo);
int  sprite_from_screen(int x, int y, int w, int h, int removeback, int xo, int yo);
void sprite_delete_dyn(int sp);
extern uint32_t *FB; extern int FB_W, FB_H;
/* files */
void files_init(const char *dir);
void fn_files_register(void);
void files_flush(void);
/* audio (virtual mixer: tracks what plays and for how long; the host pulls PCM) */
void audio_init(void); void audio_step(double dt); void fn_audio_register(void);
void audio_reset(void);
/* misc */
void ut_log(const char *fmt, ...);
void ut_log_quiet(const char *fmt, ...);   /* to the message list only */
extern Inst *vm_cur_self;
void ut_halt(const char *fmt, ...);
double ut_random(void);
void reg(const char *name, BuiltinFn fn);

/* hand-made room layouts (level editor) - ut_layout.c */
typedef struct { int type, x, y, w, h, hgt, tx, ty, tw, th, lift, sx, sy, depth; uint32_t *tex; int tex_ok; uint32_t *pic; int pic_ok;
  int cw, ch; float srot, drot, scx, scy, dcx, dcy; float rot; } LayoutShape;   /* rot: a Stand up wall spun (degrees, 8.4) */   /* cw > 0: a Copier paste - a cw x ch box taken at (scx, scy) turned srot degrees, put at (dcx, dcy) turned drot */   /* sx, sy: where its picture comes from (moved shapes carry it) */   /* lift: a standing wall moved up (+) / down (-) */   /* room coordinates */
typedef struct { int obj, mode; } LayoutObj;
typedef struct { char name[64]; int keep_auto, nshape, capshape, nobj, capobj; LayoutShape *shape; LayoutObj *obj; } LayoutRoom;
enum { L_STAND = 1, L_RAISE = 2, L_LOWER = 3, L_BLACK = 4, L_FLAT = 5, L_PAINT = 6, L_CLEAR = 7, L_FIGURE = 8, L_UPPER = 9 };
enum { O_STAND = 1, O_FLAT = 2, O_WALL = 3 };
const LayoutRoom *layout_for(const char *room);
int layout_parse(const char *text);
int layout_obj_mode(const LayoutRoom *r, int obj);
int layout_console(const char *line, char *out, int len);
int ut_owner_at(int x, int y);   /* the instance id that drew this pixel of the figures plane (640 x 480), -1 none */
extern int ed_on, ed_x, ed_y;     /* the editor's paused mode */
extern int auto_walls, layout_prefetching, layout_pf_ok;
void layout_prefetch(void);
#define LAYOUT_MOVED(s) ((s)->sx != (s)->x || (s)->sy != (s)->y)       /* entering a room: take the textures its layout needs (drawn once, off screen) */
