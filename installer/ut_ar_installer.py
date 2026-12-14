"""
Undertale AR Installer for Meta Quest (Windows). Based on EarthBound AR's installer.

Plug the Quest in over USB, run this program, then:
  1. "Locate your Undertale folder": pick the game's folder on this PC (Steam: ...\\steamapps\\common\\Undertale);
     data.win and the music are checked before anything is copied,
  2. "Install / Update on Quest": installs (or updates) the app and copies data.win and the .ogg music onto the headset
     (files already there and unchanged are skipped, so updates are quick),
  3. optional: copy your PC progress (%LOCALAPPDATA%\\UNDERTALE) to the headset, or back up the headset's saves.

The game's files only go from your PC to your headset; they are never put into the app or anywhere else.
It uses Google's adb tool, which is bundled inside this EXE.
"""
import hashlib
import os
import queue
import subprocess
import sys
import threading
import traceback

PACKAGE = "com.undertale.ar"
ACTIVITY = "com.godot.game.GodotApp"
FOLDER = "UndertaleAR"
REMOTE_BASES = [
    "/sdcard/%s" % FOLDER,                                  # shared storage (the app uses it first; access granted below)
    "/sdcard/Android/data/%s/files/%s" % (PACKAGE, FOLDER),  # the app's own folder (fallback)
]
SUBDIRS = ("game", "saves", "states")
APK_NAME = "UndertaleAR.apk"
APP_TITLE = "Undertale AR Installer"
KNOWN_MD5 = {"5903fc5cb042a728d4ad8ee9e949c6eb": "1.08 (Steam)"}   # the version our runner was tested with
GAME_SAVE_NAMES = ("file0", "file1", "file2", "file8", "file9", "undertale.ini", "config.ini",
                   "system_information_962", "system_information_963")

NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def resource_path(rel):
    base = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
    return os.path.join(base, rel)


def find_adb():
    override = os.environ.get("UTAR_ADB")
    if override:
        return override
    for cand in (resource_path(os.path.join("adb", "adb.exe")), resource_path(os.path.join("adb", "adb"))):
        if os.path.isfile(cand):
            return cand
    return "adb"


def find_apk():
    override = os.environ.get("UTAR_APK")
    if override:
        return override
    for cand in (resource_path(APK_NAME), os.path.join(os.path.dirname(os.path.abspath(sys.argv[0])), APK_NAME)):
        if os.path.isfile(cand):
            return cand
    return ""


def default_game_folder():
    for p in (r"C:\Program Files (x86)\Steam\steamapps\common\Undertale", r"C:\Program Files\Steam\steamapps\common\Undertale",
              r"D:\SteamLibrary\steamapps\common\Undertale"):
        if os.path.isfile(os.path.join(p, "data.win")):
            return p
    return ""


def default_pc_saves():
    la = os.environ.get("LOCALAPPDATA", "")
    p = os.path.join(la, "UNDERTALE") if la else ""
    return p if p and os.path.isdir(p) else ""


def game_files(folder):
    """data.win + every .ogg next to it + credits.txt (the end credits' names, 7.6) - what the app needs."""
    files = [os.path.join(folder, "data.win")]
    files += [os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.lower().endswith(".ogg")]
    if os.path.isfile(os.path.join(folder, "credits.txt")):
        files.append(os.path.join(folder, "credits.txt"))
    return files


