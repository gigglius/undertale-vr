// local only: for each room name: go there from a quick save, run, write <out>/<room>.ppm = picture | 3D map (face yellow, rim blue)
#include "../src/ut_internal.h"
#include <stdlib.h>
#include <string.h>
const uint8_t *ut_dbg_wmask(void); const uint8_t *ut_dbg_walk(void);
int main(int argc, char **argv) {
  if (ut_init(argv[1], argv[2])) return 1;
  for (int a = 5; a < argc; a++) {
    if (ut_load_state(argv[3])) { printf("load failed\n"); return 1; }
    char cmd[200], out[4000]; snprintf(cmd, sizeof cmd, "goto %s", argv[a]); ut_console(cmd, out, sizeof out);
    for (int f = 0; f < 90; f++) ut_run_frame();
    if (getenv("PX")) { int pl = find_object("obj_mainchara"); for (int i = 0; i < S.ninst; i++) if (S.inst[i]->alive && S.inst[i]->obj == pl) { S.inst[i]->x = atof(getenv("PX")); S.inst[i]->y = atof(getenv("PY")); }
      for (int f = 0; f < 30; f++) ut_run_frame(); }
    static UtVoxel w[60000]; int n = ut_walls(w, 60000), c[16] = {0}, mh = 0;
    for (int i = 0; i < n; i++) { c[-w[i].group]++; if (w[i].group == -1 && w[i].foot - w[i].y > mh) mh = w[i].foot - w[i].y; }
    printf("  groups: face %d body %d rim/low %d skin %d gate %d side %d bank %d\n", c[1], c[3], c[2], c[4], c[5], c[6], c[7]); printf("%-28s now in %-26s map %d: face px %5d rim runs %5d tallest %d\n", argv[a], ut_room_name(), !!(ut_status() & UT_ST_MAP), c[1] + c[5], c[2], mh);
    static uint8_t img[240][960][3]; memset(img, 0, sizeof img); const uint32_t *F = ut_frame_argb();
    for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) { uint32_t p = F[(y*2)*UT_W + x*2]; img[y][x][0] = p>>16; img[y][x][1] = p>>8; img[y][x][2] = p;
      img[y][x+320][0] = img[y][x][0]/4; img[y][x+320][1] = img[y][x][1]/4; img[y][x+320][2] = img[y][x][2]/4; }
    { const uint8_t *M = ut_dbg_wmask(), *Wk = ut_dbg_walk(); for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) { uint8_t *q = img[y][640+x];
        q[0] = img[y][x][0]/4; q[1] = img[y][x][1]/4; q[2] = img[y][x][2]/4; if (Wk[y*320+x]) q[1] = 110; if (M[y*320+x]) q[0] = 200; } }
    for (int i = 0; i < n; i++) { UtVoxel *v = &w[i]; if (v->group == -1 || v->group == -5) { img[v->y][320+v->x][0] = 255; img[v->y][320+v->x][1] = 220; img[v->y][320+v->x][2] = 0; }
      else if (v->group == -4) for (int k = 0; k < v->a && v->x + k < 320; k++) { uint8_t *q = img[v->y][320+v->x+k]; if (v->foot < 0) { q[0] = 0; q[1] = 200; q[2] = 255; } else { int hh = v->foot * 4; if (hh > 255) hh = 255; q[0] = hh; q[1] = 0; q[2] = 255; } }
      else if (v->group == -2) for (int k = 0; k < v->a && v->x + k < 320; k++) { uint8_t *q = img[v->y][320+v->x+k]; q[0] = 40; q[1] = 60; q[2] = 160; }
      else if (v->group == -6) { uint8_t *q = img[v->y][320+v->x]; q[0] = 255; q[1] = 120; q[2] = 0; } }
    if (getenv("SAVEDIR")) { char sf[300]; snprintf(sf, sizeof sf, "%s/%s.utqs", getenv("SAVEDIR"), argv[a]); ut_save_state(sf, "test"); }
    char fn[300]; snprintf(fn, sizeof fn, "%s/%s.ppm", argv[4], argv[a]); FILE *o = fopen(fn, "wb"); fprintf(o, "P6 960 240 255\n"); fwrite(img, 1, sizeof img, o); fclose(o);
  }
  return 0; }
