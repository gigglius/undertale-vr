class_name SettingsWindow
extends FloatWindow
## Settings, in the same style as the Save / Load window. Values are 0..1 on the sliders; main.gd turns them into
## real sizes. "Save Changes" writes them to settings.cfg, "Back to Default" resets them.
## The bottom line shows the measured time the game needs per frame on this headset (it must stay under 33 ms: Undertale runs at 30 frames a second).

signal changed(key: String, value: Variant)
signal save_requested
signal defaults_requested

const SLIDERS := [
	["volume", "Volume"], ["music", "Music"], ["sfx", "Sounds"],
	["board", "Board size"], ["holo", "Hologram glow"],
	["pt", "Passthrough brightness"], ["tilt", "Map tilt"], ["scan", "Scanlines"],   # Release Build 2: no Controller size
	["wall_h", "Wall height"],
]

var values := {}          # key -> 0..1 (sliders) or bool (switches)
var labels := {}          # key -> text shown at the right of a slider
var stats := ""           # the measurement line
var buttons_text := "none"
var other_text := "none yet"
signal console_requested

func _init() -> void:
	title = "Settings"
	W = 0.66
	H = 1.12
	VW = 1000
	VH = 1720

func _build_items() -> void:
	var y := 96.0
	for s in SLIDERS:
		add_item(s[0], "slider", Rect2(40, y, 920, 72), s[1], {"value": float(values.get(s[0], 0.5)), "value_text": labels.get(s[0], "")})
		y += 80.0
	add_item("layered", "button", Rect2(40, y + 6, 450, 76), "View: " + ("LAYERS" if values.get("layered", true) else "FLAT PICTURE"), {"size": 30})
	add_item("fps", "button", Rect2(510, y + 6, 450, 76), "Frame time on screen: " + ("ON" if values.get("show_ms", false) else "OFF"), {"size": 30})
	y += 86.0
	if values.get("xr_active", false):
		add_item("immersive", "button", Rect2(40, y + 6, 920, 76),
			"Immersive VR (experimental): " + ("ON - opaque world" if values.get("immersive", false) else "OFF - passthrough"), {"size": 28})
		y += 86.0
	add_item("voxels", "button", Rect2(40, y + 6, 450, 76), "Figures: " + ("VOXEL BLOCKS" if values.get("voxels", true) else "FLAT SPRITES"), {"size": 30})
	add_item("walls", "button", Rect2(510, y + 6, 450, 76), "3D walls: " + ("ON" if values.get("walls", true) else "OFF"), {"size": 30})
	y += 96.0
	add_item("console", "button", Rect2(510, y + 6, 450, 76), "Open Console", {"size": 30})
	y += 96.0
	var ctext: String
	if values.get("quest_ctrl", false):
		# Release Build 3: the Quest controllers started the game - locked on none (the game runs over the controllers)
		ctext = "NONE (locked: Quest controllers)"
	else:
		var cm: String = values.get("ctrl_mode", "cutout")
		ctext = {"cutout": "PASSTHROUGH CUTOUT (your real hands and pad)",
			"none": "NONE (nothing while holding, glowing hands apart)"}.get(cm, "PASSTHROUGH CUTOUT (your real hands and pad)")
	add_item("ctrl_mode", "button", Rect2(40, y + 6, 920, 76), "Controller: " + ctext, {"size": 28})
	y += 96.0
	add_item("sound3d", "button", Rect2(40, y + 6, 920, 76), "Sound from the projector: " + ("ON" if values.get("sound3d", true) else "OFF (flat, in your head)"), {"size": 30})
	y += 96.0
	add_item("autoface", "button", Rect2(40, y + 6, 920, 76), "Face me automatically: " + ("ON" if values.get("autoface", true) else "OFF (turn it with the dot on its right)"), {"size": 30})
	y += 96.0
	add_item("save", "button", Rect2(40, y, 450, 76), "Save Changes", {"size": 30})
	add_item("default", "button", Rect2(510, y, 450, 76), "Back to Default", {"size": 30})
	y += 90.0
	add_item("buttons", "info", Rect2(40, y, 920, 40), "Controller buttons held now: " + buttons_text, {"size": 24, "align": HORIZONTAL_ALIGNMENT_CENTER})
	y += 40.0
	add_item("other", "info", Rect2(40, y, 920, 40), "Last other input (touchpad, keyboard): " + other_text, {"size": 24, "align": HORIZONTAL_ALIGNMENT_CENTER})
	y += 44.0
	add_item("stats", "info", Rect2(40, y, 920, 44), stats, {"size": 24, "align": HORIZONTAL_ALIGNMENT_CENTER})

func set_values(v: Dictionary, l: Dictionary) -> void:
	values = v.duplicate()
	labels = l.duplicate()
	rebuild()

func set_label(key: String, text: String) -> void:
	labels[key] = text
	for it in items:
		if it["id"] == key:
			it["value_text"] = text
	mark_dirty()

func set_stats(text: String) -> void:
	if text == stats:
		return
	stats = text
	for it in items:
		if it["id"] == "stats":
			it["text"] = text
	mark_dirty()

func set_buttons(text: String) -> void:
	if text == buttons_text:
		return
	buttons_text = text
	for it in items:
		if it["id"] == "buttons":
			it["text"] = "Controller buttons held now: " + text
	mark_dirty()

func set_other_input(text: String) -> void:
	if text == other_text:
		return
	other_text = text
	for it in items:
		if it["id"] == "other":
			it["text"] = "Last other input (touchpad, keyboard): " + text
	mark_dirty()

func _slider_changed(it: Dictionary, t: float) -> void:
	values[it["id"]] = t
	changed.emit(it["id"], t)

func _activate(it: Dictionary) -> void:
	match it["id"]:
		"immersive":
			values["immersive"] = not values.get("immersive", false)
			changed.emit("immersive", values["immersive"])
			rebuild()
		"layered":
			values["layered"] = not values.get("layered", true)
			changed.emit("layered", values["layered"])
			rebuild()
		"voxels":
			values["voxels"] = not values.get("voxels", true)
			changed.emit("voxels", values["voxels"])
			rebuild()
		"walls":
			values["walls"] = not values.get("walls", true)
			changed.emit("walls", values["walls"])
			rebuild()
		"fps":
			values["show_ms"] = not values.get("show_ms", false)
			changed.emit("show_ms", values["show_ms"])
			rebuild()
		"console":
			console_requested.emit()
		"ctrl_mode":
			if values.get("quest_ctrl", false):
				return   # Release Build 3: locked while the Quest controllers run the game
			var order := ["cutout", "none"]   # Build 17: no SNES controller ("virtual") mode
			var i := order.find(values.get("ctrl_mode", "cutout"))
			values["ctrl_mode"] = order[(i + 1) % order.size()]
			changed.emit("ctrl_mode", values["ctrl_mode"])
			rebuild()
		"sound3d":
			values["sound3d"] = not values.get("sound3d", true)
			changed.emit("sound3d", values["sound3d"])
			rebuild()
		"autoface":
			values["autoface"] = not values.get("autoface", true)
			changed.emit("autoface", values["autoface"])
			rebuild()
		"save":
			save_requested.emit()
			show_message("Settings saved")
		"default":
			defaults_requested.emit()
			show_message("Back to the default settings (press Save Changes to keep them)")
