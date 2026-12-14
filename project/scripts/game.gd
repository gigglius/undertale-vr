class_name Game
extends Node
## Runs our Undertale runner (the UndertaleHost extension) and turns its output into things Godot shows and plays:
##   textures: the normal picture + 5 planes (floor, figures, top, windows, back colour), 320x240, on every new game frame
##   sound:    the runner says which sounds play (volume, pitch, position); we play the user's own sound data with
##             Godot (OGG / WAV), from the projector
##   states:   loading -> idle -> playing -> (the game closes itself / Options held 5 s) -> idle -> playing ...
##   quick saves in states/ (.utqs + .bmp); the game's own save files are in saves/ and only the game writes them

signal loaded(ok: bool, message: String)
signal game_ended()

const PL_FLOOR := 0
const PL_OBJ := 1
const PL_TOP := 2
const PL_WIN := 3
const PL_BACK := 4
const PLANES := 5
const ST_ENDED := 1
const ST_HALTED := 2
const ST_MAP := 4
const ST_WINDOW := 8
const ST_BATTLE := 16
const ST_FLATPIC := 32    # Build 12.1: show this room as the one flat game picture (the opera)
const QUICK_KEEP := 5
const SAVE_KEEP := 200
const W := 320
const H := 240
const MAX_PLAYERS := 24

var host: Object = null      # UndertaleHost (null if the extension is missing)
var storage: Storage
var state := "none"          # none | loading | idle | playing | error
var error_text := ""
var threaded := true         # tests turn this off and call step()
var frame_tex: ImageTexture
var plane_tex: Array[ImageTexture] = []
var plane_bbox: Array[Rect2i] = []
var window_boxes: Array = []
var status := 0
var panel_lift := 0      # Build 12: game px the text panels go up by (rooms with tall Pop outs)
var frame_ms := 0.0
var frame_ms_max := 0.0
var game_frame := 0
var layers := true
var serial := 0
var positional := true
var vol_master := 1.0
var vol_music := 1.0
var vol_sfx := 1.0
var _seq := -1
var _img: Image
var _imgs: Array[Image] = []      # one image per texture (build U-2: never one image shared by several uploads)
var _anchor: Node3D = null
var _anchor_offset := Vector3(0, 0.12, 0)
var _players: Array = []           # {node, id (-1 free)}
var _streams: Dictionary = {}      # "sound:loop" -> AudioStream
var _sound_music: Dictionary = {}  # sound index -> true if music
var _paused := false
var _app_paused := false

func _ready() -> void:
	_img = Image.create_empty(W, H, false, Image.FORMAT_RGBA8)
	frame_tex = ImageTexture.create_from_image(_img)
	for i in range(PLANES):
		var big := i == PL_WIN      # the windows layer (all the text) at the game's full 640x480
		_imgs.append(Image.create_empty(W * 2 if big else W, H * 2 if big else H, false, Image.FORMAT_RGBA8))
		plane_tex.append(ImageTexture.create_from_image(_imgs[i]))
		plane_bbox.append(Rect2i())

## App start: find the game files and load them in the background (the game is opened later with both triggers).
func begin_loading(st: Storage) -> bool:
	storage = st
	if not ClassDB.class_exists("UndertaleHost"):
		_fail("The game library (UndertaleHost) is missing from this build.")
		return false
	var gd := storage.find_game()
	if gd == "":
		_fail("Undertale's files were not found.\nRun the installer on your PC (it copies data.win and the music), or put them into\n" + storage.game_dir)
		return false
	host = ClassDB.instantiate("UndertaleHost")
	host.set_layers(layers)
	host.init(gd, storage.saves_dir)
	storage.active_game_dir = gd
	state = "loading"
	return true

func _fail(msg: String) -> void:
	state = "error"
	error_text = msg
	loaded.emit(false, msg)

## Both triggers in idle: open the game (a fresh start each time, like starting UNDERTALE.exe).
func open_game() -> bool:
	if state != "idle" or host == null:
		return false
	if threaded:
		if host.start_game() != 0:
			return false
	else:
		host.start_game()
		host.stop()          # tests drive it with step()
	_seq = -1
	state = "playing"
	_pull()
	return true

