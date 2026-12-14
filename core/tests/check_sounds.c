// every sound of the game must have a length measured from the user's files (no fallback)
#include "../src/ut_internal.h"
int main(int argc, char **argv) {
  if (ut_init(argv[1], "/tmp/chk_sav")) return 1;
  int bad = 0; double total = 0;
  for (int i = 0; i < D.nsnd; i++) { total += D.snd[i].length; if (D.snd[i].length <= 0 || D.snd[i].length == 1.0) { bad++; printf("no length: %s\n", D.snd[i].name); } }
  printf("sounds %d  without measured length %d  total length %.0f s\n", D.nsnd, bad, total);
  return bad != 0;
}
