// times decoding every texture page of data.win (the one-time cost behind the first-use spikes)
#include "../src/ut_internal.h"
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
  if (ut_init(argv[1], "/tmp/benchsav")) return 1;
  double t0 = now(), worst = 0; long px = 0;
  for (int i = 0; i < D.ntex; i++) { double a = now(); int w, h; if (!D.texrgba[i] && D.texpng[i]) tex_rgba(i, &w, &h); double b = now(); if (b - a > worst) worst = b - a; px += (long)D.texw[i] * D.texh[i]; }
  printf("pages %d  pixels %.1f M  total %.0f ms  worst page %.0f ms  RGBA memory %.0f MB\n", D.ntex, px / 1e6, (now() - t0) * 1000, worst * 1000, px * 4 / 1048576.0);
  return 0;
}
