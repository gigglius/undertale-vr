#!/bin/bash
# Headless regression tests with the user's own game files (nothing from the game is printed but numbers and names).
# usage: ./run_tests.sh <game_dir>     (game_dir = folder with data.win and the mus_*.ogg files)
set -u
G="${1:?game folder}"; cd "$(dirname "$0")"; ./build_headless.sh || exit 1
LIBS=$(ls src/*.c | grep -v main_headless)
cc -O2 -std=c11 -D_GNU_SOURCE -o /tmp/ut_test_restart tests/test_restart.c $LIBS -lm || exit 1
cc -O2 -std=c11 -D_GNU_SOURCE -o /tmp/ut_check_sounds tests/check_sounds.c $LIBS -lm || exit 1
cc -O2 -std=c11 -D_GNU_SOURCE -o /tmp/ut_check_intro tests/check_intro_text.c $LIBS -lm || exit 1
export UT_FIXED_SEED=12345 UT_EVERY=1000000
pass=0; fail=0
ok() { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }
T=$(mktemp -d)
# 1. new game -> first SAVE point
./ut_headless "$G" "$T/s1" 9000 tests/scripts/newgame_to_first_save.txt > "$T/r1.txt" 2> "$T/l1.txt"
for r in room_introstory room_introimage room_intromenu room_area1 room_area1_2 room_floweybattle room_ruins1; do
  grep -q " $r " "$T/r1.txt" && ok "new game reaches $r" || bad "new game reaches $r"; done
[ -f "$T/s1/file0" ] && [ "$(tr -d '\r' < "$T/s1/file0" | wc -l)" -ge 540 ] && ok "in-game save file0 written ($(tr -d '\r' < "$T/s1/file0" | wc -l) lines)" || bad "in-game save file0"
cmp -s "$T/s1/file0" "$T/s1/file9" && ok "file9 = copy of file0" || bad "file9 = copy of file0"
grep -q '^Name="AA"' "$T/s1/undertale.ini" && grep -q '^\[Flowey\]' "$T/s1/undertale.ini" && ok "undertale.ini has name and Flowey memory" || bad "undertale.ini contents"
[ "$(grep -c '^\[ut\]' "$T/l1.txt")" = 0 ] && ok "no runner warnings in 9000 frames" || bad "runner warnings: $(grep -c '^\[ut\]' "$T/l1.txt")"
# 2. same run again -> identical result (deterministic)
./ut_headless "$G" "$T/s2" 9000 tests/scripts/newgame_to_first_save.txt --ppm-at 8999 "$T/p2.ppm" > "$T/r2.txt" 2>/dev/null
./ut_headless "$G" "$T/s3" 9000 tests/scripts/newgame_to_first_save.txt --ppm-at 8999 "$T/p3.ppm" > /dev/null 2>&1
cmp -s "$T/p2.ppm" "$T/p3.ppm" && cmp -s "$T/s2/file0" "$T/s3/file0" && ok "two identical runs give identical pictures and saves" || bad "determinism"
# 3. continue from the save
cp -r "$T/s1" "$T/s4"; before=$(md5sum "$T/s4/file0" | cut -d' ' -f1)
./ut_headless "$G" "$T/s4" 700 tests/scripts/continue.txt > "$T/r4.txt" 2>/dev/null
grep -q "room 6 room_ruins1" "$T/r4.txt" && ! grep -q "room_area1 " "$T/r4.txt" && ok "Continue loads the save (room_ruins1, no new game)" || bad "continue"
[ "$before" = "$(md5sum "$T/s4/file0" | cut -d' ' -f1)" ] && ok "loading leaves file0 unchanged" || bad "file0 changed by loading"
# 4. the game closes itself, then restarts
/tmp/ut_test_restart "$G" "$T/s5" > "$T/r5.txt" 2>/dev/null && ok "game_end then restart ($(tail -1 "$T/r5.txt"))" || bad "restart: $(cat "$T/r5.txt")"
# 5. quick save at frame 5000 -> quick load in a new process -> same end result as playing straight through
export UT_FINALHASH=1
UT_SAVESTATE=5000:$T/q.utqs ./ut_headless "$G" "$T/qa" 9000 tests/scripts/newgame_to_first_save.txt > "$T/qa.txt" 2>/dev/null
./ut_headless "$G" "$T/qb" 5001 tests/scripts/newgame_to_first_save.txt > /dev/null 2>&1
UT_LOADSTATE=$T/q.utqs ./ut_headless "$G" "$T/qb" 9000 tests/scripts/newgame_to_first_save.txt > "$T/qb.txt" 2>/dev/null
a=$(grep "final picture" "$T/qa.txt"); b=$(grep "final picture" "$T/qb.txt")
[ -n "$a" ] && [ "$a" = "$b" ] && cmp -s "$T/qa/file0" "$T/qb/file0" && ok "quick save + quick load continue exactly ($a)" || bad "quick save/load: '$a' vs '$b'"
# 6. layers: text box found as one window in Flowey's room, the SAVE menu as one centred window
UT_LAYERS=1 UT_EVERY=250 ./ut_headless "$G" "$T/l" 6000 tests/scripts/newgame_to_first_save.txt > "$T/ly.txt" 2>/dev/null
grep -A1 "frame 1500:" "$T/ly.txt" | grep -q "MAP+WIN.*windows 1: \[32,10 578x152\]" && ok "text box = one window panel (578x152)" || bad "text box window"
grep -A1 "frame 6000:" "$T/ly.txt" | grep -q "MAP+WIN.*windows 1: \[108,118 424x174\]" && ok "SAVE menu = one window panel (424x174)" || bad "save menu window"
grep -A1 "frame 2500:" "$T/ly.txt" | grep -q "SCREEN" && ok "battle shows as a screen (not the board)" || bad "battle mode"
# 7a. text is written where the game puts it (intro story line under the picture)
/tmp/ut_check_intro "$G" "$T/it" > "$T/it.txt" 2>/dev/null && ok "$(cat "$T/it.txt")" || bad "intro text position: $(cat "$T/it.txt")"
# 7. sounds
/tmp/ut_check_sounds "$G" > "$T/r6.txt" 2>/dev/null && ok "$(tail -1 "$T/r6.txt")" || bad "sounds: $(tail -1 "$T/r6.txt")"
# 8. speed
echo "INFO  $(grep 'frames run' "$T/r1.txt")"
rm -rf "$T"
echo "passed $pass, failed $fail"; [ $fail = 0 ]
