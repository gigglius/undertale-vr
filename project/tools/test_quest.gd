extends SceneTree
## Release Build 2 / 3: the Quest controllers, checked on the PC test version with pretend controllers
## (main.quest.test_state = what the buttons are doing, main.test_pointers = a controller's laser).
## What this can't check: the real headset (tracking, the real buttons through OpenXR, the controller models).
## Env: STATE=<.utqs>  OUT=<prefix for pictures>. Run with --nothread under xvfb.

var main
var fails := 0

func _initialize() -> void:
	_run()

func ok(cond: bool, what: String) -> void:
	print(("PASS  " if cond else "FAIL  ") + what)
	if not cond:
		fails += 1

func frames(n: int) -> void:
	for i in range(n):
		if main.game.is_playing():
			main.game.step(1)
		await process_frame

func secs(t: float) -> void:
	var end := Time.get_ticks_msec() + int(t * 1000.0)
	while Time.get_ticks_msec() < end:
		await frames(1)
	await frames(1)

func q(state: Dictionary) -> void:
	var s := {"tracked_left": true, "tracked_right": true,   # held, away from the projector unless a check says otherwise
		"grip_left": main.holo.to_global(Vector3(0.5, 0.3, 0.5)), "grip_right": main.holo.to_global(Vector3(-0.5, 0.3, 0.5))}
	s.merge(state, true)
	main.quest.test_state = s

func ctrl_text() -> String:
	for it in main.settings_win.items:
		if it["id"] == "ctrl_mode":
			return it["text"]
	return ""

func grip_tap() -> void:
	q({"lg": true, "rg": true})
	await secs(0.08)
	q({})
	await secs(0.12)

func shot(name: String) -> void:
	await frames(3)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + name + ".png")

func laser_at(id: String, target: Vector3, pinch: bool, click: bool, grab := false) -> Dictionary:
	var o: Vector3 = main.camera.global_position
	var d := (target - o).normalized()
	return {"id": id, "is_hand": true, "tip": o + d * 0.03, "ray_o": o, "ray_d": d, "pinching": pinch, "click": click,
		"pinch_pos": o + d * 0.2, "grab": grab, "grab_pos": o + d * 0.2}

