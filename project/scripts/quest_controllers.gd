class_name QuestControllers
extends Node3D
## Release Build 2: the Quest's own controllers (Quest 3 Touch Plus; Quest 2 / Pro Touch work the same way).
## Add as a child of the XROrigin3D. It
##   - reads both controllers through the OpenXR action map (openxr_action_map.tres, Oculus Touch profile):
##     triggers, grips, the left stick, A / B (right), X / Y (left), the left menu button
##   - gives each controller's laser (aim pose) and its grip position (grip pose)
## Release Build 3: no controller models (the "Quest model projection" was taken out - the game runs over the controllers).

const AIM_POSE := &"aim"
const GRIP_POSE := &"grip"
const PRESS := 0.6     # trigger / grip value that counts as pressed
const RELEASE := 0.4   # ... and back to released (no flicker)

var aim_l: XRController3D
var aim_r: XRController3D
var grip_l: XRController3D
var grip_r: XRController3D
var test_state: Dictionary = {}       # tests: replaces the real controllers (see read())
var _held := {}                        # hysteresis for the analog buttons

func build() -> void:
	aim_l = _ctrl("QuestAimL", &"left_hand", AIM_POSE)
	aim_r = _ctrl("QuestAimR", &"right_hand", AIM_POSE)
	grip_l = _ctrl("QuestGripL", &"left_hand", GRIP_POSE)
	grip_r = _ctrl("QuestGripR", &"right_hand", GRIP_POSE)


func _ctrl(n: String, tracker: StringName, pose: StringName) -> XRController3D:
	var c := XRController3D.new()
	c.name = n
	c.tracker = tracker
	c.pose = pose
	add_child(c)
	return c

# ------------------------------------------------------------------ input

## Is this controller being held and tracked? ("left" / "right")
func tracked(side: String) -> bool:
	if not test_state.is_empty():
		return test_state.get("tracked_" + side, false)
	var c := aim_l if side == "left" else aim_r
	return c != null and c.get_is_active() and c.get_has_tracking_data()

func in_use() -> bool:
	return tracked("left") or tracked("right")

## Raw state: {lt, rt, lg, rg (pressed bools), stick: Vector2 (left stick, y up = negative like a gamepad),
## a, b, x, y, menu}. Untracked controllers read as nothing pressed.
func read() -> Dictionary:
	if not test_state.is_empty():
		var t := {"lt": false, "rt": false, "lg": false, "rg": false, "stick": Vector2.ZERO,
			"a": false, "b": false, "x": false, "y": false, "menu": false}
		for k in t:
			if test_state.has(k):
				t[k] = test_state[k]
		return t
	var l := tracked("left")
	var r := tracked("right")
	var stick := aim_l.get_vector2(&"primary") if l else Vector2.ZERO
	return {
		"lt": _analog("lt", aim_l.get_float(&"trigger") if l else 0.0),
		"rt": _analog("rt", aim_r.get_float(&"trigger") if r else 0.0),
		"lg": _analog("lg", aim_l.get_float(&"grip") if l else 0.0),
		"rg": _analog("rg", aim_r.get_float(&"grip") if r else 0.0),
		"stick": Vector2(stick.x, -stick.y),   # OpenXR: up = +y; the game's gamepad code uses up = -y
		"a": r and aim_r.is_button_pressed(&"ax_button"),
		"b": r and aim_r.is_button_pressed(&"by_button"),
		"x": l and aim_l.is_button_pressed(&"ax_button"),
		"y": l and aim_l.is_button_pressed(&"by_button"),
		"menu": l and aim_l.is_button_pressed(&"menu_button"),
	}

func _analog(k: String, v: float) -> bool:
	var on: bool = _held.get(k, false)
	on = v > RELEASE if on else v > PRESS
	_held[k] = on
	return on

## World-space laser of one controller: {o, d} (from its aim pose, pointing forward).
func aim_ray(side: String) -> Dictionary:
	if test_state.has("aim_" + side):
		return test_state["aim_" + side]
	var c := aim_l if side == "left" else aim_r
	var xf := c.global_transform
	return {"o": xf.origin, "d": (-xf.basis.z).normalized()}

## World-space grip position (where your hand holds it).
func grip_pos(side: String) -> Vector3:
	if test_state.has("grip_" + side):
		return test_state["grip_" + side]
	return (grip_l if side == "left" else grip_r).global_position
