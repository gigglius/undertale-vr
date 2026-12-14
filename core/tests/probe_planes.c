// numbers about the planes at a frame: per plane, pixels by colour class inside each window box (no pictures leave)
#include "../src/ut_internal.h"
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
  int at = atoi(argv[3]); FILE *sf = fopen(argv[4], "r"); int ev[4096][3], ne = 0; char k[32], m[16]; int fr;
  while (sf && fscanf(sf, "%d %31s %15s", &fr, k, m) == 3) { ev[ne][0] = fr; ev[ne][1] = !strcmp(k,"z")?'Z':!strcmp(k,"up")?38:!strcmp(k,"down")?40:!strcmp(k,"left")?37:!strcmp(k,"right")?39:!strcmp(k,"x")?'X':0; ev[ne][2] = !strcmp(m,"down")?1:!strcmp(m,"up")?0:2; ne++; }
  if (ut_init(argv[1], argv[2])) return 1;
  if (getenv("PRELOAD")) ut_preload();
  int taps[256] = {0};
  for (int f = 0; f <= at; f++) {
    for (int i = 0; i < 256; i++) if (taps[i] && --taps[i] == 0) ut_set_key(i, 0);
    for (int e = 0; e < ne; e++) if (ev[e][0] == f) { if (ev[e][2] == 2) { ut_set_key(ev[e][1], 1); taps[ev[e][1]] = 2; } else ut_set_key(ev[e][1], ev[e][2]); }
    ut_run_frame();
    if (getenv("WALLS") && f % 50 == 0) { static UtVoxel wv[40000]; int n = ut_walls(wv, 40000); int maxh = 0; for (int i = 0; i < n; i++) if (wv[i].foot - wv[i].y > maxh) maxh = wv[i].foot - wv[i].y;
      printf("frame %d room %s: wall blocks %d, tallest %d game px\n", f, ut_room_name(), n, maxh); }
    if (getenv("SCAN")) { extern int fig_leftover, fig_noowner; int st = ut_status(); float fd[4]; ut_fade(fd); if (getenv("FADES") && fd[3] > 0) printf("frame %d fade %.2f %.2f %.2f strength %.2f\n", f, fd[0], fd[1], fd[2], fd[3]);
      if ((st & UT_ST_MAP) && (fig_leftover || fig_noowner)) printf("frame %d room %s: flat figure pixels %d (no owner %d)\n", f, ut_room_name(), fig_leftover, fig_noowner); }
  }
  if (getenv("SNAP")) { static char o[200000]; ut_console("snapshot", o, sizeof o); fputs(o, stdout); return 0; }
  int bx[64]; int nb = ut_window_boxes(bx, 16);
  printf("room %s, %d windows\n", ut_room_name(), nb);
  const char *pn[] = { "floor", "fig", "top", "win", "back" };
  for (int b = 0; b < nb; b++) {
    printf("box %d: %d,%d %dx%d\n", b, bx[b*4], bx[b*4+1], bx[b*4+2], bx[b*4+3]);
    for (int p = 0; p < UT_PL_COUNT; p++) { const uint32_t *P = ut_layer_argb(p); int white = 0, black = 0, other = 0, clear = 0;
      for (int y = bx[b*4+1]; y < bx[b*4+1] + bx[b*4+3]; y++) for (int x = bx[b*4]; x < bx[b*4] + bx[b*4+2]; x++) { uint32_t c = P[y * UT_W + x];
        if (!(c >> 24)) clear++; else if ((c & 0xFFFFFF) == 0xFFFFFF) white++; else if ((c & 0xFFFFFF) == 0) black++; else other++; }
      printf("   plane %-5s white %6d black %6d other %6d clear %6d\n", pn[p], white, black, other, clear); }
    const uint32_t *F = ut_frame_argb(); int white = 0; for (int y = bx[b*4+1]; y < bx[b*4+1] + bx[b*4+3]; y++) for (int x = bx[b*4]; x < bx[b*4] + bx[b*4+2]; x++) white += (F[y*UT_W+x] & 0xFFFFFF) == 0xFFFFFF;
    printf("   normal picture white %d\n", white);
    /* inside the border only, and the app's 320x240 copy (every 2nd pixel) */
    const uint32_t *Wp = ut_layer_argb(UT_PL_WIN); int in = 0, in2 = 0, nonblack = 0;
    for (int y = bx[b*4+1] + 14; y < bx[b*4+1] + bx[b*4+3] - 14; y++) for (int x = bx[b*4] + 14; x < bx[b*4] + bx[b*4+2] - 14; x++) {
      uint32_t c = Wp[y * UT_W + x]; if ((c >> 24) && (c & 0xFFFFFF)) { in++; if (!(x & 1) && !(y & 1)) in2++; } }
    const uint32_t *Fr = ut_frame_argb();
    for (int y = bx[b*4+1] + 14; y < bx[b*4+1] + bx[b*4+3] - 14; y++) for (int x = bx[b*4] + 14; x < bx[b*4] + bx[b*4+2] - 14; x++) nonblack += (Fr[y*UT_W+x] & 0xFFFFFF) != 0;
    printf("   inside the border: window plane lit %d, app copy lit %d, normal picture lit %d\n", in, in2, nonblack);
  }
  return 0;
}
