extends SceneTree
## Desktop test version check (real rendering under xvfb): the keyboard / mouse controls, driven by real input events.
## Env: STATE=<.utqs>  OUT=<prefix for pictures>. Run with --nothread.

var main
var fails := 0

func _initialize() -> void:
	_run()

func ok(cond: bool, what: String) -> void:
	print(("PASS  " if cond else "FAIL  ") + what)
	if not cond:
		fails += 1

func key(code: Key, down: bool, uni := 0) -> void:
	var e := InputEventKey.new()
	e.keycode = code
	e.physical_keycode = code
	e.pressed = down
	e.unicode = uni
	Input.parse_input_event(e)

func tap(code: Key, uni := 0) -> void:
	key(code, true, uni)
	await frames(2)
	key(code, false, uni)
	await frames(2)

func mouse_move(p: Vector2, rel := Vector2.ZERO) -> void:
	Input.warp_mouse(p)   # under xvfb the cursor itself must move (the app reads where it is)
	var e := InputEventMouseMotion.new()
	e.position = p
	e.global_position = p
	e.relative = rel
	e.button_mask = Input.get_mouse_button_mask()
	Input.parse_input_event(e)

func mouse_button(b: MouseButton, down: bool, p: Vector2) -> void:
	var e := InputEventMouseButton.new()
	e.button_index = b
	e.pressed = down
	e.position = p
	e.global_position = p
	Input.parse_input_event(e)

func frames(n: int) -> void:
	for i in range(n):
		if main.game.is_playing():
			main.game.step(1)
		await process_frame

func shot(name: String) -> void:
	await frames(3)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + name + ".png")

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	ok(not main.xr_active, "no headset: desktop mode")
	ok(main.holo.idle_label.text.contains("Z or Enter"), "idle text says Z or Enter: " + main.holo.idle_label.text)
	await tap(KEY_ENTER)
	await frames(5)
	ok(g.is_playing(), "Enter starts the game")
	var r = g.load_state(OS.get_environment("STATE"), "test")
	await frames(40)
	await shot("1_start")
	var cam0: Vector3 = main.camera.global_position
	# right button held + move = turn around the hologram
	var c := Vector2(640, 360)
	mouse_button(MOUSE_BUTTON_RIGHT, true, c)
	for i in range(20):
		mouse_move(c + Vector2(i * 15, 0), Vector2(15, 0))
		await frames(1)
	mouse_button(MOUSE_BUTTON_RIGHT, false, c + Vector2(300, 0))
	await frames(3)
	var cam1: Vector3 = main.camera.global_position
	var t: Vector3 = main._orbit_target()
	ok(cam0.distance_to(cam1) > 0.2 and absf(cam0.distance_to(t) - cam1.distance_to(t)) < 0.01, "right drag circles the hologram (moved %.2f m, same distance)" % cam0.distance_to(cam1))
	await shot("2_turned")
	# moving the mouse without the right button does not turn
	mouse_move(c, Vector2(-200, 0))
	await frames(3)
	ok(main.camera.global_position.distance_to(cam1) < 0.001, "plain mouse move does not turn")
	# wheel = closer
	var d0: float = main.camera.global_position.distance_to(t)
	for i in range(4):
		mouse_button(MOUSE_BUTTON_WHEEL_UP, true, c)
		mouse_button(MOUSE_BUTTON_WHEEL_UP, false, c)
		await frames(1)
	ok(main.camera.global_position.distance_to(t) < d0 * 0.8, "wheel up comes closer")
	await shot("3_closer")
	# arrow keys reach the game
	key(KEY_DOWN, true)
	await frames(3)
	ok(main.last_game_keys & Gamepad.K_DOWN, "Down arrow goes to the game")
	key(KEY_DOWN, false)
	await frames(2)
	# Release: cheats are OFF by default - ` does nothing until Allow Cheats is ON (Save / Load window)
	ok(not main.settings.get("allow_cheats", true), "cheats are off by default")
	await tap(KEY_QUOTELEFT, 96)
	ok(not main.console_win.visible, "` does not open the console while cheats are off")
	main.save_win._activate({"id": "cheats"})
	ok(main.settings.get("allow_cheats", false), "Allow Cheats ON (Save / Load window button)")
	# ` = cheats console; typing goes into it, not to the game
	await tap(KEY_QUOTELEFT, 96)
	ok(main.console_win.visible, "` opens the console")
	for ch in "god":
		await tap(OS.find_keycode_from_string(ch.to_upper()), ch.unicode_at(0))
	await tap(KEY_ENTER)
	var log_text: String = str(main.console_win.get("log_lines")) if main.console_win.get("log_lines") != null else ""
	print("console log: ", log_text.right(200))
	ok(main.last_game_keys == 0, "the game gets no keys while the console is open")
	await shot("4_console")
	await tap(KEY_QUOTELEFT, 96)
	ok(not main.console_win.visible, "` closes the console")
	await tap(KEY_QUOTELEFT, 96)
	main.save_win._activate({"id": "cheats"})
	ok(not main.console_win.visible and not main.settings.get("allow_cheats", true), "Allow Cheats OFF closes the open console")
	# the mouse clicks a window: aim at the settings window and click
	var sp: Vector2 = main.camera.unproject_position(main.settings_win.global_position)
	mouse_move(sp)
	await frames(2)
	mouse_button(MOUSE_BUTTON_LEFT, true, sp)
	await frames(3)
	mouse_button(MOUSE_BUTTON_LEFT, false, sp)
	await frames(3)
	ok(main.settings_win.selected, "left click on the settings window selects it (at %s)" % sp)
	await shot("5_click")
	# click on empty space lets go
	mouse_move(Vector2(640, 700))
	await frames(2)
	mouse_button(MOUSE_BUTTON_LEFT, true, Vector2(640, 700))
	await frames(3)
	mouse_button(MOUSE_BUTTON_LEFT, false, Vector2(640, 700))
	await frames(3)
	ok(not main.settings_win.selected, "click elsewhere lets go")
	# F1 hides / shows the windows
	await tap(KEY_F1)
	ok(not main.settings_win.visible, "F1 hides the windows")
	await tap(KEY_F1)
	ok(main.settings_win.visible, "F1 shows them again")
	print("DESKTOP TEST: %d failed" % fails)
	g.stop()
	quit(1 if fails else 0)
