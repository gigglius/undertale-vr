extends Node3D
## Undertale AR - main scene: passthrough AR on Meta Quest 3, Undertale (our own runner) as a table-top hologram.
## Input: hand tracking, a Bluetooth gamepad (DualSense), and (Release Build 2) the Quest's own controllers.
##   - the app opens with only the projector: "Press both triggers to start" (L2 + R2) opens the game with an animation;
##     when the game closes itself (Undertale does that on purpose) or you hold Options for 5 seconds, it's back to that
##   - pinch the projector to move it (one hand), pinch with both hands near it and pull apart / together to resize
##   - PS button = show / hide the windows, touchpad = console, stick clicks = quick save / load (when unlocked)
##   Release Build 2 - Quest controllers (quest_controllers.gd):
##   - both triggers start the game (like L2 + R2); left stick = arrows, A = Z, B = X, Y = C, X held 5 s = close the game
##   - each controller has a laser for the windows: trigger = click; trigger or grip on a window's white dot = drag it
##   - left menu button = show / hide the windows; grip the projector to move it (both grips near it = resize)
##   - double tap both grips = console (only with Allow Cheats ON)
##   Release Build 3: while the Quest controllers are held it never counts as holding the DualSense (the projector was
##   hidden); the projector shows before the game starts and, during the game, when a Quest controller comes near it;
##   once they started the game, Settings "Controller" is locked on NONE (the game runs over the controllers)

const SETTINGS_PATH := "user://settings.cfg"
const PINCH_SCALE_REACH := 0.22    # both hands pinching this close to the projector = resize
const DEFAULTS := {"volume": 1.0, "music": 1.0, "sfx": 1.0, "board": 0.70, "depth": 0.0, "holo": 0.0, "pt": 1.0,
	"ctrl": 0.40, "layered": true, "show_ms": false, "voxels": true, "tilt": 0.0, "autoface": true, "sound3d": true, "ctrl_mode": "cutout", "scan": 0.0,
	"lock_quick": true, "allow_cheats": false, "walls": true, "wall_h": 1.25, "immersive": false, "pc_game_dir": ""}
const EXIT_HOLD := 5.0             # seconds Options must be held to close the game
const MENU_TAP_MAX := 0.6          # a shorter press of Options = the game's menu key (C)
const GRIP_TAP_MAX := 0.35         # Release Build 2: both grips pressed and let go within this = one tap
const GRIP_DOUBLE := 0.6           # ... two taps within this = the console
const GRIP_GRAB_DELAY := 0.2       # a controller grip must be held this long before it grabs the projector (taps don't)

var storage := Storage.new()
var game: Game
var holo: Hologram
var save_win: SaveWindow
var settings_win: SettingsWindow
var console_win: ConsoleWindow
var origin: XROrigin3D
var camera: Camera3D
var hands: HandRig
var pad: Node3D                     # Build 17: only where your real controller is (the SNES model is gone)
var pad_cutout: MeshInstance3D       # build 1.7: a DualSense-sized window where your real controller shows through
var xr_active := false
var passthrough := false
var settings := {}
var windows_shown := true
var pt_dim: MeshInstance3D
var pt_dim_mat: StandardMaterial3D
var status_label: Label3D      # messages above the projector (toasts, errors, frame time)
var _toast := ""
var _toast_t := 0.0
var _error := ""
var _prev: Dictionary = {}
var _pad_shown := false
var _grab := {}                 # moving / resizing the projector: {mode, id, offset, d0, w0}
var _quit_after := -1           # tests: --frames=N
var _frames := 0
var test_input: Dictionary = {}
var test_joypad := false              # tests: pretend a gamepad is connected
var test_pointers: Array = []        # tests: extra pointers (like a Quest controller's laser)
var arg_base := ""
var arg_nothread := false
var last_other_input := "none yet"   # Settings shows it: the last input that was NOT a gamepad button (build 1.5)
var _touch_toggle_t := 0.0
var _combo_latch := false            # Options + R1 + R2 fired: those buttons go nowhere until all are released
var last_game_keys := 0              # what the game got this frame (tests)
var _opt_t := -1.0                   # how long Options has been held (-1 = not held)
var _opt_spoiled := false            # Options was part of the cheats combo: neither a menu tap nor an exit hold
var _menu_tap_t := 0.0               # Options was tapped: C goes to the game for a moment
var _both_prev := false
# desktop test version (no headset): the camera circles the hologram - right mouse button + move = turn around it,
# mouse wheel = closer / farther; the mouse is a laser for the windows (left click = pinch)
var _orb_yaw := 0.0
var _orb_pitch := 0.6
var _orb_dist := 0.95
var _orb_dirty := false
var layouts := RoomLayouts.new()     # Itamar's hand-made room layouts (level editor), UndertaleAR/layout.json
var editor: LevelEditor              # PC test version: F2
var arg_quest := 0.0                 # 15.1: --quest = Quest limits mode (PC), CPU factor
var quest: QuestControllers          # Release Build 2: the Quest's own controllers
var quest_mode := false              # the Quest controllers started the game (Settings "Controller" shows their choices)
var _q := {}                         # the Quest controllers this frame (quest.read())
var _q_prev := {}
var _exit_from_quest := false        # the exit hold comes from X (no menu tap when it's short)
var _grip_both_t := -1.0             # how long both grips have been held together (-1 = not)
var _grip_tap_last := -10.0          # when the last both-grips tap ended
var _grip_held := {"left": 0.0, "right": 0.0}   # seconds each grip has been held (projector grab delay)
var _q_near := false                 # Release Build 3: a Quest controller is near the projector (it shows during the game)
const Q_NEAR_ON := 0.30              # metres from the projector's middle: it appears (Release Build 4: 3D distance) ...
const Q_NEAR_OFF := 0.38             # ... and hides again past this
const Q_GRAB_REACH := 0.18           # a Quest controller's grip this close to it grabs it (a hand pinch: at the projector)

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--base="): arg_base = a.substr(7)
		elif a.begins_with("--frames="): _quit_after = int(a.substr(9))
		elif a == "--nothread": arg_nothread = true
		elif a == "--quest": arg_quest = 4.0                       # 15.1: Quest limits (PC)
		elif a.begins_with("--quest-cpu="): arg_quest = float(a.substr(12))
	storage.setup(arg_base)
	layouts.load_file(storage.base_dir.path_join("layout.json"))
	_load_settings()
	_setup_xr()
	if xr_active and OS.get_name() == "Android":
		OS.request_permission("com.oculus.permission.HAND_TRACKING")
	_build_player()
	game = Game.new()
	game.name = "Game"
	game.threaded = not arg_nothread
	add_child(game)
	game.loaded.connect(_on_loaded)
	if arg_quest > 0.0 and not xr_active:
		var qs := QuestSim.new()
		qs.name = "QuestSim"
		add_child(qs)
		qs.setup(camera, arg_quest)
	game.game_ended.connect(_on_game_ended)
	holo = Hologram.new()
	holo.name = "Hologram"
	add_child(holo)
	holo.build(game)
	game.set_sound_anchor(holo)   # the game's sound comes from the projector (Settings can switch it to flat)
	_build_status()
	_build_windows()
	_build_pt_dim()
	_apply_settings()
	_place_all()
	if xr_active:
		if not _set_passthrough(not settings.get("immersive", false)) and settings.get("immersive", false):
			# A headset/runtime without opaque composition must fall back safely to the original MR mode.
			settings["immersive"] = false
			_set_passthrough(true)
			_apply_settings(false)
		_center_once()
	else:
		_orbit_init()
	Input.joy_connection_changed.connect(_on_joy_changed)
	game.set_layers(settings["layered"])
	holo.set_idle_text("Loading Undertale...")
	storage.pc_game_dir = str(settings.get("pc_game_dir", ""))
	game.begin_loading(storage)

