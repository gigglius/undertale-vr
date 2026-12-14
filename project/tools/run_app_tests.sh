#!/bin/bash
# Builds the extension for Linux and runs the app's headless tests with the user's own game files.
# usage: tools/run_app_tests.sh <godot binary> <Undertale folder (data.win + .ogg)> [godot-cpp folder]
set -u
GODOT="${1:?godot}"; GAME="${2:?game folder}"; GCPP="${3:-}"
cd "$(dirname "$0")/.."
[ -n "$GCPP" ] && ln -sfn "$GCPP" extension/godot-cpp
(cd extension && scons platform=linux target=template_debug -j2 > /tmp/ut_ext_build.log 2>&1) || { echo "extension build failed"; tail /tmp/ut_ext_build.log; exit 1; }
BASE=$(mktemp -d); mkdir -p "$BASE/game"
for f in "$GAME"/data.win "$GAME"/*.ogg; do ln -s "$f" "$BASE/game/"; done
"$GODOT" --headless --import > /dev/null 2>&1
fail=0
for t in test_gamepad test_main test_board test_threaded; do
  args=(--base="$BASE"); [ "$t" != test_threaded ] && args+=(--nothread)
  out=$(timeout 900 "$GODOT" --headless --script tools/$t.gd -- "${args[@]}" 2>&1)
  echo "$out" | grep -E "^ok|^FAIL|^     |test:"
  echo "$out" | grep -q "test: 0 failed" || fail=1
done
rm -rf "$BASE"
[ $fail = 0 ] && echo "ALL APP TESTS PASSED" || echo "SOME APP TESTS FAILED"
exit $fail
