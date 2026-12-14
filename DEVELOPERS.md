# Undertale VR - for developers

How the project is built. Players: see README.md.

## What's here
- `core/` — **ut_core**, our GameMaker Studio 1.4 (bytecode 16) runner in plain C, no OS code:
  - `ut_data.c` reads data.win (all chunks; variable/function references resolved; instructions decoded per code block)
  - `ut_vm.c` the bytecode interpreter (stack machine, `with`, arrays incl. copy-on-write, scripts, built-ins)
  - `ut_game.c` instances, events with parent inheritance, rooms incl. persistent ones, motion, paths, collisions,
    outside-room / boundary events, keyboard events, the frame loop, the public API
  - `ut_builtins.c` built-in variables and functions (instances, collision, maths, strings, ds_map, rooms, keyboard, draw)
  - `ut_files.c` the game's save files (ini + text files) inside the save folder
  - `ut_audio.c` sound bookkeeping (what plays, position, gain, pitch, length from the user's files) — no output yet
  - `ut_draw.c` software renderer (views, backgrounds, tiles, depth order, sprites, fonts, primitives, surfaces)
  - `ut_png.c` own PNG / inflate for the texture pages
  - `main_headless.c` + `run_tests.sh` + `tests/` headless tests with scripted keys
  - `tools/` Python inspection tools (run `tools/inspect.py data.win` first; they print numbers / code names only)

- `project/` — the Quest app (Godot 4.6.3, from EarthBound AR 1.9) + `extension/` (UndertaleHost, C++)
- `installer/` — the Windows installer (locate your Undertale folder, install / update, copy saves)
- `.github/workflows/build-apk.yml` — builds UndertaleAR.apk and Undertale-AR-Installer.exe into a GitHub release

### Building your own version
Fork the repo, change what you like, and let the workflow build it (Actions tab). Your APK is signed with a key made just
for that build: it installs fine, but not over the official app (uninstall that first, or change the package name
`com.undertale.ar` in project/export_presets.cfg so both can sit side by side). The official builds are signed with the
owner's key, kept in the repository secrets ANDROID_KEYSTORE_BASE64 / ANDROID_KEYSTORE_ALIAS / ANDROID_KEYSTORE_PASSWORD.
Undertale itself is never in this repo: every player needs their own copy of the game (the installer copies the files
from it).

## Build and test (Linux)
    cd core && ./build_headless.sh
    ./run_tests.sh /path/to/Undertale     # folder with data.win and mus_*.ogg
    project/tools/run_app_tests.sh <godot 4.6.3> /path/to/Undertale <godot-cpp folder>
    python3 installer/test_installer.py /path/to/Undertale
    # real rendering, numbers only (needs xvfb + mesa):
    xvfb-run -a -s "-screen 0 1280x720x24" <godot> --rendering-driver opengl3 --script project/tools/test_render.gd -- --base=<folder with game/> --nothread

## Console (touchpad): cheats - only when Allow Cheats is ON (Save / Load window)
- `god` - can't take damage (type again to turn it off)
- `encounters on` / `encounters off` - random battles on / off
- `checkpoint <number>` - go to that save point (1-32, story order), `checkpoint next` / `checkpoint pre`, `checkpoint` lists them
- `help` - this list

## Finding problems on the headset
Open the console (touchpad) and type:
- `snapshot` - a full report of what is on screen (numbers and coarse character maps, never the game's pictures) saved
  to `UndertaleAR/reports/` on the headset, next to `console_log.txt` (everything the console printed). Copy them with
  the installer's "Copy reports from Quest" (or over USB) and send the snapshot file.

## Build 6
Flat game: characters / objects pop out, plus two doors (room_area1 gate, room_ruins2 door). PC test version
(`UndertaleAR_PC_Test.zip` in each release, see PC_TEST_README.txt) with a level editor (F2). Cheats: ghost, god,
encounters, checkpoint.

## 3D walls (Build 5 - now OFF by default; console "autowalls on" brings them back)
Automatic, from the game's own data (collision blockers, doors, the room's picture) - no room is modelled by hand.
General rules for the whole game, plus area rules set area by area (`room_area()` in core/src/ut_draw.c; the Ruins so far).
Settings: "3D walls" ON/OFF, "Wall height".

## API (core/src/ut_core.h)
`ut_init(game_dir, save_dir)`, `ut_preload()`, `ut_set_key(vk, down)`, `ut_run_frame()` (30 per second),
`ut_frame_argb()` (640x480), `ut_status()` (UT_ST_ENDED when the game closes itself), `ut_restart()`.