## Options held 5 s (or Delete All Progress): close the game the way it closes itself, back to idle.
func close_game() -> void:
	if state != "playing" or host == null:
		return
	host.end_game()
	_to_idle()

func _to_idle() -> void:
	host.stop()
	_stop_all_sound()
	state = "idle"
	game_ended.emit()

func is_playing() -> bool:
	return state == "playing"

func set_layers(on: bool) -> void:
	layers = on
	if host:
		host.set_layers(on)

func set_voxels(on: bool) -> void:
	if host:
		host.set_voxels(on)

## Sound from the projector (default) or flat ("in your head").
func set_sound_anchor(anchor: Node3D, offset := Vector3(0, 0.12, 0)) -> void:
	_anchor = anchor
	_anchor_offset = offset
	_rebuild_players()

func set_positional(on: bool) -> void:
	if on == positional and not _players.is_empty():
		return
	positional = on
	_rebuild_players()

func _rebuild_players() -> void:
	for p in _players:
		(p["node"] as Node).queue_free()
	_players.clear()
	for i in range(MAX_PLAYERS):
		var n: Node
		if positional and _anchor:
			var p3 := AudioStreamPlayer3D.new()
			p3.attenuation_model = AudioStreamPlayer3D.ATTENUATION_INVERSE_DISTANCE
			p3.unit_size = 1.2
			p3.max_distance = 12.0
			p3.panning_strength = 1.0
			_anchor.add_child(p3)
			p3.position = _anchor_offset
			n = p3
		else:
			var p2 := AudioStreamPlayer.new()
			add_child(p2)
			n = p2
		_players.append({"node": n, "id": -1})

func set_keys(bits: int) -> void:
	if host:
		host.set_keys(bits)

## Headset taken off / app in the background: the game and its sound wait.
func set_app_paused(p: bool) -> void:
	_app_paused = p
	if host:
		host.set_paused(p or _view_wait)
	for pl in _players:
		if pl["id"] != -1:
			pl["node"].stream_paused = p

## Build 13.2: the view is switching (map <-> flat screen): the game waits so nothing happens unseen (Undyne's spear
## used to get a free hit while the board was still showing). Sound keeps playing.
var _view_wait := false
func set_view_wait(w: bool) -> void:
	if w == _view_wait:
		return
	_view_wait = w
	if host:
		host.set_paused(_app_paused or w)

func set_volume(master: float, music: float, sfx: float) -> void:
	vol_master = master
	vol_music = music
	vol_sfx = sfx

## Tests: run frames now (threaded must be false).
func step(frames: int) -> void:
	if host and not threaded and state == "playing":
		host.step(frames)
	_pull()

func _process(_delta: float) -> void:
	if host == null:
		return
	if state == "loading":
		var ls: int = host.get_load_state()
		if ls == 2:
			state = "idle"
			loaded.emit(true, str(host.messages()).strip_edges())
		elif ls == -1:
			_fail("Could not load the game: " + str(host.get_load_error()))
		return
	if state == "playing":
		_pull()
		if (status & (ST_ENDED | ST_HALTED)) != 0:
			if (status & ST_HALTED) != 0:
				error_text = "The game stopped: " + str(host.messages()).get_slice("HALT: ", 1).get_slice("\n", 0)
			_to_idle()

func _pull() -> void:
	if host == null:
		return
	var seq: int = host.get_seq()
	if seq != _seq:
		_seq = seq
		_img.set_data(W, H, false, Image.FORMAT_RGBA8, host.get_frame())
		frame_tex.update(_img)
		if layers:
			for i in range(PLANES):
				if i == PL_WIN:
					_imgs[i].set_data(W * 2, H * 2, false, Image.FORMAT_RGBA8, host.get_windows_full())
				else:
					_imgs[i].set_data(W, H, false, Image.FORMAT_RGBA8, host.get_layer(i))
				plane_tex[i].update(_imgs[i])
				plane_bbox[i] = host.get_layer_bbox(i)
			var wb: PackedInt32Array = host.get_window_boxes()
			window_boxes.clear()
			for k in range(0, wb.size(), 4):
				window_boxes.append(Rect2i(wb[k], wb[k + 1], wb[k + 2], wb[k + 3]))
		serial += 1
		status = host.get_status()
		panel_lift = host.get_panel_lift()
		game_frame = host.get_frame_count()
		frame_ms = host.get_frame_ms()
		frame_ms_max = host.get_frame_ms_max()
	_sync_sound()

