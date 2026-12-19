class_name FloatWindow
extends Node3D
## A floating window in the Quest 3 style (as EmuQuest's options window):
##  - always turns toward you
##  - drag it by the white dot under it (pinch the dot, or aim at it and pinch; it follows the end of your laser;
##    Release Build 2: a Quest controller's trigger or grip does the same, and its trigger clicks)
##  - select it by pinching on it with your hand, or by aiming the held pad at it and pressing R2;
##    R2 again (or a pinch outside it) lets go. While selected, the pad's D-pad moves the highlight,
##    Cross = OK, Circle = back (Build 8).
##  - a laser line shows only while a hand or the pad aims at it
## Subclasses fill `items` in _build_items() and react in _activate() / _slider_changed().

signal selected_changed(on: bool)

const C_BG := Color(0.04, 0.05, 0.12, 0.96)
const C_ITEM := Color(0.12, 0.13, 0.30)
const C_FOCUS := Color(0.20, 0.52, 0.82)
const C_TEXT := Color(0.92, 0.94, 1.0)
const C_DIM := Color(0.55, 0.58, 0.75)
const C_CYAN := Color(0.35, 0.95, 1.0)
const C_ORANGE := Color(1.0, 0.6, 0.15)
const C_GOOD := Color(0.5, 1.0, 0.6)
const C_BAD := Color(1.0, 0.45, 0.4)
const AIM_MARGIN := 0.05
const AIM_MARGIN_V := 0.12
const DOT_GRAB_DIST := 0.10
const DOT_AIM_DIST := 0.07

var W := 0.70            # metres
var H := 0.52
var VW := 1000           # pixels drawn inside
var VH := 740
var title := "Window"
var selected := false
var placed := false
var trigger_consumed := false   # R2 was used by the window, not the game
var locked := false             # stays selected (the console while it is on): nothing lets go of it but closing it
var items: Array = []           # {id, kind: button|slider|info|key|row, rect: Rect2, text, enabled, value, color, size, data, scroll}
var list_rect := Rect2()        # items with scroll=true live in this area and scroll
var scroll := 0.0
var scroll_max := 0.0

var _sub: SubViewport
var _canvas: Control
var _panel: MeshInstance3D
var _glow: MeshInstance3D
var _dot: MeshInstance3D
var _dot_mat: StandardMaterial3D
var _lasers: Dictionary = {}
var _focus := -1
var _dirty := true
var _msg := ""
var _msg_col := C_TEXT
var _msg_t := 0.0
var _aimed: Dictionary = {}
var _prev_pinch: Dictionary = {}
var _prev_s: Dictionary = {}
var _drag_id := ""
var _drag_t := 0.0
var _drag_off := Vector3.ZERO
var _drag_want := Vector3.ZERO
var _slider_id := ""
var _touch: Dictionary = {}     # a pinch on the scrolling list: {id, start_px, start_scroll, moved, item}
var _repeat_t: Dictionary = {}
var _textures: Dictionary = {}

func build() -> void:
	_sub = SubViewport.new()
	_sub.size = Vector2i(VW, VH)
	_sub.disable_3d = true
	_sub.transparent_bg = false
	_sub.gui_disable_input = true
	_sub.render_target_update_mode = SubViewport.UPDATE_ONCE
	add_child(_sub)
	_canvas = Control.new()
	_canvas.size = Vector2(VW, VH)
	_sub.add_child(_canvas)
	var qm := QuadMesh.new()
	qm.size = Vector2(W, H)
	var pm := StandardMaterial3D.new()
	pm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	pm.albedo_texture = _sub.get_texture()
	pm.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
	_panel = MeshInstance3D.new()
	_panel.mesh = qm
	_panel.material_override = pm
	add_child(_panel)
	var gm := QuadMesh.new()
	gm.size = Vector2(W + 0.04, H + 0.04)
	var gmat := StandardMaterial3D.new()
	gmat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	gmat.albedo_color = C_CYAN
	_glow = MeshInstance3D.new()
	_glow.mesh = gm
	_glow.material_override = gmat
	_glow.position = Vector3(0, 0, -0.004)
	_glow.visible = false
	add_child(_glow)
	var dm := SphereMesh.new()
	dm.radius = 0.022
	dm.height = 0.044
	dm.radial_segments = 16
	dm.rings = 8
	_dot_mat = StandardMaterial3D.new()
	_dot_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_dot_mat.albedo_color = Color.WHITE
	_dot = MeshInstance3D.new()
	_dot.mesh = dm
	_dot.material_override = _dot_mat
	_dot.position = Vector3(0, -H * 0.5 - 0.05, 0.004)
	add_child(_dot)
	_build_items()
	_redraw()

