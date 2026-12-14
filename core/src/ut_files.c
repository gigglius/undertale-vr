// ut_files.c - the game's own save files: ini files (undertale.ini, config.ini, system_information_96x), text files (file0,
// file8, file9 ...), file_exists / delete / rename. All names are kept inside the save folder given to ut_init.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <errno.h>

static char savedir[1024];

/* a file name from the game -> a path inside the save folder (no folders, no '..') */
static void spath(const char *name, char *out, int n) {
  const char *b = name; for (const char *p = name; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
  char clean[256]; int k = 0; for (const char *p = b; *p && k < 250; p++) clean[k++] = (*p == '.' && p[1] == '.') ? '_' : *p; clean[k] = 0;
  if (!k) snprintf(clean, sizeof clean, "_");
  snprintf(out, n, "%s/%s", savedir, clean);
}
static int write_atomic(const char *path, const char *data, size_t len) {
  char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb"); if (!f) { ut_log("can't write %s", path); return -1; }
  size_t w = fwrite(data, 1, len, f); int bad = w != len; if (fclose(f)) bad = 1;
  if (bad) { remove(tmp); ut_log("write failed %s", path); return -1; }
  if (rename(tmp, path)) { remove(path); if (rename(tmp, path)) { ut_log("rename failed %s", path); return -1; } }
  return 0;
}
static char *read_text(const char *path, size_t *n) {
  FILE *f = fopen(path, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
  if (L < 0) { fclose(f); return NULL; } char *d = malloc((size_t)L + 1); size_t r = fread(d, 1, (size_t)L, f); fclose(f); d[r] = 0; *n = r; return d;
}

void files_init(const char *dir) {
  snprintf(savedir, sizeof savedir, "%s", dir && *dir ? dir : ".");
  UT_MKDIR(savedir);
}
void files_flush(void) {}

/* ================= ini ================= */
typedef struct { char *sec, *key, *val; } IniE;
static IniE *ini; static int nini, capini, ini_open_flag, ini_dirty; static char ini_path[1100];
static void ini_clear(void) { for (int i = 0; i < nini; i++) { free(ini[i].sec); free(ini[i].key); free(ini[i].val); } nini = 0; }
static char *trim(char *s) { while (*s && isspace((unsigned char)*s)) s++; char *e = s + strlen(s); while (e > s && isspace((unsigned char)e[-1])) *--e = 0; return s; }
static void ini_add(const char *sec, const char *key, const char *val) {
  if (nini >= capini) { capini = capini ? capini * 2 : 64; ini = realloc(ini, sizeof(IniE) * capini); }
  ini[nini].sec = strdup(sec); ini[nini].key = strdup(key); ini[nini].val = strdup(val); nini++;
}
static void ini_parse(const char *text) {
  char sec[256] = ""; const char *p = text;
  while (*p) {
    const char *e = p; while (*e && *e != '\n') e++;
    char line[2048]; int L = (int)(e - p); if (L > 2047) L = 2047; memcpy(line, p, L); line[L] = 0; p = *e ? e + 1 : e;
    char *s = trim(line);
    if (*s == '[') { char *q = strchr(s, ']'); if (q) *q = 0; snprintf(sec, sizeof sec, "%s", s + 1); continue; }
    if (*s == ';' || *s == '#' || !*s) continue;
    char *eq = strchr(s, '='); if (!eq) continue; *eq = 0;
    char *k = trim(s), *v = trim(eq + 1); size_t vl = strlen(v);
    if (vl >= 2 && v[0] == '"' && v[vl - 1] == '"') { v[vl - 1] = 0; v++; }
    ini_add(sec, k, v);
  }
}
static int ini_find(const char *sec, const char *key) {
  for (int i = 0; i < nini; i++) if (!strcmp(ini[i].sec, sec) && !strcmp(ini[i].key, key)) return i; return -1;
}
static char *ini_serialize(size_t *n) {
  size_t cap = 256, len = 0; char *o = malloc(cap);
  #define APP(s) do { size_t l_ = strlen(s); while (len + l_ + 1 > cap) { cap *= 2; o = realloc(o, cap); } memcpy(o + len, s, l_); len += l_; } while (0)
  /* sections in first-seen order, keys in their order */
  for (int i = 0; i < nini; i++) {
    int seen = 0; for (int j = 0; j < i; j++) if (!strcmp(ini[j].sec, ini[i].sec)) { seen = 1; break; } if (seen) continue;
    APP("["); APP(ini[i].sec); APP("]\r\n");
    for (int j = i; j < nini; j++) if (!strcmp(ini[j].sec, ini[i].sec)) { APP(ini[j].key); APP("=\""); APP(ini[j].val); APP("\"\r\n"); }
  }
  o[len] = 0; *n = len; return o;
}
#define F(name) static void name(Ctx *c, Value *ret, int argc, Value *argv)
#define UNUSED (void)c; (void)ret; (void)argc; (void)argv
static const char *SA(int argc, Value *argv, int i, char *t) { return i < argc ? val_cstr(&argv[i], t, 64) : ""; }
static double RA(int argc, Value *argv, int i) { return i < argc ? val_real(&argv[i]) : 0; }
static void ini_implicit_close(void) {   /* GameMaker closes an open ini when another is opened */
  if (ini_open_flag && ini_path[0] && ini_dirty) { size_t n; char *s = ini_serialize(&n); write_atomic(ini_path, s, n); free(s); }
  ini_clear(); ini_open_flag = 0; ini_dirty = 0; }
F(f_ini_open) { UNUSED; char t[64]; ini_implicit_close();
  spath(SA(argc, argv, 0, t), ini_path, sizeof ini_path); size_t n; char *d = read_text(ini_path, &n); if (d) { ini_parse(d); free(d); }
  ini_open_flag = 1; ini_dirty = 0; }
F(f_ini_open_from_string) { UNUSED; char t[64]; ini_implicit_close(); ini_parse(SA(argc, argv, 0, t)); ini_path[0] = 0; ini_open_flag = 1; ini_dirty = 0; }
F(f_ini_close) { UNUSED; size_t n; char *s = ini_serialize(&n);
  if (ini_path[0] && ini_dirty) write_atomic(ini_path, s, n);
  *ret = V_strn(str_new(s, (int)n)); free(s); ini_clear(); ini_open_flag = 0; ini_dirty = 0; }
F(f_ini_read_real) { UNUSED; char a[64], b[64]; int i = ini_find(SA(argc, argv, 0, a), SA(argc, argv, 1, b));
  if (i >= 0) { char *e; double v = strtod(ini[i].val, &e); if (e != ini[i].val) { *ret = V_real(v); return; } }
  *ret = V_real(RA(argc, argv, 2)); }
F(f_ini_read_string) { UNUSED; char a[64], b[64], d[64]; int i = ini_find(SA(argc, argv, 0, a), SA(argc, argv, 1, b));
  *ret = V_str(i >= 0 ? ini[i].val : SA(argc, argv, 2, d)); }
static void ini_set(const char *s, const char *k, const char *v) { int i = ini_find(s, k); if (i >= 0) { free(ini[i].val); ini[i].val = strdup(v); } else ini_add(s, k, v); ini_dirty = 1; }
F(f_ini_write_real) { UNUSED; char a[64], b[64], v[64]; snprintf(v, sizeof v, "%.6f", RA(argc, argv, 2)); ini_set(SA(argc, argv, 0, a), SA(argc, argv, 1, b), v); }
F(f_ini_write_string) { UNUSED; char a[64], b[64], d[64]; ini_set(SA(argc, argv, 0, a), SA(argc, argv, 1, b), SA(argc, argv, 2, d)); }
F(f_ini_section_exists) { UNUSED; char a[64]; const char *s = SA(argc, argv, 0, a); for (int i = 0; i < nini; i++) if (!strcmp(ini[i].sec, s)) { *ret = V_real(1); return; } *ret = V_real(0); }

/* ================= text files ================= */
typedef struct { int used, write; char path[1100]; char *buf; size_t len, cap, pos; } TFile;
static TFile tf[32];
static int tf_new(void) { for (int i = 1; i < 32; i++) if (!tf[i].used) { memset(&tf[i], 0, sizeof tf[i]); tf[i].used = 1; return i; } return -1; }
static TFile *tf_get(double h) { int i = (int)h; return i > 0 && i < 32 && tf[i].used ? &tf[i] : NULL; }
static void tf_app(TFile *f, const char *s, size_t n) { if (f->len + n + 1 > f->cap) { f->cap = (f->len + n + 1) * 2; f->buf = realloc(f->buf, f->cap); } memcpy(f->buf + f->len, s, n); f->len += n; }
F(f_file_text_open_read) { UNUSED; char t[64]; char p[1100]; spath(SA(argc, argv, 0, t), p, sizeof p); size_t n; char *d = read_text(p, &n);
  if (!d) {   /* 7.6: not among the saves -> the game's own folder (credits.txt next to data.win: the end credits' names) */
    const char *nm = strrchr(p, '/'); snprintf(p, sizeof p, "%s%s", S.data_dir, nm ? nm : "/"); d = read_text(p, &n); }
  if (!d) { *ret = V_real(-1); return; } int h = tf_new(); if (h < 0) { free(d); *ret = V_real(-1); return; }
  tf[h].buf = d; tf[h].len = n; snprintf(tf[h].path, sizeof tf[h].path, "%s", p); *ret = V_real(h); }
F(f_file_text_open_write) { UNUSED; char t[64]; int h = tf_new(); if (h < 0) { *ret = V_real(-1); return; } tf[h].write = 1; spath(SA(argc, argv, 0, t), tf[h].path, sizeof tf[h].path); *ret = V_real(h); }
F(f_file_text_close) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f) return; if (f->write) write_atomic(f->path, f->buf ? f->buf : "", f->len); free(f->buf); f->used = 0; }
F(f_file_text_write_string) { UNUSED; char t[64]; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || !f->write) return; const char *s = SA(argc, argv, 1, t); tf_app(f, s, strlen(s)); }
F(f_file_text_write_real) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || !f->write) return; char b[64]; double v = RA(argc, argv, 1);
  if (v == (double)(long long)v && v < 1e15 && v > -1e15) snprintf(b, sizeof b, "%lld", (long long)v); else snprintf(b, sizeof b, "%.6f", v); tf_app(f, b, strlen(b)); }
