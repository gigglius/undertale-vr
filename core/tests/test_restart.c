// the game ends itself (Escape held), then the host restarts it in the same process: it must boot again cleanly
#include "../src/ut_core.h"
#include <stdio.h>
int main(int argc, char **argv) {
  if (ut_init(argv[1], argv[2])) { printf("init failed: %s\n", ut_halt_message()); return 1; }
  int f;
  for (f = 0; f < 600 && !(ut_status() & UT_ST_ENDED); f++) { ut_set_key(UT_VK_ESCAPE, f >= 200); ut_run_frame(); }
  if (!(ut_status() & UT_ST_ENDED)) { printf("FAIL: game did not end\n"); return 1; }
  printf("ended at frame %d\n", f);
  ut_set_key(UT_VK_ESCAPE, 0); ut_restart();
  int rooms = 0, last = ut_room();
  for (int i = 0; i < 400; i++) { ut_run_frame(); if (ut_room() != last) { rooms++; last = ut_room(); } if (ut_status() & (UT_ST_ENDED | UT_ST_HALTED)) { printf("FAIL: status %d %s\n", ut_status(), ut_halt_message()); return 1; } }
  printf("after restart: room %s, %d room changes, status %d\n", ut_room_name(), rooms, ut_status());
  return rooms >= 1 ? 0 : 1;
}