# ------------------------------------------------------------------ for subclasses

func _build_items() -> void:
	pass

func _activate(_it: Dictionary) -> void:
	pass

func _slider_changed(_it: Dictionary, _t: float) -> void:
	pass

## Circle (cancel) while selected: by default it lets go of the window. Pages can go back instead (return true).
func _back() -> bool:
	return false

func _draw_extra() -> void:
	pass

## Text typed on a Bluetooth keyboard while this window is selected (console window).
func key_text(_ch: String) -> void:
	pass

func key_special(_code: int) -> void:
	pass

# ------------------------------------------------------------------ helpers

func rebuild() -> void:
	var keep_id: String = items[_focus]["id"] if _focus >= 0 and _focus < items.size() else ""
	items.clear()
	_build_items()
	_focus = -1
	for i in range(items.size()):
		if items[i]["id"] == keep_id and _interactive(items[i]):
			_focus = i
	if _focus < 0 and selected:
		_focus_first()
	_dirty = true

func add_item(id: String, kind: String, rect: Rect2, text := "", extra := {}) -> Dictionary:
	var it := {"id": id, "kind": kind, "rect": rect, "text": text, "enabled": true}
	it.merge(extra, true)
	items.append(it)
	return it

func show_message(m: String, good := true, secs := 2.5) -> void:
	_msg = m
	_msg_col = C_GOOD if good else C_BAD
	_msg_t = secs
	_dirty = true

func mark_dirty() -> void:
	_dirty = true

func focused_id() -> String:
	return items[_focus]["id"] if _focus >= 0 and _focus < items.size() else ""

func _interactive(it: Dictionary) -> bool:
	return it["kind"] in ["button", "slider", "key", "row"] and it.get("enabled", true)

func _focus_first() -> void:
	for i in range(items.size()):
		if _interactive(items[i]):
			_focus = i
			return

func _item_rect(it: Dictionary) -> Rect2:
	var r: Rect2 = it["rect"]
	if it.get("scroll", false):
		r.position.y -= scroll
	return r

func _item_at(px: Vector2) -> int:
	for i in range(items.size()):
		var it: Dictionary = items[i]
		if not _interactive(it):
			continue
		if it.get("scroll", false) and not list_rect.has_point(px):
			continue
		if _item_rect(it).has_point(px):
			return i
	return -1

func load_texture(path: String) -> Texture2D:
	if _textures.has(path):
		return _textures[path]
	var tex: Texture2D = null
	if FileAccess.file_exists(path):
		var img := Image.new()
		var bytes := FileAccess.get_file_as_bytes(path)
		var ok := img.load_bmp_from_buffer(bytes) if path.to_lower().ends_with(".bmp") else img.load_png_from_buffer(bytes)
		if ok == OK:
			tex = ImageTexture.create_from_image(img)
	_textures[path] = tex
	return tex

func forget_textures() -> void:
	_textures.clear()

# ------------------------------------------------------------------ placement

func place_near(cam_pos: Vector3, cam_basis: Basis, side: float, down := 0.12, dist := 0.8) -> void:
	var fwd := -cam_basis.z
	fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3(0, 0, -1)
	var right := fwd.cross(Vector3.UP)
	global_position = cam_pos + fwd * dist + right * side + Vector3(0.0, -down, 0.0)
	face_camera(cam_pos)
	placed = true