## Release Build 4: the whole path as on the headset (pretend controller positions -> pointers -> grab -> projector),
## with the controller held the way a hand holds it: its grip point ~12 cm above the projector, not touching it.
func real_projector_checks() -> void:
	var h = main.holo
	var far_l: Vector3 = h.to_global(Vector3(0.5, 0.3, 0.5))
	var far_r: Vector3 = h.to_global(Vector3(-0.5, 0.3, 0.5))
	var fwd := Vector3(0, 0, -1)
	var st := {"grip_left": far_l, "grip_right": far_r, "aim_left": {"o": far_l, "d": fwd}, "aim_right": {"o": far_r, "d": fwd}}
	q(st)
	await secs(0.6)
	ok(h._proj_a < 0.05 and h._lens_a < 0.05, "game on, controllers far: projector AND blue dot hidden (%.2f / %.2f)" % [h._proj_a, h._lens_a])
	var over: Vector3 = h.to_global(Vector3(0.03, 0.16, 0.02))   # hand over the projector, 12 cm above its middle
	st["grip_left"] = over
	st["aim_left"] = {"o": over, "d": fwd}
	q(st)
	await secs(0.6)
	ok(h._proj_a > 0.95 and h._lens_a > 0.95, "a controller near it: projector and blue dot shown (%.2f / %.2f)" % [h._proj_a, h._lens_a])
	var hp0: Vector3 = h.global_position
	st["lg"] = true
	q(st)
	await secs(0.35)
	for i in range(12):
		var np: Vector3 = over + Vector3(0.01 * (i + 1), -0.005 * (i + 1), 0)
		st["grip_left"] = np
		st["aim_left"] = {"o": np, "d": fwd}
		q(st)
		await frames(1)
	var moved: Vector3 = h.global_position - hp0
	ok(moved.length() > 0.1, "grip held over the projector, hand moves 12 cm right and 6 cm down: it follows (%.3f m)" % moved.length())
	ok(absf(moved.x - 0.12) < 0.02 and absf(moved.y + 0.06) < 0.02, "it moves the same way as the hand (%.3f, %.3f)" % [moved.x, moved.y])
	st["lg"] = false
	q(st)
	await frames(3)
	var hp1: Vector3 = h.global_position
	st["grip_left"] = far_l
	st["aim_left"] = {"o": far_l, "d": fwd}
	q(st)
	await secs(0.6)
	ok(h.global_position.distance_to(hp1) < 0.0001, "let go: it stays where it was put")
	ok(h._proj_a < 0.05 and h._lens_a < 0.05, "controller away: hidden again, blue dot too (%.2f / %.2f)" % [h._proj_a, h._lens_a])
	# a grip far from the projector grabs nothing
	st["lg"] = true
	q(st)
	await secs(0.4)
	st["grip_left"] = far_l + Vector3(0.1, 0, 0)
	q(st)
	await frames(3)
	ok(h.global_position.distance_to(hp1) < 0.0001, "a grip far away moves nothing")
	st["lg"] = false
	q(st)
	await frames(2)
	h.global_position = hp0
	q({})
	await frames(2)

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	ok(main.quest != null, "the Quest controllers node exists")
	# Settings: no Controller size any more
	var has_ctrl_size := false
	for it in main.settings_win.items:
		if it["id"] == "ctrl":
			has_ctrl_size = true
	ok(not has_ctrl_size, "Settings has no Controller size slider")
	ok(ctrl_text().contains("PASSTHROUGH CUTOUT"), "before the Quest controllers start the game: gamepad choices (%s)" % ctrl_text())
	# before the game: projector and blue dot show with the Quest controllers held, even far away
	var hh = main.holo
	q({"grip_left": hh.to_global(Vector3(0.5, 0.3, 0.5)), "grip_right": hh.to_global(Vector3(-0.5, 0.3, 0.5))})
	await secs(1.8)
	ok(hh._proj_a > 0.95 and hh._lens_a > 0.95, "before the game, controllers far: projector and blue dot shown (%.2f / %.2f)" % [hh._proj_a, hh._lens_a])
	# both triggers start the game
	q({"lt": true})
	await frames(3)
	ok(g.state == "idle", "one trigger alone does not start the game")
	q({"lt": true, "rt": true})
	await frames(5)
	q({})
	await frames(5)
	ok(g.is_playing(), "both Quest triggers start the game")
	ok(main.quest_mode, "the Quest controllers started it: Quest mode")
	ok(ctrl_text().contains("NONE (locked: Quest controllers)"), "Settings Controller now: " + ctrl_text())
	main.settings_win._activate({"id": "ctrl_mode"})
	await frames(2)
	ok(ctrl_text().contains("NONE (locked: Quest controllers)") and main.settings.get("ctrl_mode", "") == "cutout",
		"the Controller button is locked; the gamepad's own choice is kept (%s)" % main.settings.get("ctrl_mode", ""))
	ok(main._ctrl_mode() == "none", "locked on NONE: no passthrough cutout")
	# a gamepad connected (pretend) + Quest controllers held = not holding the gamepad
	main.test_joypad = true
	await frames(1)
	ok(not main._gamepad_held(), "with the Quest controllers held, a connected gamepad doesn't count as held")
	main.quest.test_state = {}
	ok(main._gamepad_held(), "without them, the connected gamepad counts (as before)")
	main.test_joypad = false
	q({})
	await frames(1)
	await real_projector_checks()
	# the game's buttons
	for c in [[{"stick": Vector2(0, 1)}, Gamepad.K_DOWN, "left stick down = Down"], [{"stick": Vector2(0, -1)}, Gamepad.K_UP, "left stick up = Up"],
			[{"stick": Vector2(1, 0)}, Gamepad.K_RIGHT, "left stick right = Right"], [{"a": true}, Gamepad.K_Z, "A = Z"],
			[{"b": true}, Gamepad.K_X, "B = X"], [{"y": true}, Gamepad.K_C, "Y = C"]]:
		q(c[0])
		await frames(3)
		ok(main.last_game_keys & int(c[1]), "%s (keys %d)" % [c[2], main.last_game_keys])
		q({})
		await frames(3)
	# X: a short press does nothing to the game
	q({"x": true})
	await frames(3)
	ok(main.last_game_keys == 0, "X sends no key to the game")
	q({})
	await frames(6)
	ok(g.is_playing() and main.last_game_keys == 0, "a short X press: still playing, no menu key")
	# the left menu button hides / shows the windows
	q({"menu": true})
	await frames(2)
	q({})
	await frames(2)
	ok(not main.settings_win.visible and not main.save_win.visible, "left menu button hides the windows")
	q({"menu": true})
	await frames(2)
	q({})
	await frames(2)
	ok(main.settings_win.visible and main.save_win.visible, "left menu button shows them again")
	# double tap both grips = console, only with cheats allowed
	await grip_tap()
	await grip_tap()
	await frames(2)
	ok(not main.console_win.visible, "double grip tap with cheats OFF: no console")
	main.save_win._activate({"id": "cheats"})
	await secs(0.7)
	await grip_tap()
	await grip_tap()
	await frames(2)
	ok(main.console_win.visible, "double grip tap with cheats ON: the console opens")
	await shot("1_console")
	await secs(0.7)
	await grip_tap()
	await grip_tap()
	await frames(2)
	ok(not main.console_win.visible, "double grip tap again: the console closes")
	await secs(0.7)
	await grip_tap()
	await secs(0.8)
	await grip_tap()
	ok(not main.console_win.visible, "two taps too far apart: no console")
	main.save_win._activate({"id": "cheats"})
	# one long both-grips hold isn't a tap
	q({"lg": true, "rg": true})
	await secs(0.6)
	q({})
	await frames(2)
	q({"lg": true, "rg": true})
	await secs(0.6)
	q({})
	await frames(2)
	ok(not main.console_win.visible, "long grip holds are not taps")
	# grip on a window's white dot drags it; grip on the window itself doesn't click it
	# (pretend lasers carry the same ids as the controllers - so the pretend controllers are put down here)
	main.quest.test_state = {}
	var sw = main.settings_win
	var dot0: Vector3 = sw._dot.global_position
	var lp := laser_at("qc_left", sw.global_position, false, false)
	main.test_pointers = [lp]
	await frames(2)
	lp["pinching"] = true   # grip only
	await frames(3)
	ok(not sw.selected, "grip on the window body does not select / click it")
	lp["pinching"] = false
	await frames(2)
	var lp2 := laser_at("qc_left", dot0, false, false)
	main.test_pointers = [lp2]
	await frames(2)
	lp2["pinching"] = true
	await frames(2)
	ok(sw.is_dragging(), "grip on the white dot grabs the window")
	var off: Vector3 = main.camera.global_basis.x * -0.15
	var d2 := laser_at("qc_left", dot0 + off, true, false)
	lp2["ray_d"] = d2["ray_d"]
	await frames(4)
	var wmoved: float = sw._dot.global_position.distance_to(dot0)
	ok(wmoved > 0.08, "dragging the dot moves the window (%.3f m)" % wmoved)
	lp2["pinching"] = false
	await frames(3)
	ok(not sw.is_dragging(), "let go of the grip: the window stays")
	# the trigger on the dot drags too
	var dot1: Vector3 = sw._dot.global_position
	var lp3 := laser_at("qc_right", dot1, false, false)
	main.test_pointers = [lp3]
	await frames(2)
	lp3["pinching"] = true
	lp3["click"] = true
	await frames(2)
	ok(sw.is_dragging(), "trigger on the white dot grabs the window too")
	lp3["pinching"] = false
	lp3["click"] = false
	await frames(3)
	# the trigger clicks the window
	var lp4 := laser_at("qc_right", sw.global_position, false, false)
	main.test_pointers = [lp4]
	await frames(2)
	lp4["pinching"] = true
	lp4["click"] = true
	await frames(3)
	lp4["pinching"] = false
	lp4["click"] = false
	await frames(3)
	ok(sw.selected, "trigger on the window selects it (a click)")
	await shot("2_window")
	main.test_pointers = []
	sw.set_selected(false)
	await frames(2)
	# X held 5 seconds closes the game
	q({"x": true})
	await secs(2.0)
	ok(g.is_playing(), "X held 2 s: still playing")
	await secs(3.4)
	q({})
	await frames(5)
	ok(g.state == "idle", "X held 5 s closes the game (state %s)" % g.state)
	# the gamepad starting the game switches Settings back to the gamepad's choices
	main.quest.test_state = {}
	main.test_input = {"ltrig": true, "rtrig": true}
	await frames(4)
	main.test_input = {}
	await frames(4)
	ok(g.is_playing() and not main.quest_mode, "L2 + R2 starts it: gamepad mode again")
	ok(main._ctrl_mode() == "cutout", "gamepad mode: the saved Controller choice (cutout) is back")
	ok(ctrl_text().contains("PASSTHROUGH CUTOUT"), "Settings Controller back to: " + ctrl_text())
	print("QUEST TEST: %d failed" % fails)
	g.stop()
	quit(1 if fails else 0)
