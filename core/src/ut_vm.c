// ut_vm.c - our bytecode interpreter for GameMaker Studio 1.4 code (bytecode version 16), worked out from data.win.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define STACK_MAX 65536
static Value stk[STACK_MAX]; static int sp;
const char *vm_last_code;
Inst *vm_cur_self;
const char *vm_stack_names[512]; int vm_stack_n;
const char *vm_backtrace(void) { static char b[1024]; int l = 0; b[0] = 0; for (int i = vm_stack_n - 1; i >= 0 && i >= vm_stack_n - 6; i--) l += snprintf(b + l, sizeof b - l, "%s%s", l ? " < " : "", vm_stack_names[i]); return b; }
static int depth_guard;

static int gm_size(int gm) { switch (gm) { case 0: case 3: return 8; case 5: case 6: return 16; default: return 4; } }
static inline void push(Value v) { if (sp >= STACK_MAX) { ut_halt("stack overflow in %s", vm_last_code); return; } stk[sp++] = v; }
static inline Value pop(void) { if (sp <= 0) { ut_halt("stack underflow in %s", vm_last_code); return V_undef(); } return stk[--sp]; }

/* ---- instance resolution ---- */
static Inst *first_of(int obj) {
  if (obj < 0 || obj >= D.nobj) return NULL;
  for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (n->alive && !n->deactivated && obj_is(n->obj, obj)) return n; }
  return NULL;
}
/* returns a single instance for reading; for writes see write_targets */
static Inst *target_inst(Ctx *c, int t) {
  if (t == -1 || t == -6) return c->self;
  if (t == -2) return c->other;
  if (t == -3) { for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && !S.inst[i]->deactivated) return S.inst[i]; return NULL; }
  if (t >= UT_IDBASE) return inst_by_id(t);
  if (t >= 0) return first_of(t);
  return NULL;
}

static void err_noinst(int t, int vidx) {
  static int n; if (n++ < 30) ut_log("variable %s: no instance %d (in %s)", D.var[vidx].name, t, vm_last_code);
}

/* read variable vidx of target t (array index ai or -1) */
static void var_read(Ctx *c, int vidx, int t, int ai, Value *out) {
  VarInfo *vi = &D.var[vidx];
  if (vi->bltn >= 0) {
    Inst *in = (t == -5 || t == -7) ? c->self : target_inst(c, t);
    if (!bv_get(c, in, vi->bltn, ai, out)) { *out = V_real(0); }
    return;
  }
  Value *slot = NULL;
  if (t == -7) { if (vi->varid >= 0 && vi->varid < c->nlocals) slot = &c->locals[vi->varid]; }
  else if (t == -5) { if (vi->varid >= 0 && vi->varid < S.nglob) slot = &S.glob[vi->varid]; }
  else { Inst *in = target_inst(c, t); if (!in) { err_noinst(t, vidx); *out = V_real(0); return; } slot = vm_get(&in->vars, vi->varid); }
  if (!slot || slot->t == VT_UNDEF) {
    if (!slot) { static int n; if (n++ < 40) ut_log("read of unset variable %s (target %d, in %s)", vi->name, t, vm_last_code); }
    *out = slot ? V_undef() : V_real(0); return;
  }
  if (ai >= 0) {
    if (slot->t != VT_ARR) { if (ai == 0) { val_copy(out, slot); return; } *out = V_real(0); return; }
    Value *e = arr_get(slot->a, ai);
    if (!e) { static int n; if (n++ < 40) ut_log("array %s index %d out of range (in %s)", vi->name, ai, vm_last_code); *out = V_real(0); return; }
    val_copy(out, e); return;
  }
  val_copy(out, slot);
}