var screen_cam: Camera3D = null   # the PC test version: the window lies flat on your screen (turned like the camera)

## The PC test version: flat on the screen and always in front of the hologram (like a game's menu); the mouse cursor
## is the pointer, so no laser and no drag dot.
func set_screen_mode(cam: Camera3D) -> void:
	if screen_cam == cam:
		return
	screen_cam = cam
	var pm := _panel.material_override as StandardMaterial3D
	pm.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR   # shown small on a PC screen: no (stale) mipmaps, the text stays
	pm.no_depth_test = true
	pm.render_priority = 100
	var gmat := _glow.material_override as StandardMaterial3D
	gmat.no_depth_test = true
	gmat.render_priority = 99
	_dot.visible = false

func face_camera(cam_pos: Vector3) -> void:
	if screen_cam != null:
		global_basis = screen_cam.global_basis
		return
	var dir := cam_pos - global_position
	if dir.length() < 0.05 or absf(dir.normalized().dot(Vector3.UP)) > 0.98:
		return
	look_at(global_position - dir, Vector3.UP)

func set_selected(on: bool) -> void:
	if not on and locked:
		return
	if selected == on:
		return
	selected = on
	_glow.visible = on
	_slider_id = ""
	if on and _focus < 0:
		_focus_first()
	_dirty = true
	selected_changed.emit(on)

# ------------------------------------------------------------------ pointers

func hit(ray_o: Vector3, ray_d: Vector3) -> Dictionary:
	var n := global_basis.z
	var denom := ray_d.dot(n)
	if denom > -0.0001:
		return {}
	var t := (global_position - ray_o).dot(n) / denom
	if t < 0.02 or t > 8.0:
		return {}
	var p := ray_o + ray_d * t
	var lp := global_transform.affine_inverse() * p
	var inside := absf(lp.x) <= W * 0.5 and absf(lp.y) <= H * 0.5
	var near := absf(lp.x) <= W * 0.5 + AIM_MARGIN and absf(lp.y) <= H * 0.5 + AIM_MARGIN_V
	return {"point": p, "inside": inside, "near": near, "px": Vector2((lp.x / W + 0.5) * VW, (0.5 - lp.y / H) * VH)}

func _ray_point_dist(ray_o: Vector3, ray_d: Vector3, pt: Vector3) -> float:
	var to := pt - ray_o
	if to.dot(ray_d) < 0.0:
		return 99.0
	return to.cross(ray_d.normalized()).length()

func is_aimed(id: String) -> bool:
	return _aimed.get(id, false)

func any_aimed() -> bool:
	for k in _aimed:
		if _aimed[k]:
			return true
	return _drag_id != ""

func is_dragging() -> bool:
	return _drag_id != ""

## pointers: [{id, is_hand, tip, ray_o, ray_d, pinching, pinch_pos}] (world space). s: the actions (gamepad.gd).
var _refresh_frames := 0