def check_game(folder):
    """(ok, message). The folder must hold Undertale's data.win (GameMaker FORM file, bytecode 16) and its music."""
    if not folder:
        return False, "No folder chosen yet - click \"Locate your Undertale folder\"."
    dw = os.path.join(folder, "data.win")
    if not os.path.isfile(dw):
        return False, "There is no data.win in that folder. Pick the folder where UNDERTALE.exe is (Steam: steamapps\\common\\Undertale)."
    with open(dw, "rb") as f:
        head = f.read(32)
    if head[:4] != b"FORM" or head[8:12] != b"GEN8":
        return False, "That data.win is not a GameMaker game file."
    if head[17] != 16:
        return False, "That data.win is made for a different GameMaker version (bytecode %d); the app reads 16 (Undertale 1.08)." % head[17]
    md5 = hashlib.md5()
    with open(dw, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            md5.update(chunk)
    ver = KNOWN_MD5.get(md5.hexdigest())
    oggs = [f for f in os.listdir(folder) if f.lower().endswith(".ogg")]
    msg = "Undertale found: data.win %s, %d music files." % ("= version " + ver if ver else "(a version the app was not tested with - it may still work)", len(oggs))
    if len(oggs) < 150:
        msg += "\nWarning: only %d .ogg files - some music may be missing (Steam: Verify integrity of game files)." % len(oggs)
    return True, msg


class Adb:
    def __init__(self, exe, log):
        self.exe = exe
        self.log = log
        self.serial = None

    def run(self, *args, check=False, timeout=1800):
        cmd = [self.exe]
        if self.serial and args and args[0] not in ("devices", "start-server"):
            cmd += ["-s", self.serial]
        cmd += list(args)
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout,
                              creationflags=NO_WINDOW, errors="replace")
        out = (proc.stdout or "") + (proc.stderr or "")
        if check and proc.returncode != 0:
            raise RuntimeError("adb %s failed:\n%s" % (" ".join(args), out.strip()))
        return proc.returncode, out.strip()

    def start(self):
        self.run("start-server")

    def devices(self):
        _, out = self.run("devices", "-l")
        found = []
        for line in out.splitlines()[1:]:
            line = line.strip()
            if not line or line.startswith("*"):
                continue
            parts = line.split()
            if len(parts) >= 2:
                found.append((parts[0], parts[1], " ".join(parts[2:])))
        return found

    def pick_device(self):
        devs = self.devices()
        if not devs:
            return False, ("No headset found.\n"
                           "  - Connect the Quest with the USB cable.\n"
                           "  - Turn Developer Mode on (Meta Horizon phone app > Devices > Developer Mode).\n"
                           "  - Put the headset on and allow USB access when asked.")
        ready = [d for d in devs if d[1] == "device"]
        if ready:
            self.serial = ready[0][0]
            return True, "Headset connected (%s)." % ready[0][0]
        if any(d[1] == "unauthorized" for d in devs):
            return False, ("The headset is connected but has not allowed this PC yet.\n"
                           "Put the headset on and tap \"Allow\" (tick \"Always allow from this computer\"), then try again.")
        return False, "Headset state: %s. Reconnect the cable and try again." % devs[0][1]


def connect(adb, log):
    adb.start()
    ok, msg = adb.pick_device()
    log(msg)
    return ok


def prepare_folders(adb):
    for base in REMOTE_BASES:
        for sub in SUBDIRS:
            adb.run("shell", "mkdir", "-p", "%s/%s" % (base, sub))


def remote_sizes(adb, remote_dir):
    """{file name: size} of the files in a headset folder (empty if none)."""
    code, out = adb.run("shell", "ls", "-l", remote_dir)
    sizes = {}
    if code != 0:
        return sizes
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[0].startswith("-"):
            try:
                sizes[parts[-1]] = int(parts[4])
            except ValueError:
                pass
    return sizes


def copy_game(adb, folder, log):
    """data.win + music into game/ of the first headset folder that accepts them. Unchanged files are skipped."""
    files = game_files(folder)
    for base in REMOTE_BASES:
        remote = "%s/game" % base
        have = remote_sizes(adb, remote)
        todo = [f for f in files if have.get(os.path.basename(f)) != os.path.getsize(f)]
        log("Copying the game files to the headset (%d of %d need copying)..." % (len(todo), len(files)))
        bad = ""
        for i, f in enumerate(todo):
            code, out = adb.run("push", f, remote + "/")
            if code != 0:
                bad = out
                break
            if i % 25 == 0 or f.endswith("data.win"):
                log("  %d/%d  %s" % (i + 1, len(todo), os.path.basename(f)))
        if not bad:
            log("Game files are on the headset (%s)." % remote)
            return True
        log("That headset folder refused the files (%s) - trying the app's own folder..." % bad.strip()[:120])
    log("Copying the game files FAILED.")
    return False


def install_all(adb, apk, folder, log, do_launch=True):
    """The full install sequence: app + the game's files. Returns True on success."""
    ok, msg = check_game(folder)
    log(msg)
    if not ok:
        return False
    if not connect(adb, log):
        return False
    if apk:
        log("Installing the app (this can take a minute)...")
        code, out = adb.run("install", "-r", "-d", apk)
        if code != 0 or "Success" not in out:
            if "INSTALL_FAILED_UPDATE_INCOMPATIBLE" in out or "signatures do not match" in out:
                log("An older copy with a different signature is installed.\n"
                    "Back up your saves first (button below), uninstall Undertale AR on the headset, then run this again.")
            else:
                log("Install failed:\n" + out)
            return False
        log("App installed.")
    else:
        log("No app file (%s) found next to the installer - skipping the app install." % APK_NAME)
    log("Allowing the app to use its folder...")
    for perm in ("android.permission.READ_EXTERNAL_STORAGE", "android.permission.WRITE_EXTERNAL_STORAGE"):
        adb.run("shell", "pm", "grant", PACKAGE, perm)
    adb.run("shell", "appops", "set", PACKAGE, "MANAGE_EXTERNAL_STORAGE", "allow")
    adb.run("shell", "pm", "grant", PACKAGE, "com.oculus.permission.HAND_TRACKING")
    log("Preparing folders on the headset...")
    prepare_folders(adb)
    if not copy_game(adb, folder, log):
        return False
    if do_launch:
        launch(adb, log)
    log("Done.")
    return True


