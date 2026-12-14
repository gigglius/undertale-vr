// the intro story's text must be written under the picture (a few seconds in), not piled in the top-left corner
// (build U-4: application_surface was -1, so the writers' display_scale was negative and every letter went to 0,0)
#include "../src/ut_core.h"
#include <stdio.h>
int main(int argc, char **argv) {
  if (ut_init(argv[1], argv[2])) return 1;
  for (int f = 0; f < 241; f++) ut_run_frame();
  const uint32_t *W = ut_layer_argb(UT_PL_WIN); int under = 0, corner = 0;
  for (int y = 300; y < 380; y++) for (int x = 100; x < 560; x++) under += (W[y * UT_W + x] >> 24) && (W[y * UT_W + x] & 0xFFFFFF);
  for (int y = 0; y < 60; y++) for (int x = 0; x < 60; x++) corner += (W[y * UT_W + x] >> 24) != 0;
  printf("intro text under the picture %d pixels, in the top-left corner %d\n", under, corner);
  return under > 300 && corner == 0 ? 0 : 1;
}