func update(delta: float, pointers: Array, s: Dictionary, cam_pos: Vector3) -> void:
	if _refresh_frames > 0:
		_refresh_frames -= 1
		if _refresh_frames == 0:
			_sub.render_target_update_mode = SubViewport.UPDATE_ONCE
	if not visible:
		_hide_lasers()
		return
	if _drag_id == "":
		face_camera(cam_pos)
	if _msg_t > 0.0:
		_msg_t -= delta
		if _msg_t <= 0.0:
			_msg = ""
			_dirty = true
	var hits := {}
	for p in pointers:
		hits[p["id"]] = hit(p["ray_o"], p["ray_d"])
	_aimed.clear()
	for p in pointers:
		var h: Dictionary = hits[p["id"]]
		_aimed[p["id"]] = (not h.is_empty()) and h["near"]
	# R2 (the held pad only): select when the pad aims at the window or its dot; R2 again lets go
	if not s.get("rtrig", false):
		trigger_consumed = false
	var rt_rise: bool = s.get("rtrig", false) and not _prev_s.get("rtrig", false)
	if rt_rise:
		var padp: Variant = null
		for pp in pointers:
			if pp["id"] == "pad":
				padp = pp
		if selected:
			set_selected(false)
			trigger_consumed = true
		elif padp != null and _aimed.get("pad", false):
			set_selected(true)
			trigger_consumed = true
	var seen := {}
	for p in pointers:
		var id: String = p["id"]
		seen[id] = true
		var h2: Dictionary = hits[id]
		if not h2.is_empty() and h2["inside"] and _touch.is_empty():
			var idx := _item_at(h2["px"])
			if idx >= 0 and idx != _focus:
				_focus = idx
				_dirty = true
		if not p["is_hand"]:
			continue
		var pin: bool = p["pinching"]
		var was: bool = _prev_pinch.get(id, false)
		if pin and not was:
			var other := false
			for q in pointers:
				# two real hands pinching = resizing the projector, not a click (Quest controllers are never that)
				if q["id"] != id and q["is_hand"] and q["pinching"] and not q.has("click") and not p.has("click"):
					other = true
			if not other:
				_hand_pinch(p, h2)
		if was and not pin:
			if _touch.get("id", "") == id:
				_touch_end()
			if _slider_id == id:
				_slider_id = ""
			if _drag_id == id:
				_drag_id = ""
				_dot_mat.albedo_color = Color.WHITE
		if pin:
			if _touch.get("id", "") == id and not h2.is_empty():
				_touch_move(h2["px"])
			if _slider_id == id and not h2.is_empty():
				_slider_from_px(h2["px"])
			if _drag_id == id:
				var rd: Vector3 = (p["ray_d"] as Vector3).normalized()
				_drag_want = (p["ray_o"] as Vector3) + rd * _drag_t + _drag_off
		_prev_pinch[id] = pin
	for k in _prev_pinch.keys():
		if not seen.has(k):
			if _touch.get("id", "") == k:
				_touch = {}
			if _slider_id == k:
				_slider_id = ""
			if _drag_id == k:
				_drag_id = ""
				_dot_mat.albedo_color = Color.WHITE
			_prev_pinch.erase(k)
	if _drag_id != "":
		global_position += _drag_want - _dot.global_position
		face_camera(cam_pos)
		global_position += _drag_want - _dot.global_position
	_update_lasers(pointers, hits)
	if selected:
		_controller_nav(s, delta)
	_prev_s = {"confirm": s.get("confirm", false), "cancel": s.get("cancel", false), "rtrig": s.get("rtrig", false),
		"up": s.get("up", false), "down": s.get("down", false), "left": s.get("left", false), "right": s.get("right", false)}
	if _dirty:
		_dirty = false
		_redraw()

func _hand_pinch(p: Dictionary, h: Dictionary) -> void:
	var tip: Vector3 = p["pinch_pos"]
	if tip.distance_to(_dot.global_position) < DOT_GRAB_DIST or _ray_point_dist(p["ray_o"], p["ray_d"], _dot.global_position) < DOT_AIM_DIST:
		_drag_id = p["id"]
		var rd: Vector3 = (p["ray_d"] as Vector3).normalized()
		_drag_t = maxf(0.2, (_dot.global_position - (p["ray_o"] as Vector3)).dot(rd))
		_drag_off = _dot.global_position - ((p["ray_o"] as Vector3) + rd * _drag_t)
		_drag_want = _dot.global_position
		_dot_mat.albedo_color = C_ORANGE
		return
	if not p.get("click", true):
		return   # Release Build 2: a Quest controller's grip only drags the dot; clicking is its trigger
	if not h.is_empty() and h["inside"]:
		if not selected:
			set_selected(true)
		var px: Vector2 = h["px"]
		if list_rect.has_point(px) and scroll_max > 0.0:
			var idx := _item_at(px)
			_touch = {"id": p["id"], "start_px": px, "start_scroll": scroll, "moved": false, "item": idx}
			return
		_press_at(px, p["id"])
	elif selected and not (not h.is_empty() and h["near"]):
		set_selected(false)