static void slot_store(Value *slot, int ai, Value *v) {
  if (ai < 0) { val_free(slot); *slot = *v; return; }
  if (slot->t != VT_ARR) { val_free(slot); slot->t = VT_ARR; slot->gm = 5; slot->a = arr_new(); }
  else if (slot->a->refc > 1) {                     /* copy on write */
    Arr *o = slot->a, *n = arr_new();
    for (int r = 0; r < o->nrows; r++) for (int i = 0; i < o->rows[r].n; i++) { Value *d = arr_slot(n, r * 32000 + i); val_copy(d, &o->rows[r].v[i]); }
    o->refc--; slot->a = n;
  }
  Value *e = arr_slot(slot->a, ai); val_free(e); *e = *v;
}

static void var_write(Ctx *c, int vidx, int t, int ai, Value *v) {   /* takes ownership of *v */
  VarInfo *vi = &D.var[vidx];
  if (vi->bltn >= 0) {
    if (t == -3 || (t >= 0 && t < UT_IDBASE)) {
      for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i]; if (n->alive && !n->deactivated && (t == -3 || obj_is(n->obj, t))) bv_set(c, n, vi->bltn, ai, v); }
    } else {
      Inst *in = (t == -5 || t == -7) ? c->self : target_inst(c, t);
      bv_set(c, in, vi->bltn, ai, v);
    }
    val_free(v); return;
  }
  if (t == -7) { if (vi->varid >= 0 && vi->varid < c->nlocals) slot_store(&c->locals[vi->varid], ai, v); else val_free(v); return; }
  if (t == -5) { if (vi->varid >= 0 && vi->varid < S.nglob) { if (ai < 0) cheat_guard_global(vi->varid, &S.glob[vi->varid], v); slot_store(&S.glob[vi->varid], ai, v); } else val_free(v); return; }
  if (t == -3 || (t >= 0 && t < UT_IDBASE)) {
    int any = 0;
    for (int i = 0; i < S.ninst; i++) { Inst *n = S.inst[i];
      if (n->alive && !n->deactivated && (t == -3 || obj_is(n->obj, t))) { Value cp; val_copy(&cp, v); slot_store(vm_set(&n->vars, vi->varid), ai, &cp); any = 1; } }
    if (!any) err_noinst(t, vidx);
    val_free(v); return;
  }
  Inst *in = target_inst(c, t);
  if (!in) { err_noinst(t, vidx); val_free(v); return; }
  slot_store(vm_set(&in->vars, vi->varid), ai, v);
}

static int to_target(const Value *v) {
  if (v->t == VT_REAL) return (int)lrint(v->r);
  return -4;
}

/* ---- arithmetic ---- */
static int res_gm(int a, int b) { if (a == 5 || b == 5) return 5; if (a == 6 || b == 6) return 6; if (a == 0 || b == 0) return 0; return a > b ? a : b; }
static int64_t toint(const Value *v) { return (int64_t)llrint(val_real(v)); }
#define EPS 0.00001
static int cmp_vals(const Value *a, const Value *b, int kind) {
  int r;
  if (a->t == VT_STR && b->t == VT_STR) { int c = strcmp(a->s->s, b->s->s);
    switch (kind) { case 1: return c < 0; case 2: return c <= 0; case 3: return c == 0; case 4: return c != 0; case 5: return c >= 0; case 6: return c > 0; } return 0; }
  if (a->t == VT_STR || b->t == VT_STR) {
    if (a->t == VT_UNDEF || b->t == VT_UNDEF) return kind == 4;
    static int n; if (n++ < 20) ut_log("compare string with number (in %s)", vm_last_code); return kind == 4; }
  if (a->t == VT_UNDEF || b->t == VT_UNDEF) { int eq = a->t == b->t; return kind == 3 ? eq : kind == 4 ? !eq : 0; }
  double x = val_real(a), y = val_real(b), d = x - y; int eq = fabs(d) <= EPS;
  switch (kind) { case 1: r = !eq && x < y; break; case 2: r = eq || x < y; break; case 3: r = eq; break; case 4: r = !eq; break;
    case 5: r = eq || x > y; break; case 6: r = !eq && x > y; break; default: r = 0; }
  return r;
}