func _setup_xr() -> void:
	var iface := XRServer.find_interface("OpenXR")
	if iface and iface.is_initialized():
		xr_active = true
		get_viewport().use_xr = true
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
		var rates: Array = iface.get_available_display_refresh_rates()
		if rates.has(90.0):
			iface.display_refresh_rate = 90.0
		elif rates.has(72.0):
			iface.display_refresh_rate = 72.0
		if iface.has_signal("pose_recentered"):
			iface.pose_recentered.connect(_on_recentered)

func _on_recentered() -> void:
	# In passthrough the real room is the reference: the projector stays where you put it on your table.
	_toast_msg("Re-center ignored: the hologram stays on your table")

func _center_once() -> void:
	await get_tree().create_timer(1.0).timeout
	XRServer.center_on_hmd(XRServer.RESET_BUT_KEEP_TILT, true)
	await get_tree().create_timer(0.4).timeout
	_place_all()

func _build_player() -> void:
	if xr_active:
		origin = XROrigin3D.new()
		add_child(origin)
		var cam := XRCamera3D.new()
		origin.add_child(cam)
		camera = cam
		hands = HandRig.new()
		hands.name = "Hands"
		origin.add_child(hands)
		hands.build()
	else:
		camera = Camera3D.new()
		camera.position = Vector3(0, 1.25, 0.55)
		add_child(camera)
		camera.look_at(Vector3(0, 0.85, -0.45), Vector3.UP)
	quest = QuestControllers.new()
	quest.name = "QuestControllers"
	(origin if xr_active else self).add_child(quest)
	quest.build()
	pad = Node3D.new()   # Build 17: an empty marker at your real controller (the laser and the controller window follow it)
	pad.name = "HeldPad"
	(origin if xr_active else self).add_child(pad)
	pad.visible = false
	# the controller window: a box the size of a DualSense (+ margin), grips toward you, cut out of the picture
	pad_cutout = MeshInstance3D.new()
	pad_cutout.name = "ControllerCutout"
	var bx := BoxMesh.new()
	bx.size = Vector3(0.175, 0.075, 0.12)
	pad_cutout.mesh = bx
	var cm := ShaderMaterial.new()
	cm.shader = load("res://shaders/cutout.gdshader")
	cm.render_priority = 50
	pad_cutout.material_override = cm
	pad_cutout.visible = false
	(origin if xr_active else self).add_child(pad_cutout)

func _build_status() -> void:
	status_label = Label3D.new()
	status_label.font_size = 40
	status_label.pixel_size = 0.0006
	status_label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	status_label.outline_size = 8
	status_label.modulate = Color(0.75, 0.97, 1.0)
	status_label.no_depth_test = true
	status_label.width = 900
	status_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	holo.add_child(status_label)
	status_label.position = Vector3(0, 0.02, 0.16)

func _build_windows() -> void:
	save_win = SaveWindow.new()
	save_win.name = "SaveWindow"
	save_win.game = game
	save_win.locked_quick = settings.get("lock_quick", true)
	add_child(save_win)
	save_win.build()
	save_win.notify.connect(func(t, _good): _toast_msg(t))
	save_win.lock_changed.connect(_on_lock_changed)
	save_win.allow_cheats = settings.get("allow_cheats", false)
	save_win.cheats_changed.connect(_on_cheats_changed)
	settings_win = SettingsWindow.new()
	settings_win.name = "SettingsWindow"
	add_child(settings_win)
	settings_win.build()
	settings_win.changed.connect(_on_setting)
	settings_win.save_requested.connect(_save_settings)
	settings_win.defaults_requested.connect(_on_defaults)
	settings_win.console_requested.connect(_open_console)
	console_win = ConsoleWindow.new()
	console_win.name = "ConsoleWindow"
	add_child(console_win)
	console_win.build()
	console_win.command.connect(_on_console)
	console_win.visible = false
	console_win.add_log("Type  help  for the commands.")
	# only ONE window can be selected at a time: selecting one lets go of the others (build 1.5)
	for w in [save_win, settings_win, console_win]:
		(w as FloatWindow).selected_changed.connect(_on_window_selected.bind(w))

func _place_all() -> void:
	var cp := camera.global_position
	var cb := camera.global_basis
	var fwd := -cb.z
	fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3(0, 0, -1)
	if xr_active and settings.get("immersive", false):
		# Experimental immersive presentation: opaque headset background and a large, world-anchored 3D game board.
		# The underlying Undertale runner and its room/battle state remain unchanged.
		holo.global_position = cp + fwd * 1.35 + Vector3(0, -0.28, 0)
		holo.set_board_width(1.2)
	else:
		# Mixed-reality tabletop placement (the original default).
		holo.global_position = cp + fwd * 0.55 + Vector3(0, -0.5, 0)
		holo.set_board_width(settings.get("board", 0.70))
	holo.face_player(cp)
	save_win.place_near(cp, cb, -0.62, 0.05, 0.75)
	settings_win.place_near(cp, cb, 0.62, 0.05, 0.75)
	console_win.place_near(cp, cb, 0.0, -0.18, 0.7)

func _on_loaded(ok: bool, message: String) -> void:
	if not ok:
		_error = message
		holo.set_idle_text(message)
		console_win.add_log(message)
		if not xr_active and storage.find_game() == "" and _quit_after < 0:
			_ask_game_folder()
		return
	_error = ""
	game.console(layouts.to_runner_text())   # the hand-made room layouts (level editor)
	holo.set_idle_text("Press both triggers to start" if xr_active else "Press Z or Enter to start")
	if message != "":
		console_win.add_log(message)
	_apply_volume()

## The game closed (by itself, or Options held 5 s, or Delete All Progress): back to only the projector.
func _on_game_ended() -> void:
	holo.set_game_on(false)
	holo.set_hold(0.0, 0.0)
	if game.error_text != "":
		_toast_msg(game.error_text)
		console_win.add_log(game.error_text)
		game.error_text = ""
	save_win.rebuild()

func _on_lock_changed(locked: bool) -> void:
	settings["lock_quick"] = locked
	_save_settings()

## Release: cheats (the console) only when "Allow Cheats" is ON in the Save / Load window (OFF by default).
func _on_cheats_changed(allowed: bool) -> void:
	settings["allow_cheats"] = allowed
	_save_settings()
	if not allowed and console_win.visible:
		_toggle_console()

# ------------------------------------------------------------------ input