func _press_at(px: Vector2, id: String) -> void:
	var idx := _item_at(px)
	if idx < 0:
		return
	_focus = idx
	var it: Dictionary = items[idx]
	if it["kind"] == "slider":
		_slider_id = id
		_slider_from_px(px)
	else:
		_activate(it)
	_dirty = true

func _touch_move(px: Vector2) -> void:
	var dy: float = px.y - (_touch["start_px"] as Vector2).y
	if absf(dy) > 12.0:
		_touch["moved"] = true
	if _touch["moved"]:
		_set_scroll(float(_touch["start_scroll"]) - dy)

func _touch_end() -> void:
	if not _touch.get("moved", true) and int(_touch.get("item", -1)) >= 0:
		var idx: int = _touch["item"]
		if idx < items.size():
			_focus = idx
			_activate(items[idx])
	_touch = {}
	_dirty = true

func _set_scroll(v: float) -> void:
	var nv := clampf(v, 0.0, scroll_max)
	if not is_equal_approx(nv, scroll):
		scroll = nv
		_dirty = true

func _ensure_visible() -> void:
	if _focus < 0 or _focus >= items.size():
		return
	var it: Dictionary = items[_focus]
	if not it.get("scroll", false):
		return
	var r: Rect2 = it["rect"]
	if r.position.y - scroll < list_rect.position.y:
		_set_scroll(r.position.y - list_rect.position.y)
	elif r.end.y - scroll > list_rect.end.y:
		_set_scroll(r.end.y - list_rect.end.y)

func _slider_from_px(px: Vector2) -> void:
	if _focus < 0:
		return
	var it: Dictionary = items[_focus]
	if it["kind"] != "slider":
		return
	var r: Rect2 = it["rect"]
	var bar := Rect2(r.position.x + r.size.x * 0.42, r.position.y, r.size.x * 0.40, r.size.y)
	var t := clampf((px.x - bar.position.x) / bar.size.x, 0.0, 1.0)
	it["value"] = t
	_slider_changed(it, t)
	_dirty = true

# ------------------------------------------------------------------ pad navigation (window selected)

func _repeat(key: String, down: bool, delta: float) -> bool:
	if not down:
		_repeat_t.erase(key)
		return false
	if not _repeat_t.has(key):
		_repeat_t[key] = -0.35
		return true
	_repeat_t[key] += delta
	if _repeat_t[key] >= 0.09:
		_repeat_t[key] = 0.0
		return true
	return false

func _controller_nav(s: Dictionary, delta: float) -> void:
	for dir in ["up", "down", "left", "right"]:
		if _repeat(dir, s.get(dir, false), delta):
			_nav(dir)
	if s.get("confirm", false) and not _prev_s.get("confirm", false) and _focus >= 0:
		var it: Dictionary = items[_focus]
		if it["kind"] != "slider":
			_activate(it)
			_dirty = true
	if s.get("cancel", false) and not _prev_s.get("cancel", false):
		if not _back():
			set_selected(false)

func _nav(dir: String) -> void:
	if _focus < 0:
		_focus_first()
		_dirty = true
		return
	var cur: Dictionary = items[_focus]
	if cur["kind"] == "slider" and (dir == "left" or dir == "right"):
		var t: float = clampf(float(cur.get("value", 0.0)) + (0.05 if dir == "right" else -0.05), 0.0, 1.0)
		cur["value"] = t
		_slider_changed(cur, t)
		_dirty = true
		return
	# the nearest interactive item in that direction
	var c: Vector2 = (cur["rect"] as Rect2).get_center()
	var v := {"up": Vector2(0, -1), "down": Vector2(0, 1), "left": Vector2(-1, 0), "right": Vector2(1, 0)}[dir] as Vector2
	var best := -1
	var best_d := 1e9
	for i in range(items.size()):
		if i == _focus or not _interactive(items[i]):
			continue
		var d: Vector2 = (items[i]["rect"] as Rect2).get_center() - c
		var along := d.dot(v)
		if along <= 4.0:
			continue
		var side := absf(d.dot(Vector2(v.y, v.x)))
		var score := along + side * 2.5
		if score < best_d:
			best_d = score
			best = i
	if best >= 0:
		_focus = best
		_ensure_visible()
		_dirty = true

