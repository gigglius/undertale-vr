extends SceneTree
## Headless test of the DualSense -> Undertale key mapping (scripts/gamepad.gd).
## Run: godot --headless --script tools/test_gamepad.gd

var fails := 0

func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		fails += 1

func btn(list: Array) -> Dictionary:
	var d := {}
	for b in list:
		d[b] = true
	return d

func _initialize() -> void:
	var s := Gamepad.map_state(btn([JOY_BUTTON_A]), {})
	check(s["z"] and s["confirm"] and Gamepad.to_keys(s, false) == Gamepad.K_Z, "Cross / Xbox A = Z (confirm)")
	s = Gamepad.map_state(btn([JOY_BUTTON_B]), {})
	check(s["x"] and s["cancel"] and Gamepad.to_keys(s, false) == Gamepad.K_X, "Circle / Xbox B = X (cancel)")
	s = Gamepad.map_state(btn([JOY_BUTTON_Y]), {})
	check(Gamepad.to_keys(s, false) == Gamepad.K_C, "Triangle / Xbox Y = C (menu)")
	s = Gamepad.map_state(btn([JOY_BUTTON_X]), {})
	check(Gamepad.to_keys(s, false) == 0, "Square = nothing")
	check(Gamepad.is_nintendo("Nintendo Switch Pro Controller") and Gamepad.is_nintendo("Joy-Con (L/R)") and not Gamepad.is_nintendo("DualSense Wireless Controller") and not Gamepad.is_nintendo("Xbox Wireless Controller"), "Nintendo pads found by name")
	s = Gamepad.map_state(btn([JOY_BUTTON_START]), {})
	check(s["options"] and Gamepad.to_keys(s, false) == 0, "Options alone sends nothing to the game while held")
	check(Gamepad.to_keys(s, true) == Gamepad.K_C, "an Options tap = C")
	s = Gamepad.map_state(btn([JOY_BUTTON_DPAD_UP, JOY_BUTTON_DPAD_LEFT]), {})
	check(Gamepad.to_keys(s, false) == Gamepad.K_UP | Gamepad.K_LEFT, "D-pad up + left")
	s = Gamepad.map_state({}, {JOY_AXIS_LEFT_X: 0.9, JOY_AXIS_LEFT_Y: -0.1})
	check(Gamepad.to_keys(s, false) == Gamepad.K_RIGHT, "left stick right = right arrow")
	s = Gamepad.map_state(btn([JOY_BUTTON_DPAD_UP, JOY_BUTTON_DPAD_DOWN]), {})
	check(Gamepad.to_keys(s, false) & (Gamepad.K_UP | Gamepad.K_DOWN) == 0, "up + down at once cancel out")
	s = Gamepad.map_state({}, {JOY_AXIS_TRIGGER_LEFT: 1.0, JOY_AXIS_TRIGGER_RIGHT: 1.0})
	check(s["ltrig"] and s["rtrig"], "both triggers (axes)")
	s = Gamepad.map_state(btn([15, 16]), {})
	check(s["ltrig"] and s["rtrig"], "both triggers (Quest buttons 15 / 16)")
	check(Gamepad.to_keys(s, false) == 0, "triggers send nothing to the game")
	s = Gamepad.map_state(btn([JOY_BUTTON_START, JOY_BUTTON_RIGHT_SHOULDER, 16]), {})
	check(s["cheats"], "Options + R1 + R2 = cheats")
	s = Gamepad.map_state(btn([JOY_BUTTON_LEFT_STICK]), {})
	check(s["qsave"] and Gamepad.to_keys(s, false) == 0, "left stick click = quick save, not a game key")
	print("gamepad test: %d failed" % fails)
	quit(1 if fails else 0)