func _read_input() -> Dictionary:
	var s := {"up": false, "down": false, "left": false, "right": false, "z": false, "x": false, "c": false,
		"options": false, "ltrig": false, "rtrig": false, "r1": false, "qsave": false, "qload": false,
		"console": false, "windows": false, "confirm": false, "cancel": false, "cheats": false}
	if not xr_active and not console_win.selected and not (editor != null and editor.visible):
		# desktop (tests / development only): keyboard like the PC build
		s["up"] = Input.is_key_pressed(KEY_UP)
		s["down"] = Input.is_key_pressed(KEY_DOWN)
		s["left"] = Input.is_key_pressed(KEY_LEFT)
		s["right"] = Input.is_key_pressed(KEY_RIGHT)
		s["z"] = Input.is_key_pressed(KEY_Z) or Input.is_key_pressed(KEY_ENTER) or Input.is_key_pressed(KEY_KP_ENTER)
		s["x"] = Input.is_key_pressed(KEY_X) or Input.is_key_pressed(KEY_SHIFT)
		s["c"] = Input.is_key_pressed(KEY_C) or Input.is_key_pressed(KEY_CTRL)
		s["options"] = Input.is_key_pressed(KEY_ESCAPE)
		s["ltrig"] = Input.is_key_pressed(KEY_Q)
		s["rtrig"] = Input.is_key_pressed(KEY_TAB)
		s["qsave"] = Input.is_key_pressed(KEY_F6)
		s["qload"] = Input.is_key_pressed(KEY_F9)
		s["confirm"] = s["z"]
		s["cancel"] = s["x"]
	# Release Build 3: while the Quest controllers are held, gamepads are not read (if the Quest reports its own
	# controllers as a gamepad too, they would press things twice; a DualSense lying around does nothing)
	var q_held := quest != null and quest.in_use()
	for dev in ([] if q_held else Input.get_connected_joypads()):
		var g := Gamepad.read(dev)
		for k in g:
			s[k] = s.get(k, false) or g[k]
	# Release Build 2: the Quest's own controllers - left stick = arrows, A = Z, B = X, Y = C (X held = close, main loop)
	_q = quest.read() if quest != null else {}
	if not _q.is_empty():
		var st: Vector2 = _q["stick"]
		s["up"] = s["up"] or st.y < -Gamepad.DEAD
		s["down"] = s["down"] or st.y > Gamepad.DEAD
		s["left"] = s["left"] or st.x < -Gamepad.DEAD
		s["right"] = s["right"] or st.x > Gamepad.DEAD
		s["z"] = s["z"] or _q["a"]
		s["x"] = s["x"] or _q["b"]
		s["c"] = s["c"] or _q["y"]
		s["confirm"] = s["confirm"] or _q["a"]   # in the app's windows too: A = OK, B = back
		s["cancel"] = s["cancel"] or _q["b"]
	for k in test_input:
		s[k] = test_input[k]
	return s

func _q_pressed(k: String) -> bool:
	return _q.get(k, false) and not _q_prev.get(k, false)

func _pressed(s: Dictionary, k: String) -> bool:
	return s.get(k, false) and not _prev.get(k, false)

func _input(event: InputEvent) -> void:
	_note_other_input(event)
	if not xr_active:
		_desktop_input(event)
		return
	# The DualSense touchpad: the Quest does not report its click as a gamepad button (build 1.4: "none" in Settings).
	# Android treats it as a small touchpad, so a click arrives as a mouse click or a touch -> console on / off.
	var tp_click: bool = (event is InputEventMouseButton and event.pressed and (event as InputEventMouseButton).button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE])
	tp_click = tp_click or (event is InputEventScreenTouch and event.pressed)
	if tp_click:
		var now := Time.get_ticks_msec() / 1000.0
		if now - _touch_toggle_t > 0.4:   # one click can arrive as several events
			_touch_toggle_t = now
			_toggle_console()
		get_viewport().set_input_as_handled()
		return
	# a Bluetooth keyboard types into the console while it is open
	if event is InputEventKey and event.pressed and console_win.visible:
		var k := event as InputEventKey
		if k.keycode in [KEY_BACKSPACE, KEY_ENTER, KEY_KP_ENTER, KEY_UP, KEY_DOWN]:
			console_win.key_special(k.keycode)
			get_viewport().set_input_as_handled()
		elif k.unicode >= 32 and k.unicode < 127:
			console_win.key_text(char(k.unicode))
			get_viewport().set_input_as_handled()
		elif k.keycode == KEY_ESCAPE:
			_toggle_console()
	elif event is InputEventKey and event.pressed and (event as InputEventKey).keycode == KEY_QUOTELEFT:
		_toggle_console()

## Remember the last non-gamepad input (shown in Settings), to see what the touchpad really sends on the Quest.
func _note_other_input(event: InputEvent) -> void:
	var t := ""
	if event is InputEventMouseButton and event.pressed:
		t = "mouse button %d" % (event as InputEventMouseButton).button_index
	elif event is InputEventScreenTouch and event.pressed:
		t = "touch #%d" % (event as InputEventScreenTouch).index
	elif event is InputEventKey and event.pressed:
		var k := event as InputEventKey
		t = "key %s (code %d)" % [OS.get_keycode_string(k.keycode), k.keycode]
	elif event is InputEventJoypadButton and event.pressed and (event as InputEventJoypadButton).button_index >= 21:
		t = "gamepad button %d" % (event as InputEventJoypadButton).button_index
	if t != "":
		last_other_input = t

func _process(delta: float) -> void:
	_frames += 1
	if _orb_dirty:
		_orbit_apply()
	var s := _read_input()
	var cam_pos := camera.global_position
	# cheats (console) on / off with Options + R1 + R2 - once per press; the three buttons reach neither the game nor
	# the windows until all are released (so R2 can't select a window and Start / R don't reach the game)
	if s.get("cheats", false) and not _combo_latch:
		_combo_latch = true
		_opt_spoiled = true
		_toggle_console()
	if _combo_latch:
		if not (s.get("options", false) or s.get("r1", false) or s.get("rtrig", false)):
			_combo_latch = false
		for k in ["options", "r1", "rtrig", "cheats"]:
			s[k] = false
	_options_hold(s, delta)
	_update_hands(s, delta)
	for side in ["left", "right"]:   # how long each Quest grip has been held (a grab of the projector waits a moment)
		_grip_held[side] = (_grip_held[side] + delta) if _q.get("lg" if side == "left" else "rg", false) else 0.0
	var pointers := _pointers()
	# windows first (they take R2 / the pad while selected)
	for w in [save_win, settings_win, console_win]:
		(w as FloatWindow).update(delta, pointers, s, cam_pos)
	var win_selected := save_win.selected or settings_win.selected or console_win.selected
	var rt_used := save_win.trigger_consumed or settings_win.trigger_consumed or console_win.trigger_consumed
	_projector_grab(pointers, delta)
	holo.update(delta, cam_pos)
	# extra buttons
	if _pressed(s, "windows") or _q_pressed("menu"):   # PS button / the left Quest controller's menu button
		_set_windows_shown(not windows_shown)
	_grip_double(delta)
	if _pressed(s, "console"):
		_toggle_console()
	if _pressed(s, "qsave") or _pressed(s, "qload"):
		if settings.get("lock_quick", true):
			_toast_msg("Quick saves are locked (Save / Load window)")
		elif game.is_playing():
			var r := game.save_state(true) if _pressed(s, "qsave") else game.quick_load()
			_toast_msg(r["msg"])
	# idle: both triggers open the game (not while a window is selected - R2 is the window trigger then)
	if not xr_active and _pressed(s, "z") and game.state == "idle" and not win_selected:
		if game.open_game():   # desktop: Z / Enter starts the game too
			holo.set_game_on(true)
	var both: bool = s.get("ltrig", false) and s.get("rtrig", false)
	if both and not _both_prev and game.state == "idle" and not win_selected and not rt_used:
		if game.open_game():
			holo.set_game_on(true)
			_set_quest_mode(quest != null and quest.in_use())   # the gamepad started it (unless Quest controllers are held)
	_both_prev = both
	# Release Build 2: both Quest triggers start the game too (not while a laser is on a window: the trigger clicks it)
	var qboth: bool = _q.get("lt", false) and _q.get("rt", false)
	if qboth and not (_q_prev.get("lt", false) and _q_prev.get("rt", false)) and game.state == "idle" and not win_selected \
			and not _quest_on_window(pointers):
		if game.open_game():
			holo.set_game_on(true)
			_set_quest_mode(true)
	# the game gets the pad, unless a window is using it; while the cheats window is on, nothing at all
	var tap := _menu_tap_t > 0.0
	_menu_tap_t = maxf(0.0, _menu_tap_t - delta)
	last_game_keys = 0 if (win_selected or console_win.visible or not game.is_playing()) else Gamepad.to_keys(s, tap)
	game.set_keys(last_game_keys)
	_update_status(delta)
	_prev = s
	_q_prev = _q
	if _quit_after >= 0 and _frames >= _quit_after:
		_quit_after = -1
		game.stop()
		get_tree().quit()