# ------------------------------------------------------------------ drawing

func _rect(r: Rect2, c: Color, parent: Control = null) -> ColorRect:
	var cr := ColorRect.new()
	cr.position = r.position
	cr.size = r.size
	cr.color = c
	(parent if parent else _canvas).add_child(cr)
	return cr

func _text(t: String, r: Rect2, size: int, c: Color, align := HORIZONTAL_ALIGNMENT_CENTER, parent: Control = null) -> Label:
	var l := Label.new()
	l.text = t
	l.position = r.position
	l.size = r.size
	l.horizontal_alignment = align
	l.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	l.clip_text = true
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", c)
	(parent if parent else _canvas).add_child(l)
	return l

func _redraw() -> void:
	for ch in _canvas.get_children():
		ch.queue_free()
	_rect(Rect2(0, 0, VW, VH), C_BG)
	_text(title, Rect2(30, 10, VW - 60, 70), 44, C_CYAN)
	# the scrolling list is clipped to its area
	var clip: Control = null
	if list_rect.size.y > 0:
		clip = Control.new()
		clip.position = list_rect.position
		clip.size = list_rect.size
		clip.clip_contents = true
		_canvas.add_child(clip)
	for i in range(items.size()):
		var it: Dictionary = items[i]
		var sc: bool = it.get("scroll", false)
		var r := _item_rect(it)
		var parent: Control = null
		if sc and clip:
			r.position -= list_rect.position
			parent = clip
		var foc := i == _focus and selected
		var en: bool = it.get("enabled", true)
		match it["kind"]:
			"info":
				_text(it["text"], r, int(it.get("size", 30)), it.get("color", C_DIM), it.get("align", HORIZONTAL_ALIGNMENT_LEFT), parent)
			"button", "key", "row":
				_rect(r, C_FOCUS if foc else C_ITEM, parent)
				if it.has("thumb"):
					var tex := load_texture(it["thumb"])
					var tr := Rect2(r.position + Vector2(8, 6), Vector2((r.size.y - 12) * 4.0 / 3.0, r.size.y - 12))
					if tex:
						var trc := TextureRect.new()
						trc.texture = tex
						trc.position = tr.position
						trc.size = tr.size
						trc.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
						trc.stretch_mode = TextureRect.STRETCH_SCALE
						trc.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
						(parent if parent else _canvas).add_child(trc)
					else:
						_rect(tr, Color(0.06, 0.06, 0.1), parent)
					_text(it["text"], Rect2(tr.end.x + 18, r.position.y, r.size.x - tr.size.x - 30, r.size.y), int(it.get("size", 28)),
						C_TEXT if en else C_DIM, HORIZONTAL_ALIGNMENT_LEFT, parent)
				else:
					_text(it["text"], r, int(it.get("size", 32)), (it.get("color", C_TEXT) if en else C_DIM), HORIZONTAL_ALIGNMENT_CENTER, parent)
			"slider":
				_rect(r, C_FOCUS if foc else C_ITEM, parent)
				_text(it["text"], Rect2(r.position.x + 16, r.position.y, r.size.x * 0.40 - 16, r.size.y), 28, C_TEXT, HORIZONTAL_ALIGNMENT_LEFT, parent)
				var bar := Rect2(r.position.x + r.size.x * 0.42, r.position.y + r.size.y * 0.42, r.size.x * 0.40, r.size.y * 0.16)
				_rect(bar, Color(0.05, 0.05, 0.12), parent)
				var t: float = clampf(float(it.get("value", 0.0)), 0.0, 1.0)
				_rect(Rect2(bar.position, Vector2(bar.size.x * t, bar.size.y)), C_CYAN, parent)
				_rect(Rect2(bar.position.x + bar.size.x * t - 6, r.position.y + r.size.y * 0.2, 12, r.size.y * 0.6), Color.WHITE, parent)
				_text(str(it.get("value_text", "")), Rect2(r.position.x + r.size.x * 0.84, r.position.y, r.size.x * 0.16 - 10, r.size.y), 26, C_TEXT, HORIZONTAL_ALIGNMENT_RIGHT, parent)
	if scroll_max > 0.0 and list_rect.size.y > 0:
		var track := Rect2(list_rect.end.x + 8, list_rect.position.y, 10, list_rect.size.y)
		_rect(track, Color(0.1, 0.1, 0.2))
		var th := maxf(40.0, track.size.y * list_rect.size.y / (list_rect.size.y + scroll_max))
		var ty := track.position.y + (track.size.y - th) * (scroll / scroll_max)
		_rect(Rect2(track.position.x, ty, track.size.x, th), C_DIM)
	_draw_extra()
	if _msg != "":
		_rect(Rect2(40, VH - 74, VW - 80, 58), Color(0, 0, 0, 0.8))
		_text(_msg, Rect2(50, VH - 74, VW - 100, 58), 28, _msg_col)
	_sub.render_target_update_mode = SubViewport.UPDATE_ALWAYS   # a few frames: new letters reach the font texture first
	_refresh_frames = 4