static void binop(int op, int t1, int t2) {
  Value b = pop(), a = pop(), r; r.t = VT_REAL; r.gm = (uint8_t)res_gm(a.gm, b.gm);
  if (op == 0x0C && (a.t == VT_STR || b.t == VT_STR)) {
    if (a.t == VT_STR && b.t == VT_STR) { Str *s = malloc(sizeof(Str) + a.s->len + b.s->len + 1); s->refc = 1; s->len = a.s->len + b.s->len;
      memcpy(s->s, a.s->s, a.s->len); memcpy(s->s + a.s->len, b.s->s, b.s->len + 1); r = V_strn(s); }
    else { char t[64], u[64]; static int n; if (n++ < 20) ut_log("add string and number (in %s)", vm_last_code);
      r = V_strn(str_fmt("%s%s", val_cstr(&a, t, 64), val_cstr(&b, u, 64))); }
    val_free(&a); val_free(&b); push(r); return;
  }
  if (op == 0x08 && a.t == VT_STR && b.t == VT_REAL) {   /* string * n = repeat */
    int n = (int)b.r; Str *s = malloc(sizeof(Str) + (size_t)a.s->len * (n > 0 ? n : 0) + 1); s->refc = 1; s->len = 0;
    for (int i = 0; i < n; i++) { memcpy(s->s + s->len, a.s->s, a.s->len); s->len += a.s->len; } s->s[s->len] = 0;
    val_free(&a); push(V_strn(s)); return;
  }
  double x = val_real(&a), y = val_real(&b);
  int logical = (t1 == 4 && t2 == 4);
  switch (op) {
    case 0x08: r.r = x * y; break;
    case 0x09: if (y == 0) { static int n; if (n++ < 10) ut_log("division by zero (in %s)", vm_last_code); r.r = 0; } else r.r = x / y; break;
    case 0x0A: { int64_t q = (int64_t)y; r.r = q ? (double)((int64_t)x / q) : 0; break; }      /* div */
    case 0x0B: r.r = y != 0 ? fmod(x, y) : 0; break;                                           /* mod (%) */
    case 0x0C: r.r = x + y; break;
    case 0x0D: r.r = x - y; break;
    case 0x0E: r.r = logical ? (double)(val_truthy(&a) && val_truthy(&b)) : (double)(toint(&a) & toint(&b)); break;
    case 0x0F: r.r = logical ? (double)(val_truthy(&a) || val_truthy(&b)) : (double)(toint(&a) | toint(&b)); break;
    case 0x10: r.r = logical ? (double)(val_truthy(&a) != val_truthy(&b)) : (double)(toint(&a) ^ toint(&b)); break;
    case 0x13: r.r = (double)(toint(&a) << toint(&b)); break;
    case 0x14: r.r = (double)(toint(&a) >> toint(&b)); break;
  }
  if (logical) r.gm = 4;
  val_free(&a); val_free(&b); push(r);
}

typedef struct { Inst *self, *other; int *ids; int n, pos; } Env;