def launch(adb, log):
    code, out = adb.run("shell", "am", "start", "-a", "android.intent.action.MAIN", "-n", "%s/%s" % (PACKAGE, ACTIVITY))
    if code != 0 or "Error" in out:
        code, out = adb.run("shell", "monkey", "-p", PACKAGE, "-c", "android.intent.category.LAUNCHER", "1")
    log("Launching Undertale AR on the headset..." if code == 0 else
        "Could not launch automatically - open it from Library > Unknown Sources.\n" + out)


def backup_saves(adb, dest, log):
    """Copies the headset's saves/ (the game's own files) and states/ (quick saves) to dest on this PC."""
    if not connect(adb, log):
        return False
    ok_any = False
    for i, base in enumerate(REMOTE_BASES):
        for sub in ("saves", "states"):
            target = os.path.join(dest, "shared" if i == 0 else "app_folder", sub)
            os.makedirs(target, exist_ok=True)
            code, out = adb.run("pull", "%s/%s/." % (base, sub), target)
            ok_any = ok_any or code == 0
    log("Saves copied to: %s\n(the files in 'saves' are the same kind as %%LOCALAPPDATA%%\\UNDERTALE on the PC)" % dest
        if ok_any else "Backup failed - no saves found yet.")
    return ok_any


def copy_reports(adb, dest, log):
    """Copies the headset's reports/ (snapshots from the console command 'snapshot' + the console log) to dest."""
    if not connect(adb, log):
        return False
    os.makedirs(dest, exist_ok=True)
    got = False
    for base in REMOTE_BASES:
        code, out = adb.run("pull", "%s/reports/." % base, dest)
        got = got or code == 0
    files = os.listdir(dest) if os.path.isdir(dest) else []
    log(("Reports copied to: %s (%d files). Send the snapshot_*.txt files to Claude." % (dest, len(files))) if got and files
        else "No reports on the headset yet. In the app: open the console (touchpad), type  snapshot  while the problem is on screen.")
    return got and bool(files)


def copy_pc_saves_to_quest(adb, folder, log):
    """Your PC progress (%LOCALAPPDATA%\\UNDERTALE: file0, file9, undertale.ini, ...) -> the headset's saves/."""
    files = [os.path.join(folder, f) for f in sorted(os.listdir(folder))
             if f.lower() in GAME_SAVE_NAMES and os.path.isfile(os.path.join(folder, f))]
    if not files:
        log("No Undertale save files (file0, undertale.ini, ...) in that folder. Pick %LOCALAPPDATA%\\UNDERTALE.")
        return False
    if not connect(adb, log):
        return False
    prepare_folders(adb)
    log("Note: these REPLACE the game's saves on the headset (back them up first if you need them).")
    bad = 0
    for f in files:
        good = False
        for base in REMOTE_BASES:
            code, _ = adb.run("push", f, "%s/saves/" % base)
            good = good or code == 0
        bad += 0 if good else 1
        log("  %s %s" % ("ok " if good else "FAILED", os.path.basename(f)))
    log("Copied %d file(s)%s. They are used the next time the game starts." % (len(files) - bad, ", %d failed" % bad if bad else ""))
    return bad == 0


