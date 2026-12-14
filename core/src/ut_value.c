// ut_value.c - GameMaker values: reals, reference-counted strings, arrays (copy on write), per-instance variable maps.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

Str *str_new(const char *s, int len) {
  if (len < 0) len = (int)strlen(s);
  Str *r = malloc(sizeof(Str) + len + 1); r->refc = 1; r->len = len; if (len) memcpy(r->s, s, len); r->s[len] = 0; return r;
}
Str *str_fmt(const char *fmt, ...) {
  char buf[1024]; va_list ap; va_start(ap, fmt); int n = vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  if (n < (int)sizeof buf) return str_new(buf, n);
  Str *r = malloc(sizeof(Str) + n + 1); r->refc = 1; r->len = n; va_start(ap, fmt); vsnprintf(r->s, n + 1, fmt, ap); va_end(ap); return r;
}
void str_unref(Str *s) { if (s->refc < 0) return; if (--s->refc == 0) free(s); }
Value V_str(const char *s) { Value v; v.t = VT_STR; v.gm = 6; v.s = str_new(s, -1); return v; }
Value V_strn(Str *s) { Value v; v.t = VT_STR; v.gm = 6; v.s = s; return v; }

Arr *arr_new(void) { Arr *a = calloc(1, sizeof(Arr)); a->refc = 1; return a; }
void arr_unref(Arr *a) {
  if (--a->refc > 0) return;
  for (int r = 0; r < a->nrows; r++) { for (int i = 0; i < a->rows[r].n; i++) val_free(&a->rows[r].v[i]); free(a->rows[r].v); }
  free(a->rows); free(a);
}
Value *arr_get(Arr *a, int idx) {
  if (idx < 0) return NULL; int r = idx / 32000, c = idx % 32000;
  if (r >= a->nrows || c >= a->rows[r].n) return NULL; return &a->rows[r].v[c];
}
Value *arr_slot(Arr *a, int idx) {
  if (idx < 0) idx = 0; int r = idx / 32000, c = idx % 32000;
  if (r >= a->nrows) { a->rows = realloc(a->rows, sizeof(ArrRow) * (r + 1)); memset(a->rows + a->nrows, 0, sizeof(ArrRow) * (r + 1 - a->nrows)); a->nrows = r + 1; }
  ArrRow *R = &a->rows[r];
  if (c >= R->cap) { int nc = R->cap ? R->cap * 2 : 8; while (nc <= c) nc *= 2; R->v = realloc(R->v, sizeof(Value) * nc); R->cap = nc; }
  while (R->n <= c) { R->v[R->n] = V_real(0); R->n++; }      /* GM fills the gap with 0 */
  return &R->v[c];
}
int arr_len(Arr *a, int row) { return row < a->nrows ? a->rows[row].n : 0; }

void val_free(Value *v) {
  if (v->t == VT_STR) str_unref(v->s); else if (v->t == VT_ARR) arr_unref(v->a);
  v->t = VT_UNDEF; v->r = 0;
}
void val_copy(Value *dst, const Value *src) {
  *dst = *src; if (src->t == VT_STR) str_ref(src->s); else if (src->t == VT_ARR) src->a->refc++;
}
static int warned_str;
double val_real(const Value *v) {
  switch (v->t) {
    case VT_REAL: return v->r;
    case VT_STR: if (warned_str < 20) { warned_str++; ut_log("number expected, got string \"%.30s\" (in %s)", v->s->s, vm_last_code ? vm_last_code : "?"); } return 0;
    case VT_PTR: return (double)(intptr_t)v->p;
    default: return 0;
  }
}
int val_truthy(const Value *v) { return v->t == VT_REAL ? v->r >= 0.5 : 0; }
const char *val_cstr(const Value *v, char *tmp, int n) {
  switch (v->t) {
    case VT_STR: return v->s->s;
    case VT_REAL: { double r = v->r;
      if (r == floor(r) && fabs(r) < 1e15) snprintf(tmp, n, "%.0f", r == 0 ? 0.0 : r);
      else { snprintf(tmp, n, "%.2f", r); }
      return tmp; }
    case VT_UNDEF: return "undefined";
    default: return "";
  }
}

/* ---------------- VarMap ---------------- */
static inline unsigned hidx(int id, int cap) { return ((unsigned)id * 2654435761u) & (unsigned)(cap - 1); }
Value *vm_get(VarMap *m, int id) {
  if (!m->cap) return NULL;
  for (unsigned i = hidx(id, m->cap);; i = (i + 1) & (m->cap - 1)) { if (m->key[i] == id) return &m->val[i]; if (m->key[i] == -1) return NULL; }
}
Value *vm_set(VarMap *m, int id) {
  if ((m->n + 1) * 4 >= m->cap * 3) {
    int oc = m->cap; int32_t *ok = m->key; Value *ov = m->val; int nc = oc ? oc * 2 : 16;
    m->key = malloc(sizeof(int32_t) * nc); m->val = malloc(sizeof(Value) * nc); m->cap = nc; m->n = 0;
    for (int i = 0; i < nc; i++) m->key[i] = -1;
    for (int i = 0; i < oc; i++) if (ok[i] != -1) { unsigned j = hidx(ok[i], nc); while (m->key[j] != -1) j = (j + 1) & (nc - 1); m->key[j] = ok[i]; m->val[j] = ov[i]; m->n++; }
    free(ok); free(ov);
  }
  unsigned i = hidx(id, m->cap);
  while (m->key[i] != -1) { if (m->key[i] == id) return &m->val[i]; i = (i + 1) & (m->cap - 1); }
  m->key[i] = id; m->val[i] = V_undef(); m->n++; return &m->val[i];
}
void vm_clear(VarMap *m) {
  for (int i = 0; i < m->cap; i++) if (m->key[i] != -1) val_free(&m->val[i]);
  free(m->key); free(m->val); memset(m, 0, sizeof *m);
}
