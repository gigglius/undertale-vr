class_name Gamepad
extends RefCounted
## Bluetooth gamepad (the user's: PS5 DualSense; the Quest's own controllers are not used) -> Undertale's keys,
## by POSITION (like EarthBound AR):
##   Build 8 (Itamar): the official console layout -
##   Cross (bottom)  = Z      confirm: interact, advance dialogue, select, attack
##   Circle (right)  = X      cancel: back, skip dialogue
##   Triangle (top)  = C      menu: inventory / status
##   Square (left)   = nothing
##   Xbox: A = confirm, B = cancel, Y = menu (same places as Cross / Circle / Triangle).
##   Nintendo (Switch Pro, Joy-Con, 8BitDo in Switch mode): by the letters, like Undertale on the Switch -
##   A (right) = confirm, B (bottom) = cancel, X (top) = menu. Found by the controller's name (is_nintendo).
##   D-pad or left stick = arrow keys
##   Options: a short press = C (menu); HOLD 5 seconds = close the game (main.gd shows a ring on the projector)
##   L2 + R2 together while the projector is idle = start the game
## Extra: PS = show / hide the windows, left stick click = quick save, right stick click = quick load (both only when
## Quick Saves are unlocked in the Save / Load window), touchpad = console, Options + R1 + R2 = cheats on / off.
## Godot names buttons by the Xbox layout: JOY_BUTTON_A = bottom (Cross), B = right (Circle), X = left (Square),
## Y = top (Triangle). On the Quest the triggers arrive as buttons 15 (L2) / 16 (R2) and/or as trigger axes.

const DEAD := 0.5

# key bits for UndertaleHost.set_keys
const K_UP := 1
const K_DOWN := 2
const K_LEFT := 4
const K_RIGHT := 8
const K_Z := 16
const K_X := 32
const K_C := 64
const K_ENTER := 128
const K_SHIFT := 256
const K_CTRL := 512
const K_ESC := 1024

static func held_numbers() -> String:
	var out: Array[String] = []
	for dev in Input.get_connected_joypads():
		for b in range(0, 128):
			if Input.is_joy_button_pressed(dev, b):
				out.append(str(b))
	return ", ".join(out) if not out.is_empty() else "none"

## Nintendo pads have A on the right and B at the bottom (the other way round from Xbox / PlayStation).
static func is_nintendo(joy_name: String) -> bool:
	var n := joy_name.to_lower()
	for w in ["nintendo", "switch", "pro controller", "joy-con", "joycon"]:
		if n.contains(w):
			return true
	return false

static func read(device: int) -> Dictionary:
	var pressed := {}
	for b in range(0, 21):
		pressed[b] = Input.is_joy_button_pressed(device, b)
	if is_nintendo(Input.get_joy_name(device)):   # by the letters: A (right) confirms, B (bottom) cancels
		var a: bool = pressed[JOY_BUTTON_A]
		pressed[JOY_BUTTON_A] = pressed[JOY_BUTTON_B]
		pressed[JOY_BUTTON_B] = a
	var axes := {}
	for a in range(0, 6):
		axes[a] = Input.get_joy_axis(device, a)
	return map_state(pressed, axes)

## Pure function (tested in tools/test_gamepad.gd): raw buttons/axes in, actions out.
static func map_state(pressed: Dictionary, axes: Dictionary) -> Dictionary:
	var lx: float = axes.get(JOY_AXIS_LEFT_X, 0.0)
	var ly: float = axes.get(JOY_AXIS_LEFT_Y, 0.0)
	var tl: float = axes.get(JOY_AXIS_TRIGGER_LEFT, 0.0)
	var tr: float = axes.get(JOY_AXIS_TRIGGER_RIGHT, 0.0)
	var bottom: bool = pressed.get(JOY_BUTTON_A, false)   # Cross
	var right: bool = pressed.get(JOY_BUTTON_B, false)    # Circle
	var left: bool = pressed.get(JOY_BUTTON_X, false)     # Square
	var top: bool = pressed.get(JOY_BUTTON_Y, false)      # Triangle
	var s := {}
	s["up"] = pressed.get(JOY_BUTTON_DPAD_UP, false) or ly < -DEAD
	s["down"] = pressed.get(JOY_BUTTON_DPAD_DOWN, false) or ly > DEAD
	s["left"] = pressed.get(JOY_BUTTON_DPAD_LEFT, false) or lx < -DEAD
	s["right"] = pressed.get(JOY_BUTTON_DPAD_RIGHT, false) or lx > DEAD
	s["z"] = bottom   # Cross / Xbox A: confirm
	s["x"] = right    # Circle / Xbox B: cancel
	s["c"] = top      # Triangle / Xbox Y: menu
	var _unused_left := left
	s["options"] = pressed.get(JOY_BUTTON_START, false)
	s["ltrig"] = tl > DEAD or pressed.get(15, false)
	s["rtrig"] = tr > DEAD or pressed.get(16, false)     # R2 alone also selects a window the pad is aimed at
	s["r1"] = pressed.get(JOY_BUTTON_RIGHT_SHOULDER, false)
	s["qsave"] = pressed.get(JOY_BUTTON_LEFT_STICK, false)
	s["qload"] = pressed.get(JOY_BUTTON_RIGHT_STICK, false)
	s["console"] = pressed.get(JOY_BUTTON_TOUCHPAD, false)
	s["windows"] = pressed.get(JOY_BUTTON_GUIDE, false)  # PS button
	s["cheats"] = s["options"] and s["r1"] and s["rtrig"]
	# in the app's windows too: Cross = OK, Circle = back (Build 8)
	s["confirm"] = bottom
	s["cancel"] = right
	return s

## The key bits the game gets. menu_tap = Options was just tapped (a short press counts as C for a few frames).
static func to_keys(s: Dictionary, menu_tap: bool) -> int:
	var b := 0
	if s.get("up", false): b |= K_UP
	if s.get("down", false): b |= K_DOWN
	if s.get("left", false): b |= K_LEFT
	if s.get("right", false): b |= K_RIGHT
	if s.get("z", false): b |= K_Z
	if s.get("x", false): b |= K_X
	if s.get("c", false) or menu_tap: b |= K_C
	if (b & K_UP) and (b & K_DOWN): b &= ~(K_UP | K_DOWN)
	if (b & K_LEFT) and (b & K_RIGHT): b &= ~(K_LEFT | K_RIGHT)
	return b
