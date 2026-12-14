// ut_data.c - reads the user's data.win (GameMaker Studio 1.4 "FORM" file, bytecode 16) into memory.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>

Data D;
static uint32_t chunk_off[32], chunk_len[32]; static char chunk_name[32][5]; static int nchunk;

static inline uint32_t U32(size_t o) { uint32_t v; memcpy(&v, D.d + o, 4); return v; }
static inline int32_t I32(size_t o) { int32_t v; memcpy(&v, D.d + o, 4); return v; }
static inline uint16_t U16(size_t o) { uint16_t v; memcpy(&v, D.d + o, 2); return v; }
static inline int16_t I16(size_t o) { int16_t v; memcpy(&v, D.d + o, 2); return v; }
static inline float F32(size_t o) { float v; memcpy(&v, D.d + o, 4); return v; }
static const char *SP(uint32_t o) { return o && o < D.n ? (const char *)(D.d + o) : ""; }   /* GM strings are 0-terminated */
static int chunk(const char *n) { for (int i = 0; i < nchunk; i++) if (!memcmp(chunk_name[i], n, 4)) return i; return -1; }
static uint32_t cofs(const char *n) { int c = chunk(n); return c < 0 ? 0 : chunk_off[c]; }

/* TPAG address -> index */
static uint32_t *tp_addr;
static int tp_index(uint32_t a) {
  int lo = 0, hi = D.ntp - 1;
  while (lo <= hi) { int m = (lo + hi) / 2; if (tp_addr[m] == a) return m; if (tp_addr[m] < a) lo = m + 1; else hi = m - 1; }
  return -1;
}

int find_object(const char *name) { for (int i = 0; i < D.nobj; i++) if (!strcmp(D.obj[i].name, name)) return i; return -1; }
int find_sprite(const char *name) { for (int i = 0; i < D.nspr; i++) if (!strcmp(D.spr[i].name, name)) return i; return -1; }

static uint8_t *readall(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
  if (L <= 0) { fclose(f); return NULL; }
  uint8_t *d = malloc((size_t)L); if (!d || fread(d, 1, (size_t)L, f) != (size_t)L) { free(d); fclose(f); return NULL; }
  fclose(f); *n = (size_t)L; return d;
}