## Options: a short press = the game's menu key (C); held 5 seconds = close the game (a ring on the projector fills up).
func _options_hold(s: Dictionary, delta: float) -> void:
	var held: bool = s.get("options", false) or _q.get("x", false)   # Release Build 2: or X on the left Quest controller
	if held:
		if _opt_t < 0.0:
			_opt_t = 0.0
			_opt_spoiled = false
			_exit_from_quest = not s.get("options", false)   # X: a short press does nothing (C is Y)
		else:
			_opt_t += delta
		if game.is_playing() and not _opt_spoiled:
			holo.set_hold(_opt_t / EXIT_HOLD if _opt_t > 0.25 else 0.0, EXIT_HOLD - _opt_t)
			if _opt_t >= EXIT_HOLD:
				_opt_spoiled = true          # one close per hold
				holo.set_hold(0.0, 0.0)
				game.close_game()
				_toast_msg("Game closed")
	elif _opt_t >= 0.0:
		if _opt_t < MENU_TAP_MAX and not _opt_spoiled and game.is_playing() and not _exit_from_quest:
			_menu_tap_t = 0.12           # long enough for the game (30 frames a second) to see it
		_opt_t = -1.0
		holo.set_hold(0.0, 0.0)

func _update_hands(s: Dictionary, delta: float) -> void:
	if not xr_active:
		if quest != null and not quest.test_state.is_empty():
			_quest_projector(quest.in_use())   # tests: pretend Quest controllers
		return
	hands.update(delta)
	# Release Build 3: holding the Quest controllers is never "holding the DualSense" (hands aren't tracked then, so the
	# old rule hid the projector and opened the DualSense window whenever a gamepad was connected)
	var q_held := quest != null and quest.in_use()
	# holding the gamepad: the controller window (cutout mode); hands far apart (or no gamepad) = hands for the menus
	_controller_view(_gamepad_held(), hands.apart)
	if _pad_shown:
		var head := camera.transform.origin
		var xf := hands.pad_pose(head, camera.transform.basis, delta)
		pad.transform = xf
		var cf := 1.0   # Release Build 2: the Controller size slider is gone (no SNES controller model any more)
		pad_cutout.transform = Transform3D(xf.basis.scaled(Vector3(cf, cf, cf)), xf.origin + xf.basis * Vector3(0, -0.01, 0.012))
	_quest_projector(q_held)

## Which things show for your hands and controller. Settings "Controller" (ctrl_mode):
##   cutout  (default, 1.7): no models - your real hands show through all the time, your real controller through a
##           DualSense-sized window while you hold it
##   none    (1.9): nothing while you hold the gamepad, glowing hands when your hands are apart
## In every mode the window laser comes from where the controller is while you hold it.
## The Controller mode in use: locked on none while the Quest controllers run the game (Release Build 3).
func _ctrl_mode() -> String:
	var mode: String = "none" if quest_mode else settings.get("ctrl_mode", "cutout")
	if mode != "none":
		mode = "cutout"   # Build 17: the "virtual" SNES controller mode is gone - a saved "virtual" setting is cutout now
	return mode

func _controller_view(has_pad: bool, apart: bool) -> void:
	_pad_shown = has_pad and not apart
	var cut := _ctrl_mode() == "cutout"
	if hands.cutout != cut:
		hands.set_cutout(cut)
	pad_cutout.visible = _pad_shown and cut
	hands.set_shown(cut or not _pad_shown)
	holo.set_lens_visible(not _pad_shown)

func _pointers() -> Array:
	var out: Array = []
	if not xr_active:
		# the mouse: a laser from the camera through the cursor; the left button pinches (clicks a window's buttons,
		# drags its white dot, pulls a slider)
		var mp := get_viewport().get_mouse_position()
		var ro := camera.project_ray_origin(mp)
		var rd := camera.project_ray_normal(mp)
		out.append({"id": "mouse", "is_hand": true, "tip": ro + rd * 0.05, "ray_o": ro, "ray_d": rd,
			"pinching": Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT), "pinch_pos": ro + rd * 5.0})
		out.append_array(_quest_pointers())   # (tests: pretend Quest controllers)
		out.append_array(test_pointers)
		return out
	var cam_pos := camera.global_position
	# hand lasers only with your hands apart (in cutout mode the hands are "shown" while holding the controller too)
	if hands.shown and not _pad_shown:
		var xf := origin.global_transform
		var side := camera.global_basis.x
		side.y = 0.0
		side = side.normalized()
		for pair in [[hands.left, -1.0, "hand_l"], [hands.right, 1.0, "hand_r"]]:
			var h = pair[0]
			if not h.tracked:
				continue
			var tip: Vector3 = xf * h.pinch_pos
			# like the Quest menus: the ray runs from your shoulder through your hand
			var shoulder: Vector3 = cam_pos + Vector3(0.0, -0.2, 0.0) + side * float(pair[1]) * 0.17
			out.append({"id": pair[2], "is_hand": true, "tip": tip, "ray_o": shoulder, "ray_d": (tip - shoulder).normalized(),
				"pinching": h.pinching, "pinch_pos": tip})
	# the controller's laser: from where your real DualSense is (build 1.8)
	if _pad_shown:
		var fwd := -pad.global_basis.z
		var front := 0.07   # the front edge of the real controller
		out.append({"id": "pad", "is_hand": false, "tip": pad.global_position + fwd * front, "ray_o": pad.global_position,
			"ray_d": fwd, "pinching": false, "pinch_pos": pad.global_position})
	out.append_array(_quest_pointers())
	out.append_array(test_pointers)
	return out

## The Quest controllers' lasers (Release Build 2). The trigger clicks ("click"); the trigger or the grip drags a window's
## white dot ("pinching"); the grip, held a moment, grabs the projector ("grab" at the grip position, "qc" = use the
## controllers' larger reach, Release Build 4).
func _quest_pointers() -> Array:
	var out: Array = []
	if quest == null:
		return out
	for side in ["left", "right"]:
		if not quest.tracked(side):
			continue
		var ray := quest.aim_ray(side)
		var trig: bool = _q.get("lt" if side == "left" else "rt", false)
		var grip: bool = _q.get("lg" if side == "left" else "rg", false)
		var gp := quest.grip_pos(side)
		out.append({"id": "qc_" + side, "is_hand": true, "tip": (ray["o"] as Vector3) + (ray["d"] as Vector3) * 0.03,
			"ray_o": ray["o"], "ray_d": ray["d"], "pinching": trig or grip, "click": trig, "pinch_pos": gp,
			"grab": grip and float(_grip_held[side]) >= GRIP_GRAB_DELAY, "grab_pos": gp, "qc": true})
	return out