# ----------------------------------------------------------------------------- GUI
def run_gui():
    import tkinter as tk
    from tkinter import filedialog, scrolledtext, ttk

    root = tk.Tk()
    root.title(APP_TITLE)
    root.geometry("700x620")
    root.minsize(600, 520)
    q = queue.Queue()
    busy = {"v": False}

    def log(msg):
        q.put(msg)

    frm = ttk.Frame(root, padding=12)
    frm.pack(fill="both", expand=True)
    ttk.Label(frm, text="Undertale AR for Meta Quest 3", font=("Segoe UI", 16, "bold")).pack(anchor="w")
    ttk.Label(frm, text="1. Plug in the Quest with the USB cable and put the headset on.\n"
                        "2. Locate your Undertale folder, then click Install / Update. Allow USB debugging in the headset if it asks.",
              justify="left").pack(anchor="w", pady=(4, 10))

    game_var = tk.StringVar(value=os.environ.get("UTAR_GAME", "") or default_game_folder())
    ttk.Label(frm, text="Your Undertale folder on this PC (where UNDERTALE.exe and data.win are)").pack(anchor="w")
    row = ttk.Frame(frm)
    row.pack(fill="x", pady=(0, 2))
    ttk.Entry(row, textvariable=game_var).pack(side="left", fill="x", expand=True)

    def pick_game():
        p = filedialog.askdirectory(title="Locate your Undertale folder")
        if p:
            game_var.set(p)
            worker(lambda: log(check_game(p)[1]))

    ttk.Button(row, text="Locate your Undertale folder...", command=pick_game).pack(side="left", padx=(6, 0))
    ttk.Label(frm, text="data.win and the music are copied only to your headset (folder UndertaleAR/game).", foreground="#666").pack(anchor="w", pady=(0, 8))

    b1 = ttk.Frame(frm)
    b1.pack(fill="x", pady=(4, 4))
    btn_install = ttk.Button(b1, text="Install / Update on Quest")
    btn_install.pack(side="left")
    btn_launch = ttk.Button(b1, text="Launch")
    btn_launch.pack(side="left", padx=6)
    b2 = ttk.Frame(frm)
    b2.pack(fill="x", pady=(0, 8))
    btn_backup = ttk.Button(b2, text="Back up Quest saves to PC")
    btn_backup.pack(side="left")
    btn_saves = ttk.Button(b2, text="Copy my PC progress to Quest")
    btn_saves.pack(side="left", padx=6)
    btn_reports = ttk.Button(b2, text="Copy reports from Quest")
    btn_reports.pack(side="left")
    all_btns = (btn_install, btn_launch, btn_backup, btn_saves, btn_reports)

    text = scrolledtext.ScrolledText(frm, height=15, state="disabled", font=("Consolas", 9))
    text.pack(fill="both", expand=True)

    def append(msg):
        text.configure(state="normal")
        text.insert("end", msg + "\n")
        text.see("end")
        text.configure(state="disabled")

    def pump():
        try:
            while True:
                append(q.get_nowait())
        except queue.Empty:
            pass
        root.after(100, pump)

    def worker(fn):
        if busy["v"]:
            return
        busy["v"] = True
        for b in all_btns:
            b.state(["disabled"])

        def go():
            try:
                fn()
            except Exception:
                log("Something went wrong:\n" + traceback.format_exc())
            finally:
                busy["v"] = False
                root.after(0, lambda: [b.state(["!disabled"]) for b in all_btns])
        threading.Thread(target=go, daemon=True).start()

    def do_install():
        install_all(Adb(find_adb(), log), find_apk(), game_var.get().strip(), log)

    def do_launch():
        adb = Adb(find_adb(), log)
        if connect(adb, log):
            launch(adb, log)

    def do_backup():
        dest = filedialog.askdirectory(title="Where should the saves be copied?")
        if dest:
            worker(lambda: backup_saves(Adb(find_adb(), log), os.path.join(dest, "UndertaleAR_saves"), log))

    def do_saves():
        src = filedialog.askdirectory(title="Pick your PC progress folder (%LOCALAPPDATA%\\UNDERTALE)", initialdir=default_pc_saves() or None)
        if src:
            worker(lambda: copy_pc_saves_to_quest(Adb(find_adb(), log), src, log))

    def do_reports():
        dest = filedialog.askdirectory(title="Where should the reports be copied?")
        if dest:
            worker(lambda: copy_reports(Adb(find_adb(), log), os.path.join(dest, "UndertaleAR_reports"), log))

    btn_reports.configure(command=do_reports)
    btn_install.configure(command=lambda: worker(do_install))
    btn_launch.configure(command=lambda: worker(do_launch))
    btn_backup.configure(command=do_backup)
    btn_saves.configure(command=do_saves)
    if not find_apk():
        log("Note: %s was not found, so Install will only copy the game files." % APK_NAME)
    if game_var.get():
        worker(lambda: log(check_game(game_var.get())[1]))
    pump()
    return root


def main():
    if "--selftest" in sys.argv:
        lines = []
        ok = install_all(Adb(find_adb(), lines.append), find_apk(), os.environ.get("UTAR_GAME", ""), lines.append, do_launch=True)
        print("\n".join(lines))
        sys.exit(0 if ok else 1)
    root = run_gui()
    root.mainloop()


if __name__ == "__main__":
    main()