F(f_file_text_writeln) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || !f->write) return; tf_app(f, "\r\n", 2); }
F(f_file_text_read_string) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || f->write) { *ret = V_str(""); return; }
  size_t s = f->pos; while (f->pos < f->len && f->buf[f->pos] != '\n' && f->buf[f->pos] != '\r') f->pos++;
  *ret = V_strn(str_new(f->buf + s, (int)(f->pos - s))); }
F(f_file_text_read_real) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || f->write) { *ret = V_real(0); return; }
  while (f->pos < f->len && (f->buf[f->pos] == ' ' || f->buf[f->pos] == '\t')) f->pos++;
  char *e; double v = strtod(f->buf + f->pos, &e); f->pos = (size_t)(e - f->buf); *ret = V_real(v); }
F(f_file_text_readln) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); if (!f || f->write) { *ret = V_str(""); return; }
  size_t s = f->pos; while (f->pos < f->len && f->buf[f->pos] != '\n') f->pos++; size_t e = f->pos; if (f->pos < f->len) f->pos++;
  if (e > s && f->buf[e - 1] == '\r') e--; *ret = V_strn(str_new(f->buf + s, (int)(e - s))); }
F(f_file_text_eof) { UNUSED; TFile *f = tf_get(RA(argc, argv, 0)); *ret = V_real(!f || f->pos >= f->len); }
F(f_file_exists) { UNUSED; char t[64], p[1100]; spath(SA(argc, argv, 0, t), p, sizeof p); *ret = V_real(UT_IS_FILE(p)); }
F(f_file_delete) { UNUSED; char t[64], p[1100]; spath(SA(argc, argv, 0, t), p, sizeof p); *ret = V_real(remove(p) == 0); }
F(f_file_rename) { UNUSED; char t[64], u[64], p[1100], q[1100]; spath(SA(argc, argv, 0, t), p, sizeof p); spath(SA(argc, argv, 1, u), q, sizeof q); *ret = V_real(rename(p, q) == 0); }
/* Steam Cloud: the game only uses it when steam_initialised() is true; we report false. Kept harmless. */
F(f_steam_false) { UNUSED; *ret = V_real(0); }
F(f_unsupported) { UNUSED; static int n; if (n++ < 10) ut_log("unsupported file/buffer/json call (in %s)", vm_last_code); *ret = V_real(-1); }