## Pinch the projector with one hand to move it; pinch with both hands near it and pull to resize the hologram.
## Release Build 2: the Quest controllers' grips do the same ("grab" / "grab_pos" in their pointers).
func _projector_grab(pointers: Array, _delta: float) -> void:
	var pinching: Array = []
	for p in pointers:
		if p["is_hand"] and p.get("grab", p["pinching"]):
			pinching.append({"id": p["id"], "pinch_pos": p.get("grab_pos", p["pinch_pos"]), "qc": p.get("qc", false)})
	if _grab.is_empty():
		# a hand or controller whose laser is on a window doesn't grab the projector
		var free: Array = []
		for p in pinching:
			# (a Quest controller's grip never clicks a window, so its laser on a window doesn't matter - Release Build 4)
			if p["qc"] or not (save_win.is_aimed(p["id"]) or settings_win.is_aimed(p["id"]) or (console_win.visible and console_win.is_aimed(p["id"]))):
				free.append(p)
		if save_win.is_dragging() or settings_win.is_dragging() or console_win.is_dragging():
			free = []
		pinching = free
		if pinching.size() == 2:
			var a: Vector3 = pinching[0]["pinch_pos"]
			var b: Vector3 = pinching[1]["pinch_pos"]
			var mid := (a + b) * 0.5
			if mid.distance_to(holo.global_position + Vector3(0, 0.1, 0)) < PINCH_SCALE_REACH + a.distance_to(b) * 0.5:
				_grab = {"mode": "scale", "d0": maxf(a.distance_to(b), 0.05), "w0": holo.board_width}
		elif pinching.size() == 1 and holo.near_rotate_dot(pinching[0]["pinch_pos"]):
			if not _prev.get("_pinch_" + str(pinching[0]["id"]), false):
				var d0: Vector3 = (pinching[0]["pinch_pos"] as Vector3) - holo.global_position
				_grab = {"mode": "rotate", "id": pinching[0]["id"], "offset": holo.get_yaw() - atan2(d0.x, d0.z)}
		elif pinching.size() == 1 and _near_proj(pinching[0]):
			if not _prev.get("_pinch_" + str(pinching[0]["id"]), false):
				_grab = {"mode": "move", "id": pinching[0]["id"], "offset": holo.global_position - (pinching[0]["pinch_pos"] as Vector3)}
	else:
		if _grab["mode"] == "move":
			var p: Variant = null
			for q in pinching:
				if q["id"] == _grab["id"]:
					p = q
			if p == null:
				_grab = {}
				if settings["autoface"]:
					holo.face_player(camera.global_position)
				_toast_msg("Hologram placed")
			else:
				holo.global_position = (p["pinch_pos"] as Vector3) + (_grab["offset"] as Vector3)
		elif _grab["mode"] == "rotate":
			var rp: Variant = null
			for q in pinching:
				if q["id"] == _grab["id"]:
					rp = q
			if rp == null:
				_grab = {}
			else:
				var d: Vector3 = (rp["pinch_pos"] as Vector3) - holo.global_position
				holo.set_yaw(atan2(d.x, d.z) + float(_grab["offset"]))
		elif _grab["mode"] == "scale":
			if pinching.size() < 2:
				_grab = {}
				settings["board"] = holo.board_width
				_sync_settings_window()
			else:
				var d: float = (pinching[0]["pinch_pos"] as Vector3).distance_to(pinching[1]["pinch_pos"])
				holo.set_board_width(float(_grab["w0"]) * d / float(_grab["d0"]))
	var held_ids := {}
	for p in pinching:
		held_ids[p["id"]] = true
	for p in pointers:
		if p["is_hand"]:
			_prev["_pinch_" + str(p["id"])] = held_ids.has(p["id"]) or (p.get("grab", p["pinching"]) as bool)

## Release Build 2: is a Quest controller's laser on one of the windows (its trigger clicks the window, not the game)?
func _quest_on_window(pointers: Array) -> bool:
	for p in pointers:
		var id: String = p["id"]
		if id.begins_with("qc_") and (save_win.is_aimed(id) or settings_win.is_aimed(id) or (console_win.visible and console_win.is_aimed(id))):
			return true
	return false

## The Quest controllers started the game (true) or the gamepad did (false): Settings "Controller" follows.
func _set_quest_mode(on: bool) -> void:
	if quest_mode != on:
		quest_mode = on
		_sync_settings_window()

## Double tap both Quest grips (pressed together, let go quickly, twice) = the console. It opens only with Allow Cheats
## ON (_toggle_console says so otherwise).
var _grip_ok_start := false
func _grip_double(delta: float) -> void:
	var both: bool = _q.get("lg", false) and _q.get("rg", false)
	if both:
		if _grip_both_t < 0.0:
			_grip_both_t = 0.0
			_grip_ok_start = float(_grip_held["left"]) < 0.2 and float(_grip_held["right"]) < 0.2   # pressed together
		else:
			_grip_both_t += delta
	elif _grip_both_t >= 0.0:
		if _grip_ok_start and _grip_both_t < GRIP_TAP_MAX and _grab.is_empty():
			var now := Time.get_ticks_msec() / 1000.0
			if now - _grip_tap_last < GRIP_DOUBLE:
				_grip_tap_last = -10.0
				_toggle_console()
			else:
				_grip_tap_last = now
		_grip_both_t = -1.0

## Is a gamepad connected that you may be holding? Never while the Quest controllers are held (Release Build 3).
func _gamepad_held() -> bool:
	return (test_joypad or not Input.get_connected_joypads().is_empty()) and not (quest != null and quest.in_use())

## A hand pinch must be right at the projector; a Quest controller's grip (held in your palm, the controller around it)
## counts within Q_GRAB_REACH of the projector's middle (Release Build 4).
func _near_proj(p: Dictionary) -> bool:
	if p.get("qc", false):
		return _q_proj_dist(p["pinch_pos"]) < Q_GRAB_REACH
	return holo.near_projector(p["pinch_pos"])

## Distance from a point to the middle of the projector (it is ~7 cm tall; the lens is at its top).
func _q_proj_dist(p: Vector3) -> float:
	return p.distance_to(holo.to_global(Vector3(0, 0.04, 0)))

## Release Build 3 / 4: with the Quest controllers held, the projector (body AND blue lens) shows before the game starts,
## and during the game only while a controller is near it or grabbing it - so you see what you grab, and nothing else.
func _quest_projector(q_held: bool) -> void:
	var near := false
	if q_held:
		var reach := Q_NEAR_OFF if _q_near else Q_NEAR_ON
		for side in ["left", "right"]:
			if quest.tracked(side) and _q_proj_dist(quest.grip_pos(side)) < reach:
				near = true
		near = near or not _grab.is_empty()
	if near != _q_near:
		_q_near = near
		holo.set_reveal(near)
	if q_held and holo.is_game_on():
		holo.set_lens_visible(near)   # the blue dot too (with hands / the DualSense it stays as before)

func _on_window_selected(on: bool, w: FloatWindow) -> void:
	if not on:
		return
	if console_win.visible and w != console_win:
		w.set_selected(false)   # while cheats are on, only the cheats window can be selected
		return
	for other in [save_win, settings_win, console_win]:
		if other != w and (other as FloatWindow).selected:
			(other as FloatWindow).set_selected(false)

func _set_windows_shown(on: bool) -> void:
	windows_shown = on
	save_win.visible = on
	settings_win.visible = on
	if not on:
		if console_win.visible:
			_toggle_console()
		for w in [save_win, settings_win, console_win]:
			(w as FloatWindow).set_selected(false)

func _open_console() -> void:
	if not console_win.visible:
		_toggle_console()

## Cheats (console) on / off: when on it is THE selected window (locked: Cross deletes, R2 / pinching elsewhere don't
## let go) and the game gets no input; when off it lets go and the game gets the pad again.
func _toggle_console() -> void:
	if not console_win.visible and not settings.get("allow_cheats", false):
		_toast_msg("Cheats are off - turn on Allow Cheats in the Save / Load window")
		return
	console_win.visible = not console_win.visible
	if console_win.visible:
		if xr_active:
			console_win.place_near(camera.global_position, camera.global_basis, 0.0, 0.18, 0.7)
		else:
			_pin_windows()
		console_win.set_selected(true)
		console_win.locked = true
	else:
		console_win.locked = false
		console_win.set_selected(false)