# ------------------------------------------------------------------ lasers

func _laser(id: String) -> Dictionary:
	if not _lasers.has(id):
		var mat := StandardMaterial3D.new()
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_color = C_CYAN
		var cyl := CylinderMesh.new()
		cyl.top_radius = 1.0
		cyl.bottom_radius = 1.0
		cyl.height = 1.0
		cyl.radial_segments = 6
		cyl.rings = 0
		var line := MeshInstance3D.new()
		line.mesh = cyl
		line.material_override = mat
		line.top_level = true
		add_child(line)
		var sph := SphereMesh.new()
		sph.radius = 0.011
		sph.height = 0.022
		sph.radial_segments = 10
		sph.rings = 5
		var dot := MeshInstance3D.new()
		dot.mesh = sph
		dot.material_override = mat
		dot.top_level = true
		add_child(dot)
		_lasers[id] = {"line": line, "dot": dot, "mat": mat}
	return _lasers[id]

func _hide_lasers() -> void:
	for k in _lasers:
		(_lasers[k]["line"] as MeshInstance3D).visible = false
		(_lasers[k]["dot"] as MeshInstance3D).visible = false

func _update_lasers(pointers: Array, hits: Dictionary) -> void:
	if screen_cam != null:
		_hide_lasers()
		return
	var live := {}
	for p in pointers:
		var id: String = p["id"]
		live[id] = true
		var lz := _laser(id)
		var h: Dictionary = hits[id]
		var dragging: bool = _drag_id == id
		var aimed: bool = dragging or ((not h.is_empty()) and h["near"])
		(lz["line"] as MeshInstance3D).visible = aimed
		(lz["dot"] as MeshInstance3D).visible = aimed
		if not aimed:
			continue
		var a: Vector3 = p["tip"]
		var b: Vector3 = _dot.global_position if dragging else h["point"]
		var dir := b - a
		var blen := dir.length()
		if blen < 0.01:
			(lz["line"] as MeshInstance3D).visible = false
			continue
		var y := dir / blen
		var helper := Vector3.UP if absf(y.y) < 0.9 else Vector3.RIGHT
		var x := y.cross(helper).normalized()
		var z := x.cross(y)
		var th := 0.0025
		(lz["line"] as MeshInstance3D).global_transform = Transform3D(Basis(x * th, dir, z * th), (a + b) * 0.5)
		(lz["dot"] as MeshInstance3D).global_position = b
		var firing: bool = dragging or p["pinching"] or (id == "pad" and _prev_s.get("rtrig", false))
		(lz["mat"] as StandardMaterial3D).albedo_color = C_ORANGE if firing else C_CYAN
	for k in _lasers.keys():
		if not live.has(k):
			(_lasers[k]["line"] as MeshInstance3D).visible = false
			(_lasers[k]["dot"] as MeshInstance3D).visible = false