int vm_run(int ci, Inst *self, Inst *other, Value *args, int argc, Value *ret, EvCtx ev) {
  if (ci < 0 || ci >= D.ncode) { if (ret) *ret = V_real(0); return -1; }
  if (++depth_guard > 400) { ut_halt("script recursion too deep (%s)", D.code[ci].name); depth_guard--; return -1; }
  Code *code = &D.code[ci]; if (!code->ins) code_prepare(ci);
  const char *prev_code = vm_last_code; vm_last_code = code->name; if (vm_stack_n < 512) vm_stack_names[vm_stack_n] = code->name; vm_stack_n++;
  Inst *prev_self = vm_cur_self; vm_cur_self = self;
  Ctx C; C.self = self; C.other = other; C.args = args; C.argc = argc; C.ev = ev;
  int nl = D.maxlocals + 1; Value lbuf[64]; Value *locals = nl <= 64 ? lbuf : malloc(sizeof(Value) * nl);
  for (int i = 0; i < nl; i++) locals[i] = V_undef();
  C.locals = locals; C.nlocals = nl;
  int base = sp; Env envs[32]; int nenv = 0;
  Value result = V_real(0);
  const Ins *I = code->ins; int pc = 0, n = code->nins;
  while (pc < n && !S.halted) {
    const Ins *in = &I[pc++];
    switch (in->op) {
      case 0xC0: case 0xC1: case 0xC2: case 0xC3: {   /* push */
        if (in->t1 == 5) {
          int t = in->inst, ai = -1;
          if (in->k == 0x00) { Value iv = pop(), tv = pop(); ai = (int)toint(&iv); t = to_target(&tv); val_free(&iv); val_free(&tv); }
          else if (in->k == 0x80) { Value tv = pop(); t = to_target(&tv); val_free(&tv); }
          else if (in->op == 0xC1) t = -7; else if (in->op == 0xC2) t = -5;
          Value v; var_read(&C, in->a, t, ai, &v); v.gm = 5; push(v);
        } else if (in->t1 == 6) { Value v; v.t = VT_STR; v.gm = 6; v.s = (in->a >= 0 && in->a < D.nstr) ? D.str[in->a] : str_new("", 0); push(v); }
        else { Value v = V_real(in->d); v.gm = in->t1; push(v); }
        break; }
      case 0x84: { Value v = V_real(in->d); v.gm = 15; push(v); break; }
      case 0x45: {   /* pop (store) */
        int t = in->inst, ai = -1; Value v;
        if (in->t1 == 2) {           /* compound assignment: value on top */
          v = pop();
          if (in->k == 0x00) { Value iv = pop(), tv = pop(); ai = (int)toint(&iv); t = to_target(&tv); val_free(&iv); val_free(&tv); }
          else if (in->k == 0x80) { Value tv = pop(); t = to_target(&tv); val_free(&tv); }
        } else {
          if (in->k == 0x00) { Value iv = pop(), tv = pop(); ai = (int)toint(&iv); t = to_target(&tv); val_free(&iv); val_free(&tv); }
          else if (in->k == 0x80) { Value tv = pop(); t = to_target(&tv); val_free(&tv); }
          v = pop();
        }
        if (D.var[in->a].insttype == -7 && in->k == 0xA0) t = -7;
        v.gm = 5; var_write(&C, in->a, t, ai, &v); break; }
      case 0x86: {   /* dup */
        int bytes = (in->inst & 0xFF) + 1; bytes *= gm_size(in->t1 == 5 ? 5 : in->t1 == 6 ? 6 : in->t1);
        int k = sp, acc = 0; while (acc < bytes && k > base) { k--; acc += gm_size(stk[k].gm); }
        int cnt = sp - k; for (int j = 0; j < cnt; j++) { Value cp; val_copy(&cp, &stk[k + j]); push(cp); }
        break; }
      case 0x9E: { Value v = pop(); val_free(&v); break; }
      case 0x07: { /* conv */
        Value *v = &stk[sp - 1]; int to = in->t2;
        if ((to == 2 || to == 3) && v->t == VT_REAL) v->r = (double)llrint(v->r);
        else if (to == 4 && v->t == VT_REAL) v->r = v->r >= 0.5;
        else if (to == 6 && v->t == VT_REAL) { char t[64]; Value s = V_str(val_cstr(v, t, 64)); *v = s; }
        else if ((to == 0 || to == 2 || to == 3) && v->t == VT_STR && in->t1 == 6) { /* conv.s.d: keep */ }
        v->gm = (uint8_t)to; break; }
      case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x10: case 0x13: case 0x14:
        binop(in->op, in->t1, in->t2); break;
      case 0x11: { Value *v = &stk[sp - 1]; if (v->t == VT_REAL) v->r = -v->r; break; }
      case 0x12: { Value *v = &stk[sp - 1];
        if (in->t1 == 4) v->r = !val_truthy(v); else { int64_t x = toint(v); val_free(v); *v = V_real((double)~x); } v->t = VT_REAL; break; }
      case 0x15: { Value b = pop(), a = pop(); int r = cmp_vals(&a, &b, in->k); val_free(&a); val_free(&b); Value v = V_real(r); v.gm = 4; push(v); break; }
      case 0xB6: pc = in->a; break;
      case 0xB7: { Value v = pop(); int t = val_truthy(&v); val_free(&v); if (t) pc = in->a; break; }
      case 0xB8: { Value v = pop(); int t = val_truthy(&v); val_free(&v); if (!t) pc = in->a; break; }
      case 0xBA: { /* pushenv */
        Value tv = pop(); int t = to_target(&tv); val_free(&tv);
        int *ids = NULL; int cnt = target_list(&C, t, &ids);
        if (nenv >= 32) { ut_halt("with nesting too deep"); free(ids); break; }
        Env *e = &envs[nenv++]; e->self = C.self; e->other = C.other; e->ids = ids; e->n = cnt; e->pos = 0;
        Inst *first = NULL; while (e->pos < e->n && !(first = inst_by_id(e->ids[e->pos]))) e->pos++;
        if (!first) { pc = in->a; break; }   /* to popenv, which finds nothing more */
        C.other = e->self; C.self = first; vm_cur_self = first; break; }
      case 0xBB: { /* popenv */
        if (!nenv) break;
        Env *e = &envs[nenv - 1];
        if (in->a != -2) {
          Inst *nx = NULL; e->pos++; while (e->pos < e->n && !(nx = inst_by_id(e->ids[e->pos]))) e->pos++;
          if (nx) { C.self = nx; vm_cur_self = nx; pc = in->a; break; }
        }
        C.self = e->self; C.other = e->other; vm_cur_self = C.self; free(e->ids); nenv--; break; }
      case 0xD9: { /* call */
        int argc2 = in->inst; Func *f = &D.func[in->a];
        Value av[32]; int na = argc2 < 32 ? argc2 : 32;
        for (int i = 0; i < argc2; i++) { Value v = pop(); if (i < 32) av[i] = v; else val_free(&v); }
        Value r = V_real(0);
        if (f->kind == FN_SCRIPT) { vm_last_code = code->name; vm_run(f->script, C.self, C.other, av, na, &r, C.ev); vm_last_code = code->name; }
        else if (f->kind == FN_BUILTIN) f->fn(&C, &r, na, av);
        else { if (!f->warned) { f->warned = 1; ut_log("missing built-in: %s (first used in %s)", f->name, code->name); } }
        for (int i = 0; i < na; i++) val_free(&av[i]);
        r.gm = 5; push(r); break; }
      case 0x9C: { result = pop(); goto done; }
      case 0x9D: goto done;
      case 0xFF: break;   /* chkindex: nothing to do */
      default: ut_halt("unknown opcode %02x in %s", in->op, code->name); break;
    }
  }
done:
  while (nenv) { Env *e = &envs[--nenv]; free(e->ids); }
  while (sp > base) { sp--; val_free(&stk[sp]); }
  for (int i = 0; i < nl; i++) val_free(&locals[i]);
  if (locals != lbuf) free(locals);
  if (ret) *ret = result; else val_free(&result);
  vm_last_code = prev_code; depth_guard--; vm_stack_n--; vm_cur_self = prev_self;
  return 0;
}

void vm_init(void) {
  for (int i = 0; i < D.nfunc; i++) {
    Func *f = &D.func[i];
    for (int s = 0; s < D.nscr; s++) if (!strcmp(D.scr[s].name, f->name)) { f->kind = FN_SCRIPT; f->script = D.scr[s].ccode; break; }
  }
}