func _on_console(line: String) -> void:
	var reply: String
	if line.strip_edges() == "snapshot":
		reply = _write_snapshot()
	else:
		reply = game.console(line)
	console_win.add_log(reply)
	_log_console("> " + line + "\n" + reply)

## Everything the console prints also goes to UndertaleAR/reports/console_log.txt (copy it off the headset).
func _log_console(t: String) -> void:
	if storage == null or storage.reports_dir == "":
		return
	var p := storage.reports_dir.path_join("console_log.txt")
	var f := FileAccess.open(p, FileAccess.READ_WRITE) if FileAccess.file_exists(p) else FileAccess.open(p, FileAccess.WRITE)
	if f:
		f.seek_end()
		f.store_string("[%s] %s\n" % [Time.get_datetime_string_from_system(), t])

## Snapshot: a text report of what is on screen right now - numbers and coarse maps, never the game's pictures.
## The runner's part (text drawing, fonts, layers, windows) + the app's part (what Godot's textures and panels hold).
func _write_snapshot() -> String:
	var out := PackedStringArray()
	out.append("UNDERTALE AR SNAPSHOT  %s" % Time.get_datetime_string_from_system())
	out.append("APP version %s, device %s, %s, renderer %s / %s, XR %s" % [ProjectSettings.get_setting("application/config/version", "?"),
		OS.get_model_name(), OS.get_name(), RenderingServer.get_current_rendering_driver_name(), RenderingServer.get_video_adapter_name(), str(get_viewport().use_xr)])
	out.append("APP display %d fps, game %.1f ms/frame (max %.1f), state %s, mode %s, opening %.2f, flat view %s" % [Engine.get_frames_per_second(),
		game.frame_ms, game.frame_ms_max, game.state, holo.mode(), holo.show_game, str(holo.flat_view)])
	out.append("SETTINGS " + str(settings))
	if not game.is_playing():
		out.append("(the game is not running - start it with both triggers and take the snapshot while the problem is on screen)")
	else:
		out.append(game.console("snapshot"))
		out.append("GAME " + game.console("global language") + ", " + game.console("global locale"))
		var cfg := storage.saves_dir.path_join("config.ini")
		out.append("GAME config.ini: " + (FileAccess.get_file_as_string(cfg).replace("\r", "").replace("\n", " | ") if FileAccess.file_exists(cfg) else "(none)"))
		# what Godot's own textures hold (they are what the headset draws)
		var names := ["floor", "figures", "top", "windows", "back"]
		var line := "GODOT TEXTURES:"
		for i in range(Game.PLANES):
			var img: Image = game.plane_tex[i].get_image()
			var n := 0
			if img:
				var d := img.get_data()
				for k in range(3, d.size(), 8):
					if d[k] > 0:
						n += 1
			line += " %s %s" % [names[i], ("%.1f%%" % (n * 200.0 / (320.0 * 240.0))) if img else "NO IMAGE"]
		out.append(line)
		var wimg: Image = game.plane_tex[Game.PL_WIN].get_image()
		var wraw: PackedByteArray = game.host.get_layer(Game.PL_WIN)
		for r in game.window_boxes:
			var in_tex := 0
			var in_raw := 0
			for y in range(r.position.y + 7, r.end.y - 7):
				for x in range(r.position.x + 7, r.end.x - 7):
					var i := (y * 320 + x) * 4
					if wraw[i + 3] > 0 and wraw[i] + wraw[i + 1] + wraw[i + 2] > 0:
						in_raw += 1
					if wimg:
						var c := wimg.get_pixel(x * wimg.get_width() / 320, y * wimg.get_height() / 240)
						if c.a > 0.0 and c.r + c.g + c.b > 0.0:
							in_tex += 1
			out.append("GODOT window %s: text pixels from the runner %d, in Godot's texture %d" % [str(r), in_raw, in_tex])
		var pv := 0
		for p in holo.panels:
			if p.visible:
				pv += 1
				var m: ShaderMaterial = p.material_override
				out.append("GODOT panel at %s size %s uv %s opacity %.2f" % [str(p.global_position), str((p.mesh as QuadMesh).size * p.scale.x),
					str(m.get_shader_parameter("uv_rect")), float(m.get_shader_parameter("opacity"))])
		out.append("GODOT panels visible %d of %d; planes visible: %s" % [pv, holo.panels.size(), str(holo.planes.map(func(q): return q.visible))])
	var text := "\n".join(out)
	var stamp := Time.get_datetime_string_from_system().replace(":", "-").replace("T", "_")
	var path := storage.reports_dir.path_join("snapshot_%s.txt" % stamp)
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return "Could not write the snapshot (%s)" % path
	f.store_string(text + "\n")
	f.close()
	_toast_msg("Snapshot saved")
	return "Snapshot saved: reports/snapshot_%s.txt (copy it with the installer: 'Copy reports from Quest', or over USB)" % stamp

func _on_joy_changed(device: int, connected: bool) -> void:
	_toast_msg(("Controller connected: " if connected else "Controller disconnected: ") + Input.get_joy_name(device))

func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_PAUSED or what == NOTIFICATION_APPLICATION_FOCUS_OUT:
		if game:
			game.set_app_paused(true)   # headset taken off / app in the background: the game and its sound wait
	elif what == NOTIFICATION_APPLICATION_RESUMED or what == NOTIFICATION_APPLICATION_FOCUS_IN:
		if game:
			game.set_app_paused(false)
	elif what == NOTIFICATION_WM_CLOSE_REQUEST or what == NOTIFICATION_EXIT_TREE:
		if game:
			game.stop()

# ------------------------------------------------------------------ status line, toasts

func _toast_msg(t: String) -> void:
	_toast = t
	_toast_t = 3.0

func _update_status(delta: float) -> void:
	if _toast_t > 0.0:
		_toast_t -= delta
	var lines: Array[String] = []
	if _error != "":
		lines.append(_error)
	elif _toast_t > 0.0:
		lines.append(_toast)
	var where: String = ("battle" if game.in_battle() else ("map" if game.on_map() else "title / menus")) if game.is_playing() else game.state
	var st := "game %.1f ms/frame (max %.1f)  |  display %d fps  |  %s" % [game.frame_ms, game.frame_ms_max, Engine.get_frames_per_second(), where]
	if settings.get("show_ms", false):
		lines.append(st)
	status_label.text = "\n".join(lines)
	if _frames % 15 == 0:
		settings_win.set_stats(st)
		settings_win.set_buttons(Gamepad.held_numbers())
		settings_win.set_other_input(last_other_input)

# ------------------------------------------------------------------ settings

func _load_settings() -> void:
	settings = DEFAULTS.duplicate()
	var cf := ConfigFile.new()
	if cf.load(SETTINGS_PATH) == OK:
		for k in DEFAULTS:
			settings[k] = cf.get_value("settings", k, DEFAULTS[k])

func _save_settings() -> void:
	var cf := ConfigFile.new()
	for k in settings:
		cf.set_value("settings", k, settings[k])
	cf.save(SETTINGS_PATH)

func _on_defaults() -> void:
	var gd: String = settings.get("pc_game_dir", "")
	settings = DEFAULTS.duplicate()
	settings["pc_game_dir"] = gd   # the PC test version keeps your Undertale folder
	_apply_settings()