int data_load(const char *path, char *err, int errlen) {
  memset(&D, 0, sizeof D);
  D.d = readall(path, &D.n);
  if (!D.d) { snprintf(err, errlen, "can't read %s", path); return -1; }
  if (D.n < 16 || memcmp(D.d, "FORM", 4)) { snprintf(err, errlen, "data.win is not a GameMaker FORM file"); return -2; }
  size_t p = 8;
  while (p + 8 <= D.n && nchunk < 32) {
    memcpy(chunk_name[nchunk], D.d + p, 4); chunk_name[nchunk][4] = 0;
    chunk_len[nchunk] = U32(p + 4); chunk_off[nchunk] = (uint32_t)(p + 8); p += 8 + chunk_len[nchunk]; nchunk++;
  }
  uint32_t g = cofs("GEN8");
  if (!g) { snprintf(err, errlen, "no GEN8 chunk"); return -2; }
  D.bytecode = D.d[g + 1];
  snprintf(D.name, sizeof D.name, "%s", SP(U32(g + 40)));
  D.win_w = (int)U32(g + 60); D.win_h = (int)U32(g + 64);
  if (D.bytecode != 16) { snprintf(err, errlen, "bytecode version %d (this runner reads 16)", D.bytecode); return -3; }
  D.nroomorder = (int)U32(g + 0x80); D.roomorder = malloc(sizeof(int) * (D.nroomorder + 1));
  for (int i = 0; i < D.nroomorder; i++) D.roomorder[i] = (int)U32(g + 0x84 + 4 * i);

  /* strings */
  uint32_t o = cofs("STRG"); D.nstr = (int)U32(o); D.str = malloc(sizeof(Str *) * D.nstr);
  for (int i = 0; i < D.nstr; i++) {
    uint32_t e = U32(o + 4 + 4 * i); int len = (int)U32(e);
    Str *s = malloc(sizeof(Str) + len + 1); s->refc = -1; s->len = len; memcpy(s->s, D.d + e + 4, len); s->s[len] = 0;
    D.str[i] = s;
  }
  /* texture pages */
  o = cofs("TPAG"); D.ntp = (int)U32(o); D.tp = malloc(sizeof(Tpag) * D.ntp); tp_addr = malloc(4 * D.ntp);
  for (int i = 0; i < D.ntp; i++) {
    uint32_t e = U32(o + 4 + 4 * i); tp_addr[i] = e; Tpag *t = &D.tp[i];
    t->sx = U16(e); t->sy = U16(e + 2); t->sw = U16(e + 4); t->sh = U16(e + 6); t->tx = U16(e + 8); t->ty = U16(e + 10);
    t->tw = U16(e + 12); t->th = U16(e + 14); t->bw = U16(e + 16); t->bh = U16(e + 18); t->page = U16(e + 20);
  }
  for (int i = 1; i < D.ntp; i++) if (tp_addr[i] < tp_addr[i - 1]) { snprintf(err, errlen, "TPAG not sorted"); return -4; }
  o = cofs("TXTR"); D.ntex = (int)U32(o);
  D.texpng = calloc(D.ntex, sizeof *D.texpng); D.texlen = calloc(D.ntex, sizeof *D.texlen);
  D.texrgba = calloc(D.ntex, sizeof *D.texrgba); D.texw = calloc(D.ntex, sizeof(int)); D.texh = calloc(D.ntex, sizeof(int));
  for (int i = 0; i < D.ntex; i++) {
    uint32_t e = U32(o + 4 + 4 * i); uint32_t a = U32(e + 4); D.texpng[i] = D.d + a;
    uint32_t end = (i + 1 < D.ntex) ? U32(U32(o + 4 + 4 * (i + 1)) + 4) : (uint32_t)(chunk_off[chunk("TXTR")] + chunk_len[chunk("TXTR")]);
    D.texlen[i] = end - a;
  }
  /* sprites */
  o = cofs("SPRT"); D.nspr = (int)U32(o); D.spr = calloc(D.nspr, sizeof(Sprite));
  for (int i = 0; i < D.nspr; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Sprite *s = &D.spr[i];
    s->name = SP(U32(e)); s->w = (int)U32(e + 4); s->h = (int)U32(e + 8);
    s->ml = I32(e + 12); s->mr = I32(e + 16); s->mb = I32(e + 20); s->mt = I32(e + 24);
    s->bboxmode = (int)U32(e + 40); s->sepmasks = (int)U32(e + 44); s->ox = I32(e + 48); s->oy = I32(e + 52);
    s->nframes = (int)U32(e + 56); s->frames = malloc(sizeof(int) * (s->nframes + 1));
    for (int k = 0; k < s->nframes; k++) s->frames[k] = tp_index(U32(e + 60 + 4 * k));
    uint32_t m = e + 60 + 4 * s->nframes; s->nmasks = (int)U32(m); s->masks = malloc(sizeof(void *) * (s->nmasks + 1));
    int rowb = (s->w + 7) / 8;
    for (int k = 0; k < s->nmasks; k++) s->masks[k] = D.d + m + 4 + (size_t)k * rowb * s->h;
  }
  /* backgrounds */
  o = cofs("BGND"); D.nbg = (int)U32(o); D.bg = calloc(D.nbg, sizeof(Background));
  for (int i = 0; i < D.nbg; i++) { uint32_t e = U32(o + 4 + 4 * i); D.bg[i].name = SP(U32(e)); D.bg[i].tpag = U32(e + 16) ? tp_index(U32(e + 16)) : -1; }
  /* fonts */
  o = cofs("FONT"); D.nfont = (int)U32(o); D.font = calloc(D.nfont, sizeof(Font));
  for (int i = 0; i < D.nfont; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Font *f = &D.font[i];
    f->name = SP(U32(e)); f->size = (int)U32(e + 8); f->bold = (int)U32(e + 12); f->italic = (int)U32(e + 16);
    f->first = U16(e + 20); f->last = (int)U32(e + 24); f->tpag = tp_index(U32(e + 28)); f->sx = F32(e + 32); f->sy = F32(e + 36);
    f->nglyph = (int)U32(e + 40); f->g = calloc(f->nglyph + 1, sizeof(Glyph));
    for (int k = 0; k < 256; k++) f->map[k] = -1;
    for (int k = 0; k < f->nglyph; k++) {
      uint32_t ge = U32(e + 44 + 4 * k); Glyph *gl = &f->g[k];
      gl->ch = U16(ge); gl->x = U16(ge + 2); gl->y = U16(ge + 4); gl->w = U16(ge + 6); gl->h = U16(ge + 8);
      gl->shift = I16(ge + 10); gl->off = I16(ge + 12);
      if (gl->ch < 256) f->map[gl->ch] = (int16_t)k;
      if (gl->h > f->lineh) f->lineh = gl->h;
    }
  }
  /* sounds */
  o = cofs("SOND"); D.nsnd = (int)U32(o); D.snd = calloc(D.nsnd, sizeof(Sound));
  for (int i = 0; i < D.nsnd; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Sound *s = &D.snd[i];
    s->name = SP(U32(e)); s->flags = (int)U32(e + 4); s->file = SP(U32(e + 12)); s->vol = F32(e + 20); s->pitch = F32(e + 24);
    s->group = I32(e + 28); s->audiofile = I32(e + 32);
  }
  o = cofs("AUDO"); D.naudo = (int)U32(o); D.audo = calloc(D.naudo, sizeof(void *)); D.audolen = calloc(D.naudo, 4);
  for (int i = 0; i < D.naudo; i++) { uint32_t e = U32(o + 4 + 4 * i); D.audolen[i] = U32(e); D.audo[i] = D.d + e + 4; }
  /* paths */
  o = cofs("PATH"); D.npath = (int)U32(o); D.path = calloc(D.npath, sizeof(Path));
  for (int i = 0; i < D.npath; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Path *pa = &D.path[i];
    pa->smooth = (int)U32(e + 4); pa->closed = (int)U32(e + 8); pa->precision = (int)U32(e + 12);
    pa->npts = (int)U32(e + 16); pa->pts = malloc(sizeof(double) * 3 * (pa->npts + 1));
    for (int k = 0; k < pa->npts; k++) for (int c = 0; c < 3; c++) pa->pts[k * 3 + c] = F32(e + 20 + 12 * k + 4 * c);
  }
  /* code */
  o = cofs("CODE"); D.ncode = (int)U32(o); D.code = calloc(D.ncode, sizeof(Code));
  for (int i = 0; i < D.ncode; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Code *c = &D.code[i];
    c->name = SP(U32(e)); c->len = U32(e + 4); c->locals = U16(e + 8); c->args = U16(e + 10) & 0x7FFF;
    c->addr = (uint32_t)((int64_t)(e + 12) + I32(e + 12) + U32(e + 16));
  }
  /* scripts */
  o = cofs("SCPT"); D.nscr = (int)U32(o); D.scr = calloc(D.nscr, sizeof(Script));
  for (int i = 0; i < D.nscr; i++) { uint32_t e = U32(o + 4 + 4 * i); D.scr[i].name = SP(U32(e)); D.scr[i].ccode = I32(e + 4); }
  /* variables */
  o = cofs("VARI"); { int c = chunk("VARI"); D.ninstvars = (int)U32(o); D.maxlocals = (int)U32(o + 8);
    D.nvar = (int)((chunk_len[c] - 12) / 20); D.var = calloc(D.nvar, sizeof(VarInfo));
    for (int i = 0; i < D.nvar; i++) { uint32_t e = o + 12 + 20 * i; VarInfo *v = &D.var[i];
      v->name = SP(U32(e)); v->insttype = I32(e + 4); v->varid = I32(e + 8); v->bltn = builtin_var_id(v->name); } }
  /* functions */
  o = cofs("FUNC"); D.nfunc = (int)U32(o); D.func = calloc(D.nfunc, sizeof(Func));
  for (int i = 0; i < D.nfunc; i++) { uint32_t e = o + 4 + 12 * i; D.func[i].name = SP(U32(e)); }
  /* resolve every variable / function reference: each VARI/FUNC entry starts a chain through the operand words */
  { int c = chunk("VARI"); uint32_t vo = chunk_off[c];
    for (int i = 0; i < D.nvar; i++) { uint32_t e = vo + 12 + 20 * i; uint32_t occ = U32(e + 12); int32_t a = I32(e + 16);
      for (uint32_t k = 0; k < occ; k++) { uint32_t w = U32(a + 4); uint32_t nx = w & 0x07FFFFFF;
        uint32_t nw = (w & 0xF8000000u) | (uint32_t)i;   /* operand now holds the variable index */
        memcpy(D.d + a + 4, &nw, 4); a += (int32_t)nx; } } }
  { uint32_t fo = cofs("FUNC");
    for (int i = 0; i < D.nfunc; i++) { uint32_t e = fo + 4 + 12 * i; uint32_t occ = U32(e + 4); int32_t a = I32(e + 8);
      for (uint32_t k = 0; k < occ; k++) { uint32_t w = U32(a + 4); uint32_t nx = w & 0x07FFFFFF;
        uint32_t nw = (uint32_t)i; memcpy(D.d + a + 4, &nw, 4); a += (int32_t)nx; } } }
  /* objects */
  o = cofs("OBJT"); D.nobj = (int)U32(o); D.obj = calloc(D.nobj, sizeof(Object));
  for (int i = 0; i < D.nobj; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Object *ob = &D.obj[i];
    ob->name = SP(U32(e)); ob->sprite = I32(e + 4); ob->visible = (int)U32(e + 8); ob->solid = (int)U32(e + 12);
    ob->depth = I32(e + 16); ob->persistent = (int)U32(e + 20); ob->parent = I32(e + 24); ob->mask = I32(e + 28);
    int nv = I32(e + 64); uint32_t lp = e + 80 + 8 * nv; int ntypes = (int)U32(lp);
    int total = 0;
    for (int t = 0; t < ntypes; t++) total += (int)U32(U32(lp + 4 + 4 * t));
    ob->ev = calloc(total + 1, sizeof(ObjEvent)); ob->nev = 0;
    for (int t = 0; t < ntypes; t++) {
      uint32_t el = U32(lp + 4 + 4 * t); int ne = (int)U32(el);
      for (int k = 0; k < ne; k++) {
        uint32_t ee = U32(el + 4 + 4 * k); ObjEvent *ev = &ob->ev[ob->nev++];
        ev->type = t; ev->sub = (int)U32(ee); int na = (int)U32(ee + 4); ev->ncode = na; ev->code = malloc(sizeof(int) * (na + 1));
        for (int a = 0; a < na; a++) ev->code[a] = I32(U32(ee + 8 + 4 * a) + 32);
      }
    }
  }
  for (int i = 0; i < D.nobj; i++) {   /* descendants (incl. itself) */
    int cnt = 0; for (int j = 0; j < D.nobj; j++) { int a = j, guard = 0; while (a >= 0 && guard++ < 64) { if (a == i) { cnt++; break; } a = D.obj[a].parent; } }
    D.obj[i].desc = malloc(sizeof(int) * cnt); D.obj[i].ndesc = 0;
    for (int j = 0; j < D.nobj; j++) { int a = j, guard = 0; while (a >= 0 && guard++ < 64) { if (a == i) { D.obj[i].desc[D.obj[i].ndesc++] = j; break; } a = D.obj[a].parent; } }
  }
  /* rooms */
  o = cofs("ROOM"); D.nroom = (int)U32(o); D.room = calloc(D.nroom, sizeof(Room));
  for (int i = 0; i < D.nroom; i++) {
    uint32_t e = U32(o + 4 + 4 * i); Room *r = &D.room[i];
    r->name = SP(U32(e)); r->w = (int)U32(e + 8); r->h = (int)U32(e + 12); r->speed = (int)U32(e + 16); r->persistent = r->persistent0 = (int)U32(e + 20);
    r->bgcol = (int)U32(e + 24); r->drawbg = (int)U32(e + 28); r->ccode = I32(e + 32); r->flags = (int)U32(e + 36);
    uint32_t bl = U32(e + 40); int nb = (int)U32(bl);
    for (int k = 0; k < nb && k < 8; k++) { uint32_t b = U32(bl + 4 + 4 * k); RoomBg *B = &r->bg[k];
      B->enabled = (int)U32(b); B->fg = (int)U32(b + 4); B->bg = I32(b + 8); B->x = I32(b + 12); B->y = I32(b + 16);
      B->htiled = (int)U32(b + 20); B->vtiled = (int)U32(b + 24); B->hspeed = I32(b + 28); B->vspeed = I32(b + 32); B->stretch = (int)U32(b + 36); }
    uint32_t vl = U32(e + 44); int nvw = (int)U32(vl);
    for (int k = 0; k < nvw && k < 8; k++) { uint32_t b = U32(vl + 4 + 4 * k); RoomView *V = &r->view[k];
      V->enabled = (int)U32(b); V->xv = I32(b + 4); V->yv = I32(b + 8); V->wv = I32(b + 12); V->hv = I32(b + 16);
      V->xp = I32(b + 20); V->yp = I32(b + 24); V->wp = I32(b + 28); V->hp = I32(b + 32); V->hb = I32(b + 36); V->vb = I32(b + 40);
      V->hs = I32(b + 44); V->vs = I32(b + 48); V->obj = I32(b + 52); }
    uint32_t il = U32(e + 48); r->ninst = (int)U32(il); r->inst = calloc(r->ninst + 1, sizeof(RoomInst));
    for (int k = 0; k < r->ninst; k++) { uint32_t b = U32(il + 4 + 4 * k); RoomInst *I = &r->inst[k];
      I->x = I32(b); I->y = I32(b + 4); I->obj = I32(b + 8); I->id = I32(b + 12); I->ccode = I32(b + 16);
      I->sx = F32(b + 20); I->sy = F32(b + 24); I->col = U32(b + 28); I->rot = F32(b + 32); }
    uint32_t tl = U32(e + 52); r->ntile = (int)U32(tl); r->tile = calloc(r->ntile + 1, sizeof(RoomTile));
    for (int k = 0; k < r->ntile; k++) { uint32_t b = U32(tl + 4 + 4 * k); RoomTile *T = &r->tile[k];
      T->x = I32(b); T->y = I32(b + 4); T->bg = I32(b + 8); T->sx_ = I32(b + 12); T->sy_ = I32(b + 16); T->w = I32(b + 20);
      T->h = I32(b + 24); T->depth = I32(b + 28); T->id = I32(b + 32); T->scx = F32(b + 36); T->scy = F32(b + 40); T->col = U32(b + 44); }
  }
  return 0;
}