# ------------------------------------------------------------------ sound

## The stream of one sound (cached), from the user's own data: OGG / WAV inside data.win, or the .ogg next to it.
func _stream(sound: int, loop: bool) -> AudioStream:
	var key := "%d:%d" % [sound, 1 if loop else 0]
	if _streams.has(key):
		return _streams[key]
	var info: Dictionary = host.sound_info(sound)
	var st: AudioStream = null
	match int(info.get("kind", 0)):
		1:
			var w := AudioStreamWAV.load_from_buffer(info["data"])
			if w and loop:
				w.loop_mode = AudioStreamWAV.LOOP_FORWARD
				w.loop_end = int(w.get_length() * w.mix_rate)
			st = w
		2:
			var o := AudioStreamOggVorbis.load_from_buffer(info["data"])
			if o:
				o.loop = loop
			st = o
		3:
			var path := storage.active_game_dir.path_join(str(info.get("file", "")))
			if path.get_extension().to_lower() == "wav":
				st = AudioStreamWAV.load_from_file(path)
			else:
				var o2 := AudioStreamOggVorbis.load_from_file(path)
				if o2:
					o2.loop = loop
				st = o2
	_streams[key] = st
	_sound_music[sound] = str(info.get("name", "")).begins_with("mus_")
	return st

func _sync_sound() -> void:
	if _players.is_empty() or host == null:
		return
	var v: PackedFloat32Array = host.get_voices()
	var live := {}
	for k in range(0, v.size(), 7):
		var id := int(v[k])
		live[id] = k
	# stop what the game no longer plays
	for pl in _players:
		if pl["id"] != -1 and not live.has(pl["id"]):
			pl["node"].stop()
			pl["id"] = -1
	for id in live:
		var k: int = live[id]
		var snd := int(v[k + 1])
		var gain := v[k + 2]
		var pitch := maxf(v[k + 3], 0.05)
		var pos := v[k + 4]
		var loop := v[k + 5] > 0.5
		var paused := v[k + 6] > 0.5 or _app_paused
		var pl: Variant = null
		for q in _players:
			if q["id"] == id:
				pl = q
		var vol := vol_master * (vol_music if _sound_music.get(snd, false) else vol_sfx) * gain
		if pl == null:
			for q in _players:
				if q["id"] == -1:
					pl = q
					break
			if pl == null:
				continue           # more sounds at once than players: skip the newest
			var st := _stream(snd, loop)
			if st == null:
				continue
			pl["id"] = id
			pl["node"].stream = st
			pl["node"].volume_db = linear_to_db(maxf(vol, 0.0001))
			pl["node"].pitch_scale = pitch
			pl["node"].play(pos)
			pl["node"].stream_paused = paused
		else:
			var n = pl["node"]
			n.volume_db = linear_to_db(maxf(vol, 0.0001))
			n.pitch_scale = pitch
			n.stream_paused = paused
			if not paused and n.playing and absf(n.get_playback_position() - pos) > 0.3 and not loop:
				n.seek(pos)        # the game moved the track position (or we drifted)

func _stop_all_sound() -> void:
	for pl in _players:
		if pl["id"] != -1:
			pl["node"].stop()
			pl["id"] = -1

# ------------------------------------------------------------------ status

func voxels(standing: bool, depth_px: float, max_blocks: int, tilt_deg := 0.0) -> PackedFloat32Array:
	if host == null or not layers or state != "playing":
		return PackedFloat32Array()
	return host.get_voxels(standing, depth_px, max_blocks, tilt_deg)

func walls(height: float, max_blocks: int, tilt_deg: float) -> PackedFloat32Array:
	if host == null or not layers or state != "playing":
		if host != null:
			host.forget_walls()   # 15.2: the board gets an empty list - send the walls again next time
		return PackedFloat32Array()
	return host.get_walls(height, max_blocks, tilt_deg)