## slider position (0..1) <-> real value
static func to_slider(key: String, v: Variant) -> Variant:
	match key:
		"board": return (float(v) - 0.2) / 1.0
		"depth": return float(v) / 0.05
		"ctrl": return (float(v) - 0.1) / 0.9
		"tilt": return float(v) / 80.0
		"scan": return float(v) / 0.36
		"wall_h": return (float(v) - 0.5) / 2.0
	return v

static func from_slider(key: String, t: float) -> Variant:
	match key:
		"board": return 0.2 + t * 1.0
		"depth": return t * 0.05
		"ctrl": return 0.1 + t * 0.9
		"tilt": return t * 80.0
		"scan": return t * 0.36
		"wall_h": return 0.5 + t * 2.0
	return t

func _labels() -> Dictionary:
	return {"volume": "%d%%" % int(round(settings["volume"] * 100)), "music": "%d%%" % int(round(settings["music"] * 100)),
		"sfx": "%d%%" % int(round(settings["sfx"] * 100)), "board": "%d cm" % int(round(settings["board"] * 100)),
		"depth": "%.1f cm" % (settings["depth"] * 100.0), "holo": "%d%%" % int(round(settings["holo"] * 100)),
		"pt": "%d%%" % int(round(settings["pt"] * 100)), "ctrl": "%d%%" % int(round(settings["ctrl"] * 100)),
		"tilt": "%d deg" % int(round(settings["tilt"])), "scan": ("OFF" if settings["scan"] < 0.005 else "%d%%" % int(round(settings["scan"] / 0.36 * 100))),
		"wall_h": "%d%%" % int(round(settings["wall_h"] * 100))}

func _sync_settings_window() -> void:
	var v := {}
	for k in settings:
		v[k] = to_slider(k, settings[k])
	v["xr_active"] = xr_active
	v["quest_ctrl"] = quest_mode   # the Quest controllers started the game: Controller locked on NONE
	settings_win.set_values(v, _labels())

func _on_setting(key: String, value: Variant) -> void:
	settings[key] = from_slider(key, value) if value is float else value
	_apply_settings(false)
	if key == "immersive" and xr_active:
		if _set_passthrough(not bool(settings["immersive"])):
			_place_all()
			_toast_msg("Immersive VR presentation enabled" if settings["immersive"] else "Mixed-reality tabletop restored")
		else:
			settings["immersive"] = not bool(settings["immersive"])
			_apply_settings(false)
	for k in _labels():
		settings_win.set_label(k, _labels()[k])

func _apply_settings(sync_window := true) -> void:
	holo.set_board_width(1.2 if xr_active and settings.get("immersive", false) else settings["board"])
	holo.layer_gap = 0.0   # Release: the Layer depth (3D) slider is gone - the layers lie flat together
	holo.holo = settings["holo"]
	holo.flat_view = not settings["layered"]
	holo.voxels = settings["voxels"]
	holo.tilt_deg = settings["tilt"]
	holo.auto_face = settings["autoface"]
	holo.scanlines = settings["scan"]
	game.set_positional(settings["sound3d"])
	game.set_voxels(settings["voxels"])
	holo.walls_on = settings["walls"]
	holo.wall_height = settings["wall_h"]
	game.set_walls(settings["walls"])
	game.set_layers(settings["layered"])
	_apply_volume()
	_update_pt_dim()
	if save_win:
		save_win.locked_quick = settings.get("lock_quick", true)
		if save_win.allow_cheats != settings.get("allow_cheats", false):
			save_win.allow_cheats = settings.get("allow_cheats", false)
			save_win.rebuild()
			if not save_win.allow_cheats and console_win != null and console_win.visible:
				_toggle_console()
	if sync_window:
		_sync_settings_window()

func _apply_volume() -> void:
	game.set_volume(settings["volume"], settings["music"], settings["sfx"])

# ------------------------------------------------------------------ passthrough

func _passthrough_supported() -> bool:
	if not xr_active:
		return false
	var iface := XRServer.find_interface("OpenXR")
	return iface != null and iface.get_supported_environment_blend_modes().has(XRInterface.XR_ENV_BLEND_MODE_ALPHA_BLEND)

func _set_passthrough(want: bool) -> bool:
	var iface := XRServer.find_interface("OpenXR")
	if iface == null or not iface.is_initialized():
		_toast_msg("OpenXR is not active")
		return false
	if want:
		if not _passthrough_supported():
			_toast_msg("Passthrough is not available on this headset")
			return false
		get_viewport().transparent_bg = true
		passthrough = iface.set_environment_blend_mode(XRInterface.XR_ENV_BLEND_MODE_ALPHA_BLEND)
		if not passthrough:
			get_viewport().transparent_bg = false
			_toast_msg("Passthrough could not start")
			return false
	else:
		if not iface.get_supported_environment_blend_modes().has(XRInterface.XR_ENV_BLEND_MODE_OPAQUE):
			_toast_msg("Opaque VR is not available on this headset")
			return false
		if not iface.set_environment_blend_mode(XRInterface.XR_ENV_BLEND_MODE_OPAQUE):
			_toast_msg("Immersive VR could not start")
			return false
		get_viewport().transparent_bg = false
		passthrough = false
	_update_pt_dim()
	return true

## A dark see-through sphere around your head dims your real room (Settings: passthrough brightness).
func _build_pt_dim() -> void:
	pt_dim_mat = StandardMaterial3D.new()
	pt_dim_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	pt_dim_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	pt_dim_mat.cull_mode = BaseMaterial3D.CULL_FRONT
	pt_dim_mat.depth_draw_mode = BaseMaterial3D.DEPTH_DRAW_DISABLED
	pt_dim_mat.render_priority = -128
	pt_dim_mat.albedo_color = Color(0, 0, 0, 0)
	var sm := SphereMesh.new()
	sm.radius = 30.0
	sm.height = 60.0
	sm.radial_segments = 16
	sm.rings = 8
	pt_dim = MeshInstance3D.new()
	pt_dim.name = "PassthroughDim"
	pt_dim.mesh = sm
	pt_dim.material_override = pt_dim_mat
	pt_dim.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	pt_dim.visible = false
	camera.add_child(pt_dim)

func _update_pt_dim() -> void:
	if pt_dim == null:
		return
	var a := 1.0 - clampf(float(settings.get("pt", 1.0)), 0.0, 1.0)
	pt_dim_mat.albedo_color = Color(0, 0, 0, a)
	pt_dim.visible = passthrough and a > 0.002

# ------------------------------------------------------------------ desktop test version (no headset)

