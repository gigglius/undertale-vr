"""Tests the installer's logic with a fake adb (no headset needed). Run: python3 -I test_installer.py <Undertale folder>"""
import json, os, sys, tempfile, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ut_ar_installer as I

# a fake adb that keeps a pretend headset file system (name -> size) in a json file
FAKE = r'''#!/usr/bin/env python3
import sys, os, json
log = os.environ["FAKE_ADB_LOG"]; fs_path = os.environ["FAKE_FS"]; mode = os.environ.get("FAKE_ADB_MODE", "ok")
fs = json.load(open(fs_path)) if os.path.exists(fs_path) else {}
args = sys.argv[1:]
if args[:1] == ["-s"]: args = args[2:]
open(log, "a").write(" ".join(args) + "\n")
if args[:1] == ["devices"]:
    print("List of devices attached")
    if mode == "none": pass
    elif mode == "unauth": print("2G0YC123 unauthorized usb:1-1")
    else: print("2G0YC123 device usb:1-1 product:eureka model:Quest_3")
elif args[:1] == ["install"]:
    if mode == "sig": print("Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE: signatures do not match]"); sys.exit(1)
    print("Performing Streamed Install\nSuccess")
elif args[:1] == ["push"]:
    if mode == "pushfail" and args[2].startswith("/sdcard/UndertaleAR/"): print("adb: error: failed"); sys.exit(1)
    fs[args[2] + os.path.basename(args[1])] = os.path.getsize(args[1]); json.dump(fs, open(fs_path, "w")); print("1 file pushed")
elif args[:3] == ["shell", "ls", "-l"]:
    d = args[3].rstrip("/") + "/"
    for k, v in fs.items():
        if k.startswith(d) and "/" not in k[len(d):]: print("-rw-rw---- 1 u0_a1 media_rw %d 2026-12-04 18:00 %s" % (v, k[len(d):]))
elif args[:1] == ["pull"]:
    os.makedirs(args[2], exist_ok=True); open(os.path.join(args[2], "file0"), "w").write("x"); print("pulled")
'''

fails = 0
def check(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    fails += 0 if ok else 1

game = sys.argv[1]
tmp = tempfile.mkdtemp()
fake = os.path.join(tmp, "adb"); open(fake, "w").write(FAKE); os.chmod(fake, 0o755)
logf = os.path.join(tmp, "adb.log"); os.environ["FAKE_ADB_LOG"] = logf
os.environ["FAKE_FS"] = os.path.join(tmp, "fs.json")
apk = os.path.join(tmp, "UndertaleAR.apk"); open(apk, "wb").write(b"PK")

def run(fn, mode="ok"):
    os.environ["FAKE_ADB_MODE"] = mode
    if os.path.exists(logf): os.remove(logf)
    lines = []
    ok = fn(I.Adb(fake, lines.append), lines.append)
    cmds = open(logf).read().splitlines() if os.path.exists(logf) else []
    return ok, lines, cmds

# the game folder check
ok, msg = I.check_game(game)
check(ok and "1.08" in msg, "the real Undertale folder is accepted (%s)" % msg.splitlines()[0])
empty = os.path.join(tmp, "empty"); os.makedirs(empty)
check(not I.check_game(empty)[0], "a folder without data.win is refused")
fakewin = os.path.join(tmp, "fake"); os.makedirs(fakewin); open(os.path.join(fakewin, "data.win"), "wb").write(b"\0" * 4096)
check(not I.check_game(fakewin)[0], "a data.win that is not a GameMaker file is refused")
check(not I.check_game("")[0], "no folder chosen = clear message")
n_files = len(I.game_files(game))

# install
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l))
pushes = [c for c in cmds if c.startswith("push")]
check(ok, "install succeeds with a connected headset")
check(any(c.startswith("install -r -d") for c in cmds), "the app is installed with adb install -r -d (update, keep data)")
check(any("appops set com.undertale.ar MANAGE_EXTERNAL_STORAGE allow" in c for c in cmds), "file access is granted to com.undertale.ar")
check(len(pushes) == n_files and all(c.endswith("/sdcard/UndertaleAR/game/") for c in pushes), "data.win + all %d music files go to UndertaleAR/game/" % (n_files - 1))
check(any(c.startswith("shell mkdir -p /sdcard/UndertaleAR/saves") for c in cmds), "folders game / saves / states are created")
check(cmds.index(next(c for c in cmds if c.startswith("install"))) < cmds.index(pushes[0]), "app first, then the game files")
check(any("am start" in c for c in cmds), "the app is launched at the end")
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l))
check(ok and not any(c.startswith("push") for c in cmds), "an update with unchanged files copies nothing again")
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, fakewin, l))
check(not ok and not cmds, "a wrong folder stops before anything touches the headset")
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l), "none")
check(not ok and any("No headset found" in x for x in lines), "no headset = explains Developer Mode and the cable")
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l), "unauth")
check(not ok and any("Allow" in x for x in lines), "headset not allowed yet = tells you to tap Allow")
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l), "sig")
check(not ok and any("different signature" in x for x in lines) and not any(c.startswith("push") for c in cmds), "signature conflict = explained, nothing else done")
os.remove(os.environ["FAKE_FS"])
ok, lines, cmds = run(lambda a, l: I.install_all(a, apk, game, l), "pushfail")
check(ok and any("/Android/data/com.undertale.ar/files/UndertaleAR/game/" in c for c in cmds if c.startswith("push")),
      "if shared storage refuses, the app's own folder gets the game files")

# PC progress -> headset, backup
pcs = os.path.join(tmp, "UNDERTALE"); os.makedirs(pcs)
for f in ("file0", "file9", "undertale.ini", "config.ini", "notes.txt"): open(os.path.join(pcs, f), "w").write("x")
ok, lines, cmds = run(lambda a, l: I.copy_pc_saves_to_quest(a, pcs, l))
pushed = [c for c in cmds if c.startswith("push")]
check(ok and len(pushed) == 8 and not any("notes.txt" in c for c in pushed) and all(c.endswith("/saves/") for c in pushed),
      "PC progress (file0, file9, undertale.ini, config.ini) goes to saves/ (other files skipped)")
check(any("REPLACE" in x for x in lines), "copying PC progress warns that it replaces the headset's saves")
dest = os.path.join(tmp, "backup")
ok, lines, cmds = run(lambda a, l: I.backup_saves(a, dest, l))
check(ok and os.path.isfile(os.path.join(dest, "shared", "saves", "file0")), "Back up Quest saves pulls saves/ and states/ to the PC")
dest2 = os.path.join(tmp, "reports")
ok, lines, cmds = run(lambda a, l: I.copy_reports(a, dest2, l))
check(ok and any(c.startswith("pull /sdcard/UndertaleAR/reports/.") for c in cmds), "Copy reports from Quest pulls UndertaleAR/reports")
shutil.rmtree(tmp)
print("INSTALLER TEST %s (%d failed)" % ("PASSED" if fails == 0 else "FAILED", fails))
sys.exit(1 if fails else 0)