const uint8_t *tex_rgba(int page, int *w, int *h) {
  if (page < 0 || page >= D.ntex) return NULL;
  if (!D.texrgba[page]) {
    int W, H; uint8_t *px;
    if (png_decode_rgba(D.texpng[page], D.texlen[page], &W, &H, &px)) { ut_log("texture page %d: PNG decode failed", page); return NULL; }
    D.texrgba[page] = px; D.texw[page] = W; D.texh[page] = H;
  }
  *w = D.texw[page]; *h = D.texh[page]; return D.texrgba[page];
}

/* ---------------- instruction decoding ---------------- */
static int tsize(int t) { switch (t) { case 0: case 3: return 8; case 15: return 0; default: return 4; } }
int code_prepare(int ci) {
  Code *c = &D.code[ci]; if (c->ins) return 0;
  uint32_t a = c->addr, end = a + c->len;
  int cnt = 0; for (uint32_t p = a; p < end; cnt++) { uint32_t w = U32(p); int op = w >> 24, t1 = (w >> 16) & 15; p += 4;
    if (op == 0xC0 || op == 0xC1 || op == 0xC2 || op == 0xC3) p += tsize(t1); else if ((op == 0x45 && t1 != 15) || op == 0xD9) p += 4; }
  c->ins = calloc(cnt + 1, sizeof(Ins)); c->nins = cnt;
  uint32_t *addr = malloc(sizeof(uint32_t) * (cnt + 1));
  int k = 0;
  for (uint32_t p = a; p < end; k++) {
    uint32_t w = U32(p); Ins *I = &c->ins[k]; addr[k] = p;
    I->op = w >> 24; I->t1 = (w >> 16) & 15; I->t2 = (w >> 20) & 15; I->inst = (int16_t)(w & 0xFFFF); p += 4;
    switch (I->op) {
      case 0xC0: case 0xC1: case 0xC2: case 0xC3:
        switch (I->t1) {
          case 0: { double v; memcpy(&v, D.d + p, 8); I->d = v; break; }
          case 1: I->d = F32(p); break;
          case 2: case 4: I->d = I32(p); break;
          case 3: { int64_t v; memcpy(&v, D.d + p, 8); I->d = (double)v; break; }
          case 5: { uint32_t r = U32(p); I->a = (int32_t)(r & 0x07FFFFFF); I->k = (uint8_t)(r >> 24); break; }
          case 6: I->a = I32(p); break;
          case 15: I->d = I->inst; break;
        }
        p += tsize(I->t1); break;
      case 0x84: I->d = I->inst; break;
      case 0x45: if (I->t1 != 15) { uint32_t r = U32(p); I->a = (int32_t)(r & 0x07FFFFFF); I->k = (uint8_t)(r >> 24); p += 4; } break;
      case 0xD9: I->a = (int32_t)U32(p); p += 4; break;
      case 0x15: I->k = (uint8_t)((w >> 8) & 0xFF); break;
      case 0xB6: case 0xB7: case 0xB8: case 0xBA: case 0xBB: {
        if ((w & 0xFFFFFF) == 0xF00000) { I->a = -2; I->k = 1; break; }    /* popenv 'exit magic' */
        int32_t off = (int32_t)(w & 0x7FFFFF); if (off & 0x400000) off -= 0x800000;
        I->a = (int32_t)(addr[k] + off * 4); break; }   /* address for now, converted below */
    }
  }
  for (int i = 0; i < cnt; i++) { Ins *I = &c->ins[i];
    if ((I->op == 0xB6 || I->op == 0xB7 || I->op == 0xB8 || I->op == 0xBA || I->op == 0xBB) && I->a != -2) {
      uint32_t t = (uint32_t)I->a; int lo = 0, hi = cnt - 1, f = cnt;
      while (lo <= hi) { int m = (lo + hi) / 2; if (addr[m] == t) { f = m; break; } if (addr[m] < t) lo = m + 1; else hi = m - 1; }
      I->a = f; } }
  free(addr); return 0;
}