## Desktop keys and mouse: ` = cheats console, F1 = show / hide the windows, F4 = full screen,
## right mouse button + move = turn around the hologram, mouse wheel = closer / farther.
func _desktop_input(event: InputEvent) -> void:
	var ed_on := editor != null and editor.visible
	# in the level editor the right button is the editor's: the middle button turns the 3D, and only beside the panel
	var turn_btn := MOUSE_BUTTON_MIDDLE if ed_on else MOUSE_BUTTON_RIGHT
	if event is InputEventMouseMotion and Input.is_mouse_button_pressed(turn_btn) and not (ed_on and editor.over_panel((event as InputEventMouseMotion).position) and not editor.mode3d):
		var rel := (event as InputEventMouseMotion).relative
		_orb_yaw -= rel.x * 0.005
		_orb_pitch = clampf(_orb_pitch + rel.y * 0.005, deg_to_rad(5.0), deg_to_rad(85.0))
		_orb_dirty = true
		return
	if event is InputEventMouseButton and event.pressed:
		var b := (event as InputEventMouseButton).button_index
		if (b == MOUSE_BUTTON_WHEEL_UP or b == MOUSE_BUTTON_WHEEL_DOWN) and ed_on and editor.over_panel((event as InputEventMouseButton).position):
			return
		if b == MOUSE_BUTTON_WHEEL_UP or b == MOUSE_BUTTON_WHEEL_DOWN:
			_orb_dist = clampf(_orb_dist * (0.9 if b == MOUSE_BUTTON_WHEEL_UP else 1.1), 0.25, 8.0)
			_orb_dirty = true
		return
	if not (event is InputEventKey and event.pressed):
		return
	var k := event as InputEventKey
	if k.keycode == KEY_QUOTELEFT:
		if not k.echo:
			_toggle_console()
		get_viewport().set_input_as_handled()
		return
	if console_win.visible:   # the console takes the typing while it is open
		if k.keycode in [KEY_BACKSPACE, KEY_ENTER, KEY_KP_ENTER, KEY_UP, KEY_DOWN]:
			console_win.key_special(k.keycode)
		elif k.keycode == KEY_ESCAPE:
			_toggle_console()
		elif k.unicode >= 32 and k.unicode < 127:
			console_win.key_text(char(k.unicode))
		get_viewport().set_input_as_handled()
		return
	if k.echo:
		return
	if k.keycode == KEY_F2:
		_toggle_editor()
		return
	if editor != null and editor.visible:
		return
	if k.keycode == KEY_F1:
		_set_windows_shown(not windows_shown)
	elif k.keycode == KEY_F4:
		var fs := DisplayServer.window_get_mode() == DisplayServer.WINDOW_MODE_FULLSCREEN
		DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED if fs else DisplayServer.WINDOW_MODE_FULLSCREEN)

## Where the camera circles: the middle of the hologram, a little above the projector.
func _orbit_target() -> Vector3:
	if editor != null and editor.visible and editor.mode3d and editor.model != null and editor.model.visible:
		return editor.model.global_position + _ed_pan
	return holo.global_position + Vector3(0, 0.12, 0) + (_ed_pan if editor == null else Vector3.ZERO)

var _ed_pan := Vector3.ZERO   # the 3D room view: the camera slid along the room (WASD / arrows)

## The editor's 3D view: slide the camera over the room (screen directions, flat).
func _editor_pan(d: Vector2) -> void:
	var r := camera.global_basis.x
	r.y = 0.0
	var f := -camera.global_basis.z
	f.y = 0.0
	_ed_pan += (r.normalized() * d.x - f.normalized() * d.y) * _orb_dist * 0.02
	_orb_dirty = true

## The editor switched 2D / 3D or built the 3D room: aim the camera (the whole room fits).
func _editor_view_changed() -> void:
	_ed_pan = Vector3.ZERO
	if editor.mode3d and editor.model != null and editor.model.visible:
		var ext := maxf(editor.room_size.x, editor.room_size.y) * editor.model.px
		_orb_dist = clampf(ext * 0.62, 0.5, 8.0)
		_orb_pitch = deg_to_rad(55.0)
	_orb_dirty = true

func _orbit_init() -> void:
	get_viewport().transparent_bg = false
	RenderingServer.set_default_clear_color(Color(0.07, 0.07, 0.09))   # no real room behind it on a PC screen
	get_viewport().size_changed.connect(func(): _orb_dirty = true)
	var d := camera.global_position - _orbit_target()
	_orb_dist = d.length()
	_orb_yaw = atan2(d.x, d.z)
	_orb_pitch = asin(clampf(d.y / maxf(_orb_dist, 0.01), -1.0, 1.0))
	_orb_dirty = true

## Put the camera on its circle, looking at the hologram; the windows stay where you see them (left, right, below).
func _orbit_apply() -> void:
	_orb_dirty = false
	var t := _orbit_target()
	var off := Vector3(sin(_orb_yaw) * cos(_orb_pitch), sin(_orb_pitch), cos(_orb_yaw) * cos(_orb_pitch)) * _orb_dist
	camera.global_position = t + off
	camera.look_at(t, Vector3.UP)
	# the level editor covers the left side: the hologram moves to the right part of the screen
	var vs := get_viewport().get_visible_rect().size
	camera.h_offset = -_orb_dist * tan(deg_to_rad(camera.fov) * 0.5) * vs.x / maxf(vs.y, 1.0) * editor.panel_frac() if (editor != null and editor.visible) else 0.0
	_pin_windows()

## Desktop: the windows lie flat on the screen like a game's menus - Save / Load top left, Settings on the right,
## the console in the middle - all at one distance, sized so Settings takes 3/4 of the screen's height.
func _pin_windows() -> void:
	var cp := camera.global_position
	var cb := camera.global_basis
	var vs := get_viewport().get_visible_rect().size
	var aspect := vs.x / maxf(vs.y, 1.0)
	var th := tan(deg_to_rad(camera.fov) * 0.5)
	var d := settings_win.H / (0.75 * 2.0 * th)
	var hh := d * th               # half the view's height / width at that distance
	var hw := hh * aspect
	var m := hh * 0.04
	var spots := [[save_win, -hw + save_win.W * 0.5 + m, hh - save_win.H * 0.5 - m, d],
		[settings_win, hw - settings_win.W * 0.5 - m, 0.0, d],
		[console_win, 0.0, 0.0, d * 0.98]]
	for sp in spots:
		var w: FloatWindow = sp[0]
		w.set_screen_mode(camera)
		if w.is_dragging():
			continue
		w.global_position = cp - cb.z * float(sp[3]) + cb.x * float(sp[1]) + cb.y * float(sp[2])
		w.face_camera(cp)

## Desktop: Undertale wasn't found where Steam / GOG put it - ask for its folder once (remembered in the settings).
func _ask_game_folder() -> void:
	holo.set_idle_text("Pick your Undertale folder (the one with data.win)")
	var fd := FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_DIR
	fd.access = FileDialog.ACCESS_FILESYSTEM
	fd.title = "Your Undertale folder (the one with data.win)"
	fd.use_native_dialog = true
	add_child(fd)
	fd.dir_selected.connect(func(d: String):
		fd.queue_free()
		if not Storage.is_undertale(d.path_join("data.win")):
			_toast_msg("No Undertale data.win in that folder")
			_ask_game_folder.call_deferred()
			return
		settings["pc_game_dir"] = d
		_save_settings()
		storage.pc_game_dir = d
		_error = ""
		holo.set_idle_text("Loading Undertale...")
		game.begin_loading(storage))
	fd.canceled.connect(func(): fd.queue_free())
	fd.popup_centered_ratio(0.7)

## F2: the level editor (PC test version). The game pauses (only its picture is drawn) and starts first if it isn't.
func _toggle_editor() -> void:
	if editor == null:
		editor = LevelEditor.new()
		editor.name = "LevelEditor"
		add_child(editor)
		editor.build(game, layouts, self, holo)
	if editor.visible:
		editor.close()
		_apply_volume()             # the game's sound comes back
		_set_windows_shown(true)
		_orb_dirty = true
		return
	if game.state == "idle":
		if not game.open_game():
			_toast_msg("The game isn't loaded")
			return
		holo.set_game_on(true)
		await get_tree().create_timer(0.5).timeout
	if not game.is_playing():
		return
	_set_windows_shown(false)
	game.set_volume(0.0, 0.0, 0.0)   # no game sound while editing (the paused game still plays its music otherwise)
	editor.open()
	_orb_dist = maxf(_orb_dist, 1.25)   # a bit farther: the whole hologram fits beside the editor
	_orb_dirty = true
