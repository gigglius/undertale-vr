// main_headless.c - runs the user's Undertale with no window: scripted keys, room log, frame checksums, timing.
// usage: ut_headless <game_dir> <save_dir> <frames> [script] [--ppm-at N file]  (pictures stay on this machine)
// script lines: "<frame> <key> <down|up|tap>" ; keys: z x c enter shift ctrl esc up down left right
#include "ut_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int keycode(const char *k) {
  if (!strcmp(k, "z")) return 'Z'; if (!strcmp(k, "x")) return 'X'; if (!strcmp(k, "c")) return 'C';
  if (!strcmp(k, "enter")) return 13; if (!strcmp(k, "shift")) return 16; if (!strcmp(k, "ctrl")) return 17; if (!strcmp(k, "esc")) return 27;
  if (!strcmp(k, "up")) return 38; if (!strcmp(k, "down")) return 40; if (!strcmp(k, "left")) return 37; if (!strcmp(k, "right")) return 39;
  if (strlen(k) == 1) return k[0] >= 'a' && k[0] <= 'z' ? k[0] - 32 : k[0];
  return atoi(k);
}
typedef struct { int f, k, m; } Ev;
static uint32_t fnv(const uint32_t *p, int n) { uint32_t h = 2166136261u; for (int i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; } return h; }

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: %s game_dir save_dir frames [script] [--ppm-at N file]\n", argv[0]); return 2; }
  int frames = atoi(argv[3]); int every = getenv("UT_EVERY") ? atoi(getenv("UT_EVERY")) : 300; Ev ev[4096]; int nev = 0; int ppm_at = -1; const char *ppm = NULL;
  for (int a = 4; a < argc; a++) {
    if (!strcmp(argv[a], "--ppm-at") && a + 2 < argc) { ppm_at = atoi(argv[a + 1]); ppm = argv[a + 2]; a += 2; continue; }
    FILE *f = fopen(argv[a], "r"); if (!f) { perror(argv[a]); return 2; }
    char k[32], m[16]; int fr; while (nev < 4096 && fscanf(f, "%d %31s %15s", &fr, k, m) == 3) { ev[nev].f = fr; ev[nev].k = keycode(k); ev[nev].m = !strcmp(m, "down") ? 1 : !strcmp(m, "up") ? 0 : 2; nev++; }
    fclose(f);
  }
  double t0 = now();
  int rc = ut_init(argv[1], argv[2]);
  if (getenv("UT_PRELOAD")) ut_preload();
  double t1 = now();
  printf("init rc=%d %.1f ms  room=%d %s\n", rc, (t1 - t0) * 1000, ut_room(), ut_room_name());
  if (rc) { printf("halt: %s\n", ut_halt_message()); return 1; }
  int start = 0;
  if (getenv("UT_LOADSTATE")) { int rc = ut_load_state(getenv("UT_LOADSTATE")); printf("load state rc=%d (%s) frame %d room %s\n", rc, ut_state_error(rc), ut_frame_count(), ut_room_name()); if (rc) return 1; start = ut_frame_count(); }
  int save_at = -1; const char *save_path = NULL; if (getenv("UT_SAVESTATE")) { save_at = atoi(getenv("UT_SAVESTATE")); save_path = strchr(getenv("UT_SAVESTATE"), ':') + 1; }
  int last_room = ut_room(); double worst = 0, total = 0; int worst_f = 0; int taps[256] = { 0 };
  for (int f = start; f < frames; f++) {
    if (f == save_at) { int rc = ut_save_state(save_path, "test"); printf("save state at frame %d rc=%d\n", f, rc); }
    for (int k = 0; k < 256; k++) if (taps[k] && --taps[k] == 0) ut_set_key(k, 0);
    for (int e = 0; e < nev; e++) if (ev[e].f == f) { if (ev[e].m == 2) { ut_set_key(ev[e].k, 1); taps[ev[e].k] = 2; } else ut_set_key(ev[e].k, ev[e].m); }
    double a = now(); ut_run_frame(); double b = now(); double ms = (b - a) * 1000; total += ms; if (ms > worst) { worst = ms; worst_f = f; }
    if (ut_room() != last_room) { last_room = ut_room(); printf("frame %d: room %d %s (instances %d)\n", f, ut_room(), ut_room_name(), ut_instance_count()); }
    if (f % every == every - 1) { char snd[256]; ut_audio_playing(snd, sizeof snd); { int lit=0; const uint32_t*q=ut_frame_argb(); for(int i=0;i<UT_W*UT_H;i++) lit+=(q[i]&0xFFFFFF)!=0; printf("frame %d: lit %5.1f%%  picture %08x  room %s  instances %d  sounds [%s]\n", f + 1, lit*100.0/(UT_W*UT_H), fnv(ut_frame_argb(), UT_W * UT_H), ut_room_name(), ut_instance_count(), snd); } }
    if (getenv("UT_LAYERS") && (f % every == every - 1)) {
      int st = ut_status(); int bx[64]; int nb = ut_window_boxes(bx, 16); static UtVoxel vx[80000]; int nv = ut_voxels(vx, 80000);
      int groups = 0; for (int i = 0; i < nv; i++) if (vx[i].group + 1 > groups) groups = vx[i].group + 1;
      int cnt[UT_PL_COUNT]; for (int p = 0; p < UT_PL_COUNT; p++) { const uint32_t *q = ut_layer_argb(p); cnt[p] = 0; for (int i = 0; i < UT_W * UT_H; i++) cnt[p] += (q[i] >> 24) != 0; }
      printf("  %s%s%s planes back %3.0f%% floor %5.1f%% fig %5.1f%% top %5.1f%% win %5.1f%%  figures %d (voxels %d)  windows %d:", st & UT_ST_MAP ? "MAP" : "SCREEN", st & UT_ST_BATTLE ? "+BATTLE" : "", st & UT_ST_WINDOW ? "+WIN" : "",
        cnt[4] * 100.0 / (UT_W * UT_H), cnt[0] * 100.0 / (UT_W * UT_H), cnt[1] * 100.0 / (UT_W * UT_H), cnt[2] * 100.0 / (UT_W * UT_H), cnt[3] * 100.0 / (UT_W * UT_H), groups, nv, nb);
      for (int b = 0; b < nb; b++) printf(" [%d,%d %dx%d]", bx[b * 4], bx[b * 4 + 1], bx[b * 4 + 2], bx[b * 4 + 3]); printf("\n"); }
    if (getenv("UT_DUMP") && (f % every == every - 1)) { static char b[65536]; ut_debug_vars(getenv("UT_DUMP"), b, sizeof b); printf("  %s: %s\n", getenv("UT_DUMP"), b); }
    if (getenv("UT_COLL") && (f % every == every - 1)) { static char b[8192]; ut_debug_coll("obj_mainchara", getenv("UT_COLL"), b, sizeof b); printf("  coll: %s\n", b); }
    if (getenv("UT_LIST") && f == atoi(getenv("UT_LIST"))) { static char b[65536]; ut_debug_list(b, sizeof b); printf("%s", b); }
    if (f == ppm_at && ppm) { FILE *o = fopen(ppm, "wb"); fprintf(o, "P6\n%d %d\n255\n", UT_W, UT_H); const uint32_t *p = ut_frame_argb();
      for (int i = 0; i < UT_W * UT_H; i++) { unsigned char c[3] = { (p[i] >> 16) & 255, (p[i] >> 8) & 255, p[i] & 255 }; fwrite(c, 1, 3, o); } fclose(o); }
    if (ut_status() & (UT_ST_ENDED | UT_ST_HALTED)) { printf("frame %d: status %d %s\n", f, ut_status(), ut_halt_message()); break; }
  }
  if (getenv("UT_FINALHASH")) printf("final picture %08x frame %d room %s\n", fnv(ut_frame_argb(), UT_W * UT_H), ut_frame_count(), ut_room_name());
  printf("frames run %d  avg %.3f ms  worst %.3f ms (frame %d)\n", ut_frame_count(), total / (ut_frame_count() ? ut_frame_count() : 1), worst, worst_f);
  printf("missing built-ins: %s\n", ut_unknown_functions());
  ut_shutdown();
  return 0;
}