/* decode every texture page now (the app calls this during its opening animation, so no page is decoded mid-game) */
void ut_preload(void) { for (int i = 0; i < D.ntex; i++) if (!D.texrgba[i] && D.texpng[i]) { int w, h; tex_rgba(i, &w, &h); } }

/* ---- which objects are windows: worked out from the game's own draw code ----
   hud    = its draw code (or scripts it calls) reads view_xview / view_yview: it draws fixed on the camera
   winobj = hud and it draws text or rectangles (text boxes, menus, the gold display ...) */
static int fn_is(int fi, const char *pre) { return fi >= 0 && fi < D.nfunc && !strncmp(D.func[fi].name, pre, strlen(pre)); }
static void scan_code(int ci, int depth, int *view, int *textbox, uint8_t *seen) {
  if (ci < 0 || ci >= D.ncode || seen[ci]) return; seen[ci] = 1; code_prepare(ci); Code *c = &D.code[ci];
  for (int k = 0; k < c->nins; k++) { Ins *I = &c->ins[k];
    if ((I->op == 0xC0 || I->op == 0xC1 || I->op == 0xC2 || I->op == 0xC3 || I->op == 0x45) && I->t1 == 5 && I->a >= 0 && I->a < D.nvar) {
      const char *n = D.var[I->a].name; if (!strcmp(n, "view_xview") || !strcmp(n, "view_yview")) *view = 1; }
    if (I->op == 0xD9 && I->a >= 0 && I->a < D.nfunc) {
      if (fn_is(I->a, "draw_text") || fn_is(I->a, "draw_rectangle")) *textbox = 1;
      if (D.func[I->a].kind == FN_SCRIPT && depth < 4) scan_code(D.func[I->a].script, depth + 1, view, textbox, seen); } }
}
static int calls_room_goto(int ci, int depth, uint8_t *seen) {
  if (ci < 0 || ci >= D.ncode || seen[ci]) return 0; seen[ci] = 1; code_prepare(ci); Code *c = &D.code[ci];
  for (int k = 0; k < c->nins; k++) { Ins *I = &c->ins[k];
    if (I->op == 0xD9 && I->a >= 0 && I->a < D.nfunc) {
      if (fn_is(I->a, "room_goto") || fn_is(I->a, "room_goto_next") || fn_is(I->a, "room_goto_previous")) return 1;
      if (D.func[I->a].kind == FN_SCRIPT && depth < 4 && calls_room_goto(D.func[I->a].script, depth + 1, seen)) return 1; } }
  return 0;
}
void classify_objects(void) {
  uint8_t *seen = malloc(D.ncode); int nwin = 0, nhud = 0;
  for (int o = 0; o < D.nobj; o++) {
    int view = 0, tb = 0; memset(seen, 0, D.ncode);
    for (int sub = 0; sub <= 64; sub += 64) {         /* Draw and Draw GUI, own or inherited */
      for (int a = o, g = 0; a >= 0 && g < 64; a = D.obj[a].parent, g++) { Object *ob = &D.obj[a]; int found = 0;
        for (int e = 0; e < ob->nev; e++) if (ob->ev[e].type == 8 && ob->ev[e].sub == sub) { found = 1; for (int k = 0; k < ob->ev[e].ncode; k++) scan_code(ob->ev[e].code[k], 0, &view, &tb, seen); }
        if (found) break; } }
    D.obj[o].hud = (uint8_t)view; D.obj[o].winobj = (uint8_t)(view && tb); nhud += view; nwin += view && tb;
  }
  free(seen); ut_log_quiet("objects drawing on the camera: %d, of them windows: %d", nhud, nwin);
  /* walls: what the player object collides with (its collision events and its parents'), when invisible */
  int pl = find_object("obj_mainchara"), nw = 0;
  for (int a = pl, g = 0; a >= 0 && g < 64; a = D.obj[a].parent, g++)
    for (int e = 0; e < D.obj[a].nev; e++) if (D.obj[a].ev[e].type == 4) { int t = D.obj[a].ev[e].sub; if (t < 0 || t >= D.nobj) continue;
      for (int k = 0; k < D.obj[t].ndesc; k++) { int o = D.obj[t].desc[k]; if (!D.obj[o].visible && !D.obj[o].wall) { D.obj[o].wall = 1; nw++; } } }
  /* blockers that run code every frame are event / puzzle barriers (they move or go away), not walls */
  for (int o = 0; o < D.nobj; o++) if (D.obj[o].wall) { int step = 0;
    for (int a = o, g = 0; a >= 0 && g < 64 && !step; a = D.obj[a].parent, g++) for (int e = 0; e < D.obj[a].nev; e++) if (D.obj[a].ev[e].type == 3) step = 1;
    if (step) { D.obj[o].wall = 0; nw--; } }
  ut_log_quiet("wall objects (the player's invisible collision blockers): %d", nw);
  /* triggers: invisible objects that react when the player touches them (doors to other rooms, cutscene lines);
     the player never walks past them, so for "where can you walk" they close off the area behind them */
  int ntr = 0; uint8_t *seen2 = malloc(D.ncode);
  for (int o = 0; o < D.nobj; o++) { if (D.obj[o].wall || D.obj[o].visible) continue; int hit = 0;
    for (int a = o, g = 0; a >= 0 && g < 64 && !hit; a = D.obj[a].parent, g++) for (int e = 0; e < D.obj[a].nev; e++)
      if (D.obj[a].ev[e].type == 4 && D.obj[a].ev[e].sub >= 0) { for (int b = pl, h = 0; b >= 0 && h < 64; b = D.obj[b].parent, h++) if (D.obj[a].ev[e].sub == b) hit = 1; }
    if (!hit && D.obj[o].sprite >= 0) {   /* doors: their code sends the player to another room */
      memset(seen2, 0, D.ncode);
      for (int a = o, g = 0; a >= 0 && g < 64 && !hit; a = D.obj[a].parent, g++) for (int e = 0; e < D.obj[a].nev && !hit; e++)
        for (int k = 0; k < D.obj[a].ev[e].ncode && !hit; k++) hit = calls_room_goto(D.obj[a].ev[e].code[k], 0, seen2) ? 2 : 0; }
    if (hit) { D.obj[o].trigger = (uint8_t)hit; ntr++; } }   /* 2 = a door to another room */
  free(seen2);
  ut_log_quiet("trigger objects (doors and the like): %d", ntr);
  /* 6.3 projectiles (Itamar: in battles every projectile is seen above everything): the object or one of its parents is a
     bullet parent of the game, or its name says bullet. They pop out in front of all other figures (ut_draw figures_split) */
  static const char *bp[] = { "blt_parent", "obj_floweybullet_parent", "obj_asbulletparent", "obj_amalgambul_parent",
    "obj_sansbullet_parent", "obj_asgorebulparent", "obj_metttestbulletparent", "obj_bulletparent", NULL };
  int npr = 0;
  for (int o = 0; o < D.nobj; o++) { int is = strstr(D.obj[o].name, "bullet") != NULL;
    for (int a = o, g = 0; a >= 0 && g < 64 && !is; a = D.obj[a].parent, g++) for (int k = 0; bp[k] && !is; k++) is = !strcmp(D.obj[a].name, bp[k]);
    /* 7.3: also the bullet families without "bullet" in the name (Itamar: "check if projectiles ever go black"): obj_6bparent
       (Photoshop Flowey's souls), obj_bulletgenparent, blt_*, and names of projectile things (spear, pellet, shot, orb, fire,
       flame, star, bone, knife, bomb, laser, petal, note, ball) - but never furniture, NPCs, signs or monsters (their parent
       is readable / interactable / solid / a monster / the background) and never switches, events, triggers, NPCs */
    static const char *fam[] = { "obj_6bparent", "obj_bulletgenparent", NULL };
    static const char *kw[] = { "spear", "pellet", "shot", "orb", "fire", "flame", "star", "bone", "knife", "bomb", "laser", "petal",
      "note", "ball", NULL };
    static const char *notpar[] = { "obj_readable", "obj_readablesolid", "obj_interactable", "obj_solidparent", "obj_monsterparent",
      "obj_dogeparent", "obj_backgrounder_parent", "obj_face", "obj_solidsmall", "obj_doorparent", NULL };
    static const char *notname[] = { "event", "switch", "npc", "trigger", "checker", "actor", "cosmetic", "hearth", "pickup",
      "musicobject", "drawer", "anim", NULL };
    const char *nm = D.obj[o].name;
    if (!is && D.obj[o].sprite >= 0 && !D.obj[o].winobj) {
      int cand = !strncmp(nm, "blt_", 4);
      for (int a = o, g = 0; a >= 0 && g < 64 && !cand; a = D.obj[a].parent, g++) for (int k = 0; fam[k] && !cand; k++) cand = !strcmp(D.obj[a].name, fam[k]);
      for (int k = 0; kw[k] && !cand; k++) cand = strstr(nm, kw[k]) != NULL;
      for (int a = D.obj[o].parent, g = 0; a >= 0 && g < 64 && cand; a = D.obj[a].parent, g++) for (int k = 0; notpar[k]; k++) if (!strcmp(D.obj[a].name, notpar[k])) cand = 0;
      for (int k = 0; notname[k] && cand; k++) if (strstr(nm, notname[k])) cand = 0;
      is = cand; }
    if (is && strstr(nm, "master") == NULL) { D.obj[o].proj = 1; npr++; } }
  /* 7.1: the SOUL (the heart you move in battles) also stands in front of everything: an object named *heart* (not
     *hearth*) whose sprite is a spr_heart* picture and that isn't a window object (the menu cursor heart stays in its window) */
  for (int o = 0; o < D.nobj; o++) { int sp = D.obj[o].sprite; const char *n = D.obj[o].name;
    if (sp >= 0 && !D.obj[o].winobj && strstr(n, "heart") && !strstr(n, "hearth") && !strncmp(D.spr[sp].name, "spr_heart", 9)) { D.obj[o].proj = 1; npr++; } }
  /* Build 13.1: Undyne's green-soul shield (lines + a circle around the heart) is in front like the heart - it was hidden
     behind the battle box's black 3D inside */
  { int o = find_object("obj_spearblocker"); if (o >= 0 && !D.obj[o].proj) { D.obj[o].proj = 1; npr++; } }
  /* 15.7 (Itamar): the damage number + life bar over a monster you hit (Asgore's was swallowed by his big popped-out
     figure) - in front like the heart */
  /* Build 19.2 (Itamar, Asgore's fight): obj_eyeflash, the glint in his eye before the spear swipe (three flashes), was
     made of blocks but sat inside his black popped-out body - in front like the heart */
  { static const char *const dmg[] = { "obj_dmgwriter", "obj_dmgwriter_old", "obj_floweydmgwriter", "obj_eyeflash", NULL };
    for (int k = 0; dmg[k]; k++) { int o = find_object(dmg[k]); if (o >= 0 && !D.obj[o].proj) { D.obj[o].proj = 1; npr++; } } }
  /* 15.6: Hotland's laser objects draw the beams of the quick laser fight (room_fastbattle): in front like bullets there
     (behind the battle box's black inside they were invisible). On the map they lie flat (obj_always_flat). */
  for (int o = 0; o < D.nobj; o++) { const char *n = D.obj[o].name;
    if ((!strncmp(n, "obj_orangelaser", 15) || !strncmp(n, "obj_bluelaser", 13)) && !D.obj[o].proj) { D.obj[o].proj = 1; npr++; } }
  /* Build 19.2 (Itamar, Asgore's fight: "his eyes aren't glowing three times"): obj_asgore_spearswipegen is ASGORE HIMSELF
     holding the spear before the swipe (its sprite, no draw code). "spear" in its name made it a projectile = in front
     of everything, so his body covered the glint in his eye (obj_eyeflash, in front since this build). It stands like
     a normal figure again; the swipe itself (obj_asgore_spearswipe) stays a projectile. */
  { int o = find_object("obj_asgore_spearswipegen"); if (o >= 0 && D.obj[o].proj) { D.obj[o].proj = 0; npr--; } }
  ut_log_quiet("projectile objects: %d", npr);
}