func win_voxels(rect640: Rect2i, depth: float, max_blocks: int) -> PackedFloat32Array:
	if host == null or not layers or state != "playing":
		return PackedFloat32Array()
	return host.get_win_voxels(rect640, depth, max_blocks)

func set_walls(on: bool) -> void:
	if host:
		host.set_walls(on)

func in_battle() -> bool:
	return (status & ST_BATTLE) != 0

func on_map() -> bool:
	return (status & ST_MAP) != 0

func window_open() -> bool:
	return (status & ST_WINDOW) != 0

func console(line: String) -> String:
	return str(host.console(line)) if host else "the game is not loaded"

func stop() -> void:
	if host:
		host.stop()

# ------------------------------------------------------------------ quick saves (the whole running game)

func save_state(quick: bool) -> Dictionary:
	if state != "playing":
		return {"ok": false, "msg": "The game is not running"}
	var list := list_states()
	var slot := 0
	for e in list:
		if e["quick"] == quick:
			slot = maxi(slot, int(e["slot"]))
	slot += 1
	var path := storage.states_dir.path_join("%s_%04d.utqs" % ["quick" if quick else "save", slot])
	var r: int = host.save_state(path, "Quick save" if quick else "Save")
	if r != 0:
		return {"ok": false, "msg": "SAVE FAILED: " + str(host.state_error(r))}
	_prune(quick, QUICK_KEEP if quick else SAVE_KEEP)
	return {"ok": true, "msg": ("Quick save OK (slot %d)" if quick else "Game saved (slot %d)") % slot, "path": path}

func load_state(path: String, what: String = "Save") -> Dictionary:
	if state != "playing":
		return {"ok": false, "msg": "Start the game first (both triggers)"}
	var r: int = host.load_state(path)
	if r != 0:
		return {"ok": false, "msg": "LOAD FAILED: " + str(host.state_error(r))}
	_stop_all_sound()
	return {"ok": true, "msg": what + " loaded"}

func quick_load() -> Dictionary:
	for e in list_states():
		if e["quick"]:
			return load_state(e["path"], "Quick save (slot %d)" % e["slot"])
	return {"ok": false, "msg": "No quick save yet"}

func delete_state(path: String) -> void:
	DirAccess.remove_absolute(path)
	DirAccess.remove_absolute(path + ".bmp")

## All save states, newest first: {path, quick, slot, time (unix), label, frame, thumb}
func list_states() -> Array:
	var out: Array = []
	if storage == null or host == null:
		return out
	var da := DirAccess.open(storage.states_dir)
	if da == null:
		return out
	for fn in da.get_files():
		if not fn.ends_with(".utqs"):
			continue
		var p := storage.states_dir.path_join(fn)
		var info: Dictionary = host.peek_state(p)
		if not info.get("ok", false):
			continue
		var quick := fn.begins_with("quick_")
		var slot := int(fn.substr(fn.find("_") + 1).get_basename())
		out.append({"path": p, "quick": quick, "slot": slot, "time": int(info["time"]), "label": str(info["label"]),
			"frame": int(info["frame"]), "thumb": p + ".bmp"})
	out.sort_custom(func(a, b): return a["time"] > b["time"] or (a["time"] == b["time"] and a["slot"] > b["slot"]))
	return out

func _prune(quick: bool, keep: int) -> void:
	var n := 0
	for e in list_states():
		if e["quick"] == quick:
			n += 1
			if n > keep:
				delete_state(e["path"])

## Delete All Progress: closes the game if it runs, then deletes every quick save and every file the game itself wrote
## (its in-game saves: file0, file9, undertale.ini, config.ini, system_information_96x, ...). The app's own
## settings (settings.cfg) are kept. Returns how many files were deleted.
func delete_all_progress() -> int:
	if state == "playing":
		close_game()
	var n := 0
	for d in [storage.states_dir, storage.saves_dir]:
		var da := DirAccess.open(d)
		if da == null:
			continue
		for fn in da.get_files():
			if DirAccess.remove_absolute(d.path_join(fn)) == OK:
				n += 1
	return n