void fn_files_register(void) {
  reg("ini_open", f_ini_open); reg("ini_open_from_string", f_ini_open_from_string); reg("ini_close", f_ini_close);
  reg("ini_read_real", f_ini_read_real); reg("ini_read_string", f_ini_read_string); reg("ini_write_real", f_ini_write_real);
  reg("ini_write_string", f_ini_write_string); reg("ini_section_exists", f_ini_section_exists);
  reg("file_text_open_read", f_file_text_open_read); reg("file_text_open_write", f_file_text_open_write); reg("file_text_close", f_file_text_close);
  reg("file_text_write_string", f_file_text_write_string); reg("file_text_write_real", f_file_text_write_real); reg("file_text_writeln", f_file_text_writeln);
  reg("file_text_read_string", f_file_text_read_string); reg("file_text_read_real", f_file_text_read_real); reg("file_text_readln", f_file_text_readln);
  reg("file_text_eof", f_file_text_eof); reg("file_exists", f_file_exists); reg("file_delete", f_file_delete); reg("file_rename", f_file_rename);
  reg("steam_file_exists", f_steam_false); reg("steam_file_write_file", f_steam_false); reg("steam_file_delete", f_steam_false);
  const char *uns[] = { "buffer_async_group_begin", "buffer_async_group_end", "buffer_async_group_option", "buffer_create", "buffer_delete",
    "buffer_get_size", "buffer_load_async", "buffer_read", "buffer_save_async", "buffer_write", "json_decode", "json_encode" };
  for (unsigned i = 0; i < sizeof uns / sizeof *uns; i++) reg(uns[i], f_unsupported);
}
