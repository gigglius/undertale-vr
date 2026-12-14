class_name Storage
extends RefCounted
## The app's folder on the headset (created if missing):
##   UndertaleAR/game/     your Undertale files: data.win, the .ogg music and credits.txt (the installer copies them from your PC)
##   UndertaleAR/saves/    the game's own save files (file0, file9, undertale.ini, config.ini, system_information_96x)
##                         - the same files as %LOCALAPPDATA%\UNDERTALE on the PC
##   UndertaleAR/states/   quick saves of the app (.utqs + .bmp picture)
## Several places are tried (shared storage first, then the app's own folder); the first one we can write to is used.

const PACKAGE := "com.undertale.ar"
const FOLDER := "UndertaleAR"
const SUBDIRS := ["game", "saves", "states", "reports"]

var base_dir := ""
var game_dir := ""
var saves_dir := ""
var states_dir := ""
var reports_dir := ""
var active_game_dir := ""
var pc_game_dir := ""        # the PC test version: the Undertale folder you picked (remembered in the settings)
var candidates: Array[String] = []
var diag: Array[String] = []

func setup(override_base: String = "") -> void:
	base_dir = ""
	diag = []
	if OS.get_name() == "Android":
		var granted := OS.get_granted_permissions()
		diag.append("File access: " + ("granted" if granted.has("android.permission.MANAGE_EXTERNAL_STORAGE") or granted.has("android.permission.WRITE_EXTERNAL_STORAGE") else "not granted yet"))
	candidates = _candidate_bases(override_base)
	for c in candidates:
		if base_dir == "" and _make_layout(c):
			base_dir = c
			diag.append("OK (using)  " + _short(c))
		elif base_dir == "":
			diag.append("no access   " + _short(c))
	if base_dir == "":
		base_dir = ProjectSettings.globalize_path("user://" + FOLDER)
		_make_layout(base_dir)
	game_dir = base_dir.path_join("game")
	saves_dir = base_dir.path_join("saves")
	states_dir = base_dir.path_join("states")
	reports_dir = base_dir.path_join("reports")
	var marker := base_dir.path_join("README.txt")
	if not FileAccess.file_exists(marker):
		var f := FileAccess.open(marker, FileAccess.WRITE)
		if f:
			f.store_string("Undertale AR\n\ngame/    your Undertale files: data.win, the .ogg music and credits.txt (the installer copies them here)\nsaves/   the game's own save files (same as %LOCALAPPDATA%\\UNDERTALE on the PC)\nstates/  quick saves of the app\nreports/ snapshots (console: snapshot) and the console log, to send for fixing problems\n")

func _candidate_bases(override_base: String) -> Array[String]:
	var out: Array[String] = []
	if override_base != "":
		out.append(override_base)
	if OS.get_name() == "Android":
		out.append("/storage/emulated/0/" + FOLDER)
		var ext := _android_external_files_dir()
		if ext != "":
			out.append(ext.path_join(FOLDER))
		out.append("/storage/emulated/0/Android/data/%s/files/%s" % [PACKAGE, FOLDER])
	elif OS.has_feature("template"):
		# the PC test version: its folder next to the program (your real PC saves are never touched)
		out.append(OS.get_executable_path().get_base_dir().path_join(FOLDER))
	out.append(ProjectSettings.globalize_path("user://" + FOLDER))
	var uniq: Array[String] = []
	for c in out:
		if not uniq.has(c):
			uniq.append(c)
	return uniq

func _android_external_files_dir() -> String:
	if not Engine.has_singleton("AndroidRuntime"):
		return ""
	var rt = Engine.get_singleton("AndroidRuntime")
	var activity = rt.getActivity()
	if activity == null:
		return ""
	var f = activity.getExternalFilesDir(null)
	if f == null:
		return ""
	return str(f.getAbsolutePath())

func _make_layout(path: String) -> bool:
	for sub in [""] + SUBDIRS:
		var p: String = path if sub == "" else path.path_join(sub)
		if DirAccess.make_dir_recursive_absolute(p) != OK and not DirAccess.dir_exists_absolute(p):
			return false
	var test := path.path_join(".write_test")
	var f := FileAccess.open(test, FileAccess.WRITE)
	if f == null:
		return false
	f.store_string("ok")
	f.close()
	DirAccess.remove_absolute(test)
	return true

func _short(p: String) -> String:
	return p.replace("/storage/emulated/0/", "").replace("/data/user/0/", "data/")

## The folder with Undertale's data.win (main folder first, then the other candidates). "" = none found.
func find_game() -> String:
	var dirs: Array[String] = [game_dir]
	for c in candidates:
		var g := c.path_join("game")
		if not dirs.has(g):
			dirs.append(g)
	if OS.get_name() != "Android":
		# the PC test version reads Undertale where it is installed (nothing is copied)
		if pc_game_dir != "":
			dirs.append(pc_game_dir)
		for d in pc_install_dirs():
			if not dirs.has(d):
				dirs.append(d)
	for d in dirs:
		if is_undertale(d.path_join("data.win")):
			return d
	return ""

## Where Undertale usually is on a PC: Steam (every Steam library, from libraryfolders.vdf) and GOG.
static func pc_install_dirs() -> Array[String]:
	var out: Array[String] = []
	var steams: Array[String] = ["C:/Program Files (x86)/Steam", "C:/Program Files/Steam"]
	var home := OS.get_environment("HOME")
	if home != "":
		steams.append(home.path_join(".local/share/Steam"))
		steams.append(home.path_join(".steam/steam"))
		steams.append(home.path_join("Library/Application Support/Steam"))
	var libs: Array[String] = []
	for st in steams:
		libs.append(st)
		var f := FileAccess.open(st.path_join("steamapps/libraryfolders.vdf"), FileAccess.READ)
		if f == null:
			continue
		for line in f.get_as_text().split("\n"):
			var t := line.strip_edges()
			if t.begins_with("\"path\""):
				var v := t.substr(6).strip_edges().trim_prefix("\"").trim_suffix("\"").replace("\\\\", "/")
				if not libs.has(v):
					libs.append(v)
	for l in libs:
		out.append(l.path_join("steamapps/common/Undertale"))
		out.append(l.path_join("steamapps/common/UNDERTALE"))
	for d in ["C:/GOG Games/Undertale", "C:/Program Files (x86)/GOG Galaxy/Games/Undertale", "C:/Program Files/GOG Galaxy/Games/Undertale"]:
		out.append(d)
	return out

## data.win of a GameMaker game: "FORM" + a GEN8 chunk first. (Our runner checks the rest when it loads it.)
static func is_undertale(p: String) -> bool:
	var f := FileAccess.open(p, FileAccess.READ)
	if f == null or f.get_length() < 1000000:
		return false
	var head := f.get_buffer(16)
	return head.slice(0, 4).get_string_from_ascii() == "FORM" and head.slice(8, 12).get_string_from_ascii() == "GEN8"
