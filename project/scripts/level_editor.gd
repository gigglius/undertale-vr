class_name LevelEditor
extends CanvasLayer
## Itamar's level editor (PC test version, F2). The game pauses and is muted.
##   2D view: left = the room as the game draws it (one camera view at a time, move with WASD / arrows), right = the
##            game's own 3D hologram, updating live
##   3D view: the WHOLE room as one 3D model (not only the game's camera), you draw on it directly
## Mouse: left = draw with the tool; right = on a character / object: Pop out / Flat / On the wall (Texture tool:
## right-drag places the texture); middle button drag = turn the 3D (2D map: move the view); wheel = closer / farther.
## Every change is saved at once to UndertaleAR/layout.json (next to the program) - send that file.

signal closed

const TOOLS := ["join", "stand", "raise", "lower", "upper", "black", "flat", "figure", "erase", "texture", "cleararea", "clearpx", "clearfill", "copier"]
const TOOL_NAMES := {"join": "Join walls", "stand": "Stand up", "raise": "Raise", "lower": "Lower", "upper": "Upper", "black": "Black", "flat": "Flat",
	"erase": "Erase", "texture": "Texture", "clearpx": "See-through: pixel", "clearfill": "See-through: fill", "clear": "See-through", "figure": "Pop out", "cleararea": "See-through: area", "copier": "Copier"}
const TOOL_HELP := {
	"join": "Join walls: LEFT-click one Stand up wall, then another - the gap between them becomes wall: same top and bottom, the left wall's bricks carried on.",
	"stand": "Stand up: drag over a wall's picture - it stands up from its bottom edge.",
	"raise": "Raise: drag an area - a box at the Height below, the picture on top.",
	"lower": "Lower: drag an area - it goes down by the Height below (water, pits).",
	"upper": "Upper: Lower the other way - drag an area, it goes UP by the Height below, its sides in Lower's shade.",
	"black": "Black: drag an area - it is recoloured black (stays flat; on a wall's front in 3D it paints the wall).",
	"flat": "Flat: drag an area - nothing stands up there.",
	"erase": "Erase: click a shape to remove it (Brush: drag over shapes).",
	"texture": "Texture: LEFT-drag over a picture to take it. RIGHT-drag an area to place it there (repeated). In the 3D room this works on wall fronts and box tops too; RIGHT-click a side to give the shape's sides the texture.",
	"figure": "Pop out: paint over part of the picture (Brush is easiest) - it stands up as a voxel figure, like the characters. Touching strokes are one figure, standing on its lowest row.",
	"cleararea": "See-through, area: LEFT-drag a rectangle (or Brush) - everything there disappears, the real room shows through.",
	"clearpx": "See-through, pixel: LEFT-drag - every pixel you touch disappears (floor, walls, background): the real room shows through.",
	"clearfill": "See-through, fill: LEFT-click - the whole patch of that one colour around it disappears (like a paint bucket).",
	"copier": "Copier (2D map): LEFT-drag a box. Drag its white handles to change it, drag the round handle above it to turn it, drag inside to move it. Copy takes the picture inside. Then move / turn it (or the 90° buttons) and LEFT-click outside the box to put it there. Esc = drop the box. A paste is part of the room's picture: Stand up over it makes it a wall."}
const MOVE_HELP := "  Hold RIGHT on a shape: WASD moves it (its picture goes with it), Up / Down arrows move it up / down, Q / E = a wall's depth, Z / C = spin a wall (Shift = 1°). The selected shape has white handles: LEFT-drag one to resize it; the Spin buttons turn it 90°."
const COLORS := {"stand": Color(1.0, 0.85, 0.1), "raise": Color(1.0, 0.5, 0.1), "lower": Color(0.2, 0.85, 1.0), "upper": Color(0.75, 0.55, 1.0), "join": Color(1.0, 0.95, 0.5),
	"black": Color(0.6, 0.6, 0.6), "flat": Color(0.3, 1.0, 0.4), "paint": Color(1.0, 0.3, 1.0), "clear": Color(0.8, 0.9, 1.0),
	"clearpx": Color(0.8, 0.9, 1.0), "clearfill": Color(0.8, 0.9, 1.0), "cleararea": Color(0.8, 0.9, 1.0), "figure": Color(1.0, 0.45, 0.7),
	"copier": Color(0.45, 1.0, 0.85)}
const DRAW_TOOLS := ["stand", "raise", "lower", "upper", "black", "flat", "figure", "cleararea"]
const VW := 320
const VH := 240

var game: Game
var layouts: RoomLayouts
var world: Node3D               # main: where the 3D room model goes
var holo: Hologram
var tool := "stand"
var brush := false
var brush_size := 8
var height := 14
var cur_tex: Array = []          # [x, y, w, h] room pixels
var room_name := ""
var room_size := Vector2i(320, 240)
var view := Vector2i.ZERO        # where the game's view is (room pixels)
var _want := Vector2i.ZERO
var mode3d := false
var model: RoomModel
var _pictures := {}              # room name -> Image of the whole room
var _capturing := false
var _drag_from := Vector2i(-1, -1)
var _drag_to := Vector2i(-1, -1)
var _drag_button := 0
var _last_brush := Vector2i(-99999, -99999)
var _pan_from := Vector2(-1, -1)
var _undo: Array = []
var _info_t := 0.0
var _all_rooms: PackedStringArray = []
var _obj_pick := ""
var _msg := ""
var _preview: MeshInstance3D
var _moving = null               # the shape being moved (right button held on it): WASD / Up-Down arrows
var _sel = null                  # the selected shape: handles on its corners / edges, left-drag one to resize
var _resizing := ""              # which handle is being dragged: "l" "r" "t" "b" or two of them ("tl"...)
var _handles: Array[MeshInstance3D] = []

var panel: PanelContainer
var map: Control
var room_list: ItemList
var search: LineEdit
var height_box: SpinBox
var brush_box: SpinBox
var shape_opt: OptionButton
var view_btn: Button
var status: Label
var help: Label
var tool_buttons := {}
var obj_menu: PopupMenu
var copier_row: HFlowContainer

func build(g: Game, l: RoomLayouts, w: Node3D, h: Hologram) -> void:
	game = g
	layouts = l
	world = w
	holo = h
	layer = 10
	panel = PanelContainer.new()
	panel.anchor_right = 0.56
	panel.anchor_bottom = 1.0
	panel.clip_contents = true
	panel.layout_direction = Control.LAYOUT_DIRECTION_LTR   # a right-to-left Windows (Hebrew) mirrored it onto the right side
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.05, 0.06, 0.12, 0.97)
	panel.add_theme_stylebox_override("panel", sb)
	add_child(panel)
	var v := VBoxContainer.new()
	v.add_theme_constant_override("separation", 6)
	panel.add_child(v)
	v.add_child(_label("LEVEL EDITOR    (F2 closes it - every change is saved at once)", true, Color(0.4, 0.95, 1.0)))
	var vr := HFlowContainer.new()
	v.add_child(vr)
	view_btn = Button.new()
	view_btn.text = "View: 2D map  (switch to 3D room)"
	view_btn.pressed.connect(func(): set_mode3d(not mode3d))
	vr.add_child(view_btn)
	var refresh := Button.new()
	refresh.text = "Retake the room's picture"
	refresh.pressed.connect(func():
		_pictures.erase(room_name)
		if mode3d:
			_show_model())
	vr.add_child(refresh)
	search = LineEdit.new()
	search.placeholder_text = "find a room (ruins, tundra, water, fire, castle...)"
	search.custom_minimum_size = Vector2(240, 0)
	search.text_changed.connect(func(_t): _fill_rooms())
	v.add_child(search)
	room_list = ItemList.new()
	room_list.custom_minimum_size = Vector2(0, 100)
	room_list.item_selected.connect(_on_room_pick)
	v.add_child(room_list)
	var tr := HFlowContainer.new()
	v.add_child(tr)
	var bg := ButtonGroup.new()
	for t in TOOLS:
		var b := Button.new()
		b.text = TOOL_NAMES[t]
		b.toggle_mode = true
		b.button_group = bg
		b.button_pressed = t == tool
		b.pressed.connect(_set_tool.bind(t))
		if COLORS.has(t):
			b.add_theme_color_override("font_color", COLORS[t])
			b.add_theme_color_override("font_pressed_color", COLORS[t])
		if t == "texture":
			b.add_theme_color_override("font_color", COLORS["paint"])
		tr.add_child(b)
		tool_buttons[t] = b
	var orow := HFlowContainer.new()
	v.add_child(orow)
	shape_opt = OptionButton.new()
	shape_opt.add_item("Rectangle")
	shape_opt.add_item("Brush")
	shape_opt.item_selected.connect(func(i): brush = i == 1)
	orow.add_child(shape_opt)
	orow.add_child(_label("Brush size"))
	brush_box = SpinBox.new()
	brush_box.min_value = 1
	brush_box.max_value = 40
	brush_box.value = brush_size
	brush_box.value_changed.connect(func(x): brush_size = int(x))
	orow.add_child(brush_box)
	orow.add_child(_label("Height / depth"))
	height_box = SpinBox.new()
	height_box.min_value = 1
	height_box.max_value = 200
	height_box.value = height
	height_box.value_changed.connect(func(x): height = int(x))
	orow.add_child(height_box)
	for b_ in [["Spin wall 90° left", -90.0], ["Spin wall 90° right", 90.0]]:   # 8.4: the selected Stand up wall
		var sb_ := Button.new()
		sb_.text = b_[0]
		sb_.pressed.connect(_spin_sel.bind(b_[1]))
		orow.add_child(sb_)
	var undo := Button.new()
	undo.text = "Undo (Ctrl+Z)"
	undo.pressed.connect(_undo_last)
	orow.add_child(undo)
	var imp := Button.new()
	imp.text = "Import rooms from a file"
	imp.pressed.connect(_import_dialog)
	orow.add_child(imp)
	var openf := Button.new()
	openf.text = "Open the file's folder"
	openf.pressed.connect(func(): OS.shell_open(layouts.path.get_base_dir()))
	orow.add_child(openf)
	copier_row = HFlowContainer.new()
	v.add_child(copier_row)
	for b_ in [["Copy", _cp_copy], ["Turn 90° left", _cp_turn.bind(-90.0)], ["Turn 90° right", _cp_turn.bind(90.0)], ["Drop the box (Esc)", _cp_drop]]:
		var cb := Button.new()
		cb.text = b_[0]
		cb.add_theme_color_override("font_color", COLORS["copier"])
		cb.pressed.connect(b_[1])
		copier_row.add_child(cb)
	copier_row.visible = false
	help = _label("", true)
	v.add_child(help)
	map = Control.new()
	map.size_flags_vertical = Control.SIZE_EXPAND_FILL
	map.clip_contents = true
	map.mouse_filter = Control.MOUSE_FILTER_STOP
	map.draw.connect(_draw_map)
	map.gui_input.connect(_map_input)
	v.add_child(map)
	status = _label("", true)
	v.add_child(status)
	v.add_child(_label("Right-click a shape and hold: WASD / Up-Down arrows move it.   Right-click a character / object (no shape there): Pop out, Flat or On the wall.   Middle mouse drag: turn the 3D (on the 2D map: move the view).   Wheel: closer / farther (on the 2D map: zoom).   WASD / arrows: move around the room (Shift = faster; in 3D they slide the camera).", true, Color(0.6, 0.65, 0.8)))
	obj_menu = PopupMenu.new()
	obj_menu.add_item("Pop out (3D)", 1)
	obj_menu.add_item("Flat", 2)
	obj_menu.add_item("On the wall", 3)
	obj_menu.add_item("Automatic (remove my choice)", 0)
	obj_menu.id_pressed.connect(_on_obj_mode)
	add_child(obj_menu)
	_no_key_focus(panel)
	_set_tool(tool)
	visible = false

## Buttons, the room list and the shape menu never hold the keyboard (only the text boxes do).
func _no_key_focus(n: Node) -> void:
	for c in n.get_children():
		if c is BaseButton or c is ItemList:
			(c as Control).focus_mode = Control.FOCUS_NONE
		_no_key_focus(c)

func _label(t: String, wrap := false, col := Color(-1, 0, 0)) -> Label:
	var l := Label.new()
	l.text = t
	if wrap:
		l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		l.custom_minimum_size = Vector2(10, 0)
	if col.r >= 0:
		l.add_theme_color_override("font_color", col)
	return l

func _typing() -> bool:
	return search.has_focus() or height_box.get_line_edit().has_focus() or brush_box.get_line_edit().has_focus()

## How much of the screen's width the panel takes (the 3D goes beside it).
func panel_frac() -> float:
	return 0.30 if mode3d else 0.56

func over_panel(pos: Vector2) -> bool:
	return visible and pos.x < get_viewport().get_visible_rect().size.x * panel_frac()

func open() -> void:
	visible = true
	game.console("edit on")
	_read_info()
	_want = view
	if _all_rooms.is_empty():
		for part in game.console("rooms").split(", "):
			var sp := part.strip_edges().split(" ", false)
			if sp.size() >= 2:
				_all_rooms.append(sp[1])
	_fill_rooms()
	if mode3d:
		_show_model()

func close() -> void:
	visible = false
	_hide_model()
	game.console("edit off")
	closed.emit()

func set_mode3d(on: bool) -> void:
	mode3d = on
	panel.anchor_right = panel_frac()
	map.visible = not on
	view_btn.text = "View: 3D room  (switch to 2D map)" if on else "View: 2D map  (switch to 3D room)"
	if on:
		_show_model()
	else:
		_hide_model()
	world.call("_editor_view_changed")

# ------------------------------------------------------------------ rooms

func _fill_rooms() -> void:
	room_list.clear()
	var f := search.text.strip_edges().to_lower()
	for n in _all_rooms:
		if f == "" or n.to_lower().contains(f):
			room_list.add_item(("* " if layouts.has_room(n) else "") + n)
			room_list.set_item_metadata(room_list.item_count - 1, n)

func _on_room_pick(i: int) -> void:
	var n: String = room_list.get_item_metadata(i)
	if n == room_name:
		return
	game.console("goto " + n)
	_want = Vector2i.ZERO
	game.console("edit view 0 0")
	await get_tree().create_timer(0.25).timeout
	_read_info()
	_want = view
	if mode3d:
		_show_model()

func _read_info() -> void:
	var sp := game.console("edit info").split(" ", false)
	if sp.size() >= 5:
		var was := room_name
		room_name = sp[0]
		room_size = Vector2i(int(sp[1]), int(sp[2]))
		view = Vector2i(int(sp[3]), int(sp[4]))
		if was != room_name:
			_undo.clear()
			if cur_tex.size() == 4 and was != "":   # 8.6: a texture belongs to its room - never carried into another one
				cur_tex = []
				_msg = "New room: take a texture here before using one (the last one was from %s)" % was
			map.queue_redraw()

func _set_tool(t: String) -> void:
	tool = t
	if tool_buttons.has(t):
		(tool_buttons[t] as Button).set_pressed_no_signal(true)
	help.text = TOOL_HELP[t] + ("" if t in ["texture", "copier"] else MOVE_HELP)
	copier_row.visible = t == "copier"
	if t != "copier":
		_cp_drop()
	map.queue_redraw()

# ------------------------------------------------------------------ the 3D room

## The whole room's picture: the game's view put over each part of the room in turn.
func _capture_room() -> Image:
	if _pictures.has(room_name):
		return _pictures[room_name]
	_capturing = true
	_msg = "Taking the room's picture..."
	var img := Image.create(room_size.x, room_size.y, false, Image.FORMAT_RGBA8)
	var xs: Array[int] = []
	var x := 0
	while true:
		xs.append(mini(x, maxi(0, room_size.x - VW)))
		if x + VW >= room_size.x:
			break
		x += VW
	var ys: Array[int] = []
	var y := 0
	while true:
		ys.append(mini(y, maxi(0, room_size.y - VH)))
		if y + VH >= room_size.y:
			break
		y += VH
	for ty in ys:
		for tx in xs:
			game.console("edit view %d %d" % [tx, ty])
			var s0 := game.serial
			var t0 := Time.get_ticks_msec()
			while game.serial < s0 + 2 and Time.get_ticks_msec() - t0 < 2000:
				await get_tree().process_frame
			var part := game.frame_tex.get_image()
			part.convert(Image.FORMAT_RGBA8)
			img.blit_rect(part, Rect2i(0, 0, mini(VW, room_size.x - tx), mini(VH, room_size.y - ty)), Vector2i(tx, ty))
	game.console("edit view %d %d" % [_want.x, _want.y])
	_pictures[room_name] = img
	_capturing = false
	_msg = ""
	return img

func _show_model() -> void:
	if model == null:
		model = RoomModel.new()
		model.name = "EditorRoom"
		world.add_child(model)
		_preview = MeshInstance3D.new()
		var pm := StandardMaterial3D.new()
		pm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		pm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		pm.albedo_color = Color(1, 1, 1, 0.35)
		pm.no_depth_test = true
		_preview.material_override = pm
		_preview.mesh = BoxMesh.new()
		_preview.visible = false
		model.add_child(_preview)
		model.visible = false
	var r := room_name
	var img := await _capture_room()
	if r != room_name or not mode3d:
		return
	model.picture = img
	model.view_pic = _with_pastes(img)
	model.room_size = room_size
	model.px = holo.board_width / 320.0
	model.height_scale = float(world.get("settings").get("wall_h", 1.25))
	model.global_position = holo.global_position + Vector3(0, 0.02, 0)
	model.global_basis = Basis(Vector3.UP, holo.get_yaw())
	model.visible = true
	holo.visible = false
	_rebuild_model()
	world.call("_editor_view_changed")

func _hide_model() -> void:
	if model:
		model.visible = false
	holo.visible = true

func _rebuild_model() -> void:
	if model and model.visible:
		if _pictures.has(room_name):
			model.picture = _pictures[room_name]               # the original: textures come from it (8.6)
			model.view_pic = _with_pastes(_pictures[room_name])   # 8.3: the Copier's pastes in the 3D room too
		model.rebuild(layouts.rooms.get(room_name, {}).get("shapes", []))

## The room's picture with the Copier's pastes put in (the same sums as the runner's layout_paint).
func _with_pastes(img: Image) -> Image:
	var shapes: Array = layouts.rooms.get(room_name, {}).get("shapes", [])
	var any := false
	for s in shapes:
		any = any or s.has("copy")
	if not any:
		return img
	var out := img.duplicate() as Image
	for s in shapes:
		if not s.has("copy"):
			continue
		var c: Array = s["copy"]
		var hw := float(c[0]) * 0.5
		var hh := float(c[1]) * 0.5
		var ad := deg_to_rad(float(c[3]))
		var as_ := deg_to_rad(float(c[2]))
		for y in range(int(s["y"]), int(s["y"]) + int(s["h"])):
			for x in range(int(s["x"]), int(s["x"]) + int(s["w"])):
				if x < 0 or y < 0 or x >= out.get_width() or y >= out.get_height():
					continue
				var l := (Vector2(x + 0.5, y + 0.5) - Vector2(c[6], c[7])).rotated(-ad)
				if l.x < -hw or l.x >= hw or l.y < -hh or l.y >= hh:
					continue
				var sp := (Vector2(c[4], c[5]) + l.rotated(as_)).floor()
				if sp.x < 0 or sp.y < 0 or sp.x >= img.get_width() or sp.y >= img.get_height():
					continue
				out.set_pixel(x, y, img.get_pixel(int(sp.x), int(sp.y)))
	return out

## Mouse on the screen -> room pixel on the 3D room's floor (null if it misses).
func _room_at_screen(pos: Vector2) -> Variant:
	var cam := get_viewport().get_camera_3d()
	if cam == null or model == null:
		return null
	var inv := model.global_transform.affine_inverse()
	var o := inv * cam.project_ray_origin(pos)
	var d := inv.basis * cam.project_ray_normal(pos)
	if absf(d.y) < 0.0001:
		return null
	var t := -o.y / d.y
	if t <= 0.0:
		return null
	var p := model.room_of(o + d * t)
	return Vector2i(floori(p.x), floori(p.y))

var _face := {}      # the Texture tool on a standing face (3D): the face being dragged over

func _ray_local(pos: Vector2) -> Array:
	var cam := get_viewport().get_camera_3d()
	var inv := model.global_transform.affine_inverse()
	return [inv * cam.project_ray_origin(pos), inv.basis * cam.project_ray_normal(pos)]

## Every tool you drag with, in the 3D room, on a wall front / a box top / a Pop out figure: the same as on the
## floor, on that face's own picture. Texture on a side: RIGHT = the shape's sides get the texture.
func _texture_3d(ev: InputEvent) -> bool:
	if tool not in DRAW_TOOLS and tool not in ["texture", "erase", "clearpx", "clearfill"]:
		return false
	if ev is InputEventMouseButton:
		var mb := ev as InputEventMouseButton
		if mb.button_index != MOUSE_BUTTON_LEFT and mb.button_index != MOUSE_BUTTON_RIGHT:
			return false
		var rl := _ray_local(mb.position)
		if mb.pressed:
			var shapes: Array = layouts.rooms.get(room_name, {}).get("shapes", [])
			var hit := model.pick(rl[0], rl[1], shapes)
			if hit.is_empty():
				return false
			var cam := get_viewport().get_camera_3d()
			var fl: Variant = _room_at_screen(mb.position)
			if fl != null and hit["shape"]["type"] == "lower" and Rect2i(int(hit["shape"]["x"]), int(hit["shape"]["y"]), int(hit["shape"]["w"]), int(hit["shape"]["h"])).has_point(fl):
				fl = null   # looking into a Lower: its opening is not floor
			if fl != null:   # the floor nearer than the shape: the floor's
				var fp := model.global_transform * model.at(fl.x, fl.y)
				var hp: Vector3 = model.global_transform * ((rl[0] as Vector3) + (rl[1] as Vector3) * float(hit["t"]))
				if cam.global_position.distance_to(fp) < cam.global_position.distance_to(hp) - 0.0001:
					return false
			if hit["face"] == "side":
				if tool != "texture":
					return false
				if mb.button_index == MOUSE_BUTTON_RIGHT and cur_tex.size() == 4:
					_change()
					hit["shape"]["tex"] = cur_tex.duplicate()
					_commit("texture given to the sides of the %s shape" % TOOL_NAMES.get(hit["shape"]["type"], hit["shape"]["type"]))
				elif mb.button_index == MOUSE_BUTTON_RIGHT:
					_msg = "Take a texture first: left-drag over a picture"
				return true
			var p0: Variant = model.face_pixel(hit, rl[0], rl[1])
			if p0 == null:
				return false
			if mb.button_index == MOUSE_BUTTON_RIGHT and tool != "texture":
				return false   # right on a shape: moving it / the object menu, as always
			if tool == "texture":
				_face = hit
				_drag_from = p0
				_drag_to = p0
				_drag_button = mb.button_index
				return true
			_face = hit
			_press(p0, mb.button_index)   # the tool as on the floor, on this face's picture
			return true
		if _face.is_empty():
			return false
		var p1: Variant = model.face_pixel(_face, rl[0], rl[1])
		_face = {}
		if p1 == null:
			_drag_from = Vector2i(-1, -1)
			return true
		_release(p1, mb.button_index)
		return true
	if ev is InputEventMouseMotion and not _face.is_empty():
		var rl2 := _ray_local((ev as InputEventMouseMotion).position)
		var p2: Variant = model.face_pixel(_face, rl2[0], rl2[1])
		if p2 != null:
			if tool == "texture":
				_drag_to = p2
			else:
				_motion(p2)
		return true
	return false

func _unhandled_input(ev: InputEvent) -> void:
	if not visible or not mode3d or model == null or not model.visible or _capturing:
		return
	if tool == "join" and ev is InputEventMouseButton and (ev as InputEventMouseButton).pressed and (ev as InputEventMouseButton).button_index == MOUSE_BUTTON_LEFT:
		var rl := _ray_local((ev as InputEventMouseButton).position)
		var hit := model.pick(rl[0], rl[1], layouts.rooms.get(room_name, {}).get("shapes", []))
		_join_click(hit.get("shape", null) if not hit.is_empty() else null)
		get_viewport().set_input_as_handled()
		return
	if _texture_3d(ev):
		get_viewport().set_input_as_handled()
		return
	if ev is InputEventMouseButton:
		var mb := ev as InputEventMouseButton
		if mb.button_index != MOUSE_BUTTON_LEFT and mb.button_index != MOUSE_BUTTON_RIGHT:
			return
		var p: Variant = _room_at_screen(mb.position)
		if p == null:
			return
		if mb.pressed:
			_press(p, mb.button_index)
		else:
			_release(p, mb.button_index)
		get_viewport().set_input_as_handled()
	elif ev is InputEventMouseMotion and _drag_from != Vector2i(-1, -1):
		var p2: Variant = _room_at_screen((ev as InputEventMouseMotion).position)
		if p2 != null:
			_motion(p2)

func _update_preview() -> void:
	if _preview == null:
		return
	_update_handles()
	if not mode3d or ((_drag_from == Vector2i(-1, -1) or brush) and _moving == null):
		_preview.visible = false
		return
	var r := _rect_of(_drag_from, _drag_to)
	if _moving != null:
		r = Rect2i(int(_moving["x"]), int(_moving["y"]), int(_moving["w"]), int(_moving["h"]))
	var a := model.at(r.position.x, r.position.y)
	var b := model.at(r.end.x, r.end.y)
	(_preview.mesh as BoxMesh).size = Vector3(absf(b.x - a.x), 0.004, absf(b.z - a.z))
	_preview.position = (a + b) * 0.5 + Vector3(0, 0.003, 0)
	var c: Color = COLORS.get(tool, Color.WHITE)
	if tool == "texture":
		c = COLORS["paint"]
	if _moving != null:
		c = Color.WHITE
	(_preview.material_override as StandardMaterial3D).albedo_color = Color(c, 0.45)
	_preview.visible = true

func _update_handles() -> void:
	var show: bool = mode3d and model != null and model.visible and _sel != null and (layouts.rooms.get(room_name, {}).get("shapes", []) as Array).has(_sel)
	if _handles.is_empty() and model != null:
		var hm := StandardMaterial3D.new()
		hm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		hm.albedo_color = Color.WHITE
		hm.no_depth_test = true
		for i in range(8):
			var mi := MeshInstance3D.new()
			mi.mesh = BoxMesh.new()
			mi.material_override = hm
			mi.visible = false
			model.add_child(mi)
			_handles.append(mi)
	for i in range(_handles.size()):
		_handles[i].visible = show
	if not show:
		return
	var x0 := float(_sel["x"])
	var y0 := float(_sel["y"])
	var x1 := x0 + float(_sel["w"])
	var y1 := y0 + float(_sel["h"])
	var cx := (x0 + x1) * 0.5
	var cy := (y0 + y1) * 0.5
	var pts := [Vector2(x0, y0), Vector2(x1, y0), Vector2(x1, y1), Vector2(x0, y1), Vector2(cx, y0), Vector2(cx, y1), Vector2(x0, cy), Vector2(x1, cy)]
	var sz := _handle_reach() * 0.8 * model.px
	for i in range(8):
		(_handles[i].mesh as BoxMesh).size = Vector3(sz, sz, sz)
		_handles[i].position = model.at(pts[i].x, pts[i].y) + Vector3(0, sz * 0.5, 0)

# ------------------------------------------------------------------ changes: undo, push to the game, save

func _change() -> void:
	_undo.append([room_name, layouts.room(room_name).duplicate(true)])
	if _undo.size() > 200:
		_undo.pop_front()

func _commit(msg := "") -> void:
	game.console(layouts.to_runner_text())
	var ok := layouts.save_file()
	_msg = (msg + "  -  " if msg != "" else "") + ("saved" if ok else "COULD NOT SAVE " + layouts.path)
	var sel := room_list.get_selected_items()
	_fill_rooms()
	if not sel.is_empty() and sel[0] < room_list.item_count:
		room_list.select(sel[0])
	_rebuild_model()
	_update_preview()
	map.queue_redraw()

func _undo_last() -> void:
	if _undo.is_empty():
		_msg = "nothing to undo"
		return
	var u: Array = _undo.pop_back()
	layouts.rooms[u[0]] = u[1]
	_commit("undone")

# ------------------------------------------------------------------ drawing (the same for the 2D map and the 3D room)

func _rect_of(a: Vector2i, b: Vector2i) -> Rect2i:
	return Rect2i(mini(a.x, b.x), mini(a.y, b.y), absi(a.x - b.x) + 1, absi(a.y - b.y) + 1)

func _press(p: Vector2i, button: int) -> void:
	if room_name == "":
		return
	if button == MOUSE_BUTTON_RIGHT:
		var hit: Variant = _shape_at(p) if tool != "texture" else null
		if hit != null:   # a shape: hold the right button and move it
			_change()
			_moving = hit
			_sel = hit
			if not hit.has("sx") and hit["type"] not in ["paint", "clear", "black"]:   # it carries its picture along
				hit["sx"] = int(hit["x"])
				hit["sy"] = int(hit["y"])
			_msg = "Moving the %s shape: WASD = around, Up / Down arrows = %s (Shift = 8 at a time). Let go of the right button when done." % [
				TOOL_NAMES.get(hit["type"], hit["type"]), "deeper / shallower" if hit["type"] == "lower" else "up / down"]
			_update_preview()
			map.queue_redraw()
			return
		if tool == "texture":
			_drag_from = p
			_drag_to = p
			_drag_button = button
			_update_preview()
		else:
			_object_menu(p)
		return
	if tool == "join":
		_join_click(_shape_at(p))
		return
	var hd := _handle_at(p)
	if hd != "":
		_change()
		_resizing = hd
		return
	_sel = null
	if tool == "erase" and not brush:
		_erase_at(p, true)
		return
	if tool == "clearfill":
		_clear_fill(p)
		return
	if tool == "clearpx":
		_change()
		_clear_set.clear()
		_clear_last = p
		_clear_px(p)
		_drag_from = p
		_drag_to = p
		_drag_button = button
		return
	_drag_from = p
	_drag_to = p
	_drag_button = button
	if brush and tool != "texture":
		_change()
		_last_brush = Vector2i(-99999, -99999)
		if tool == "erase":
			_erase_at(p, false)
		else:
			_brush_at(p)
	_update_preview()

func _motion(p: Vector2i) -> void:
	if _resizing != "":
		_resize_to(p)
		return
	if tool == "clearpx" and _drag_from != Vector2i(-1, -1):
		_clear_line(_clear_last, p)
		_clear_last = p
		return
	_drag_to = p
	if brush and _drag_button == MOUSE_BUTTON_LEFT:
		if tool in DRAW_TOOLS:
			_brush_at(p)
		elif tool == "erase":
			_erase_at(p, false)
	_update_preview()
	map.queue_redraw()

func _release(p: Vector2i, button: int) -> void:
	if button == MOUSE_BUTTON_RIGHT and _moving != null:
		_end_move()
		return
	if button == MOUSE_BUTTON_LEFT and _resizing != "":
		_resizing = ""
		_commit("%s shape resized to %d x %d" % [TOOL_NAMES.get(_sel["type"], _sel["type"]), int(_sel["w"]), int(_sel["h"])])
		return
	if _drag_from == Vector2i(-1, -1) or button != _drag_button:
		return
	var r := _rect_of(_drag_from, p)
	_drag_from = Vector2i(-1, -1)
	_update_preview()
	if tool == "clearpx":
		_merge_clear()
		_commit("see-through")
		return
	if tool == "texture":
		if button == MOUSE_BUTTON_LEFT:
			cur_tex = [r.position.x, r.position.y, mini(r.size.x, 64), mini(r.size.y, 64)]
			_msg = "Texture taken (%d x %d) - right-drag an area to place it" % [cur_tex[2], cur_tex[3]]
		elif cur_tex.size() == 4:
			_change()
			(layouts.room(room_name)["shapes"] as Array).append({"type": "paint", "x": r.position.x, "y": r.position.y,
				"w": r.size.x, "h": r.size.y, "height": 1, "tex": cur_tex.duplicate()})
			_commit("texture placed")
		else:
			_msg = "Take a texture first: left-drag over a picture"
		map.queue_redraw()
		return
	if brush:
		if tool == "cleararea":
			_merge_clear()
		_commit()
		return
	if tool in DRAW_TOOLS:
		_change()
		_add_shape(r)
		if tool == "cleararea":
			_sel = null
			_merge_clear()
		_commit("%s shape added" % TOOL_NAMES[tool])

func _add_shape(r: Rect2i) -> void:
	var s := {"type": "clear" if tool == "cleararea" else tool, "x": r.position.x, "y": r.position.y, "w": r.size.x, "h": r.size.y, "height": height}
	if cur_tex.size() == 4:
		s["tex"] = cur_tex.duplicate()
	(layouts.room(room_name)["shapes"] as Array).append(s)
	if not brush:
		_sel = s

# ------------------------------------------------------------------ Join walls

var _join_first = null

func _join_click(s: Variant) -> void:
	if s == null or s["type"] != "stand":
		_msg = "Join walls: click a Stand up wall"
		return
	if _join_first == null or not (layouts.room(room_name)["shapes"] as Array).has(_join_first) or _join_first == s:
		_join_first = s
		_sel = s
		_msg = "Join walls: now click the other wall"
		map.queue_redraw()
		_update_preview()
		return
	var a: Dictionary = _join_first
	_join_first = null
	_join(a, s)

## The gap between two walls becomes wall: the left wall's picture carried on (its brick pattern's own width),
## same top, same bottom, same height above the floor.
func _join(a: Dictionary, b: Dictionary) -> void:
	if int(a["x"]) > int(b["x"]):
		var t := a
		a = b
		b = t
	var gx0 := int(a["x"]) + int(a["w"])
	var gx1 := int(b["x"]) - 1
	var img: Image = await _capture_room()
	var fa := int(a["y"]) + int(a["h"])   # the rows they stand on
	var fb := int(b["y"]) + int(b["h"])
	var msg := ""
	_change()
	if fa != fb:   # at different depths: the one in front reaches back to the other, its end textured with its own bricks
		var front: Dictionary = a if fa > fb else b
		front["depth"] = absi(fa - fb)
		if not front.has("tex"):
			var fx := int(front.get("sx", front["x"]))
			var fy := int(front.get("sy", front["y"]))
			var per2 := _pattern_width(img, Rect2i(fx, fy, int(front["w"]), int(front["h"])))
			front["tex"] = [fx, fy, per2, mini(int(front["h"]), 256)]
		msg = "the front wall now reaches back %d px to the other" % absi(fa - fb)
	if gx1 < gx0:
		if msg == "":
			_msg = "Join walls: those two already touch, at the same depth"
			return
		_commit("walls joined: " + msg)
		return
	var sx := int(a.get("sx", a["x"]))
	var sy := int(a.get("sy", a["y"]))
	var aw := int(a["w"])
	var ah := int(a["h"])
	var per := _pattern_width(img, Rect2i(sx, sy, aw, ah))
	var shapes: Array = layouts.room(room_name)["shapes"]
	var gap := {"x": gx0, "y": int(a["y"]), "w": gx1 - gx0 + 1, "h": ah}
	shapes.append({"type": "paint", "x": gap["x"], "y": gap["y"], "w": gap["w"], "h": gap["h"], "height": 1,
		"tex": [sx + aw - per, sy, per, mini(ah, 256)]})
	var wall := {"type": "stand", "x": gap["x"], "y": gap["y"], "w": gap["w"], "h": gap["h"], "height": int(a.get("height", 14))}
	if a.has("lift"):
		wall["lift"] = int(a["lift"])
	if a.has("tex"):
		wall["tex"] = (a["tex"] as Array).duplicate()
	shapes.append(wall)
	_sel = wall
	_commit("walls joined (%d px of wall; the pattern repeats every %d px)%s" % [int(gap["w"]), per, ("; " + msg) if msg != "" else ""])

## How wide the wall's picture repeats (bricks): the shift that matches the picture best with itself.
func _pattern_width(img: Image, r: Rect2i) -> int:
	r = r.intersection(Rect2i(0, 0, img.get_width(), img.get_height()))
	var maxp := mini(256, r.size.x - 1)
	if maxp < 4:
		return maxi(1, r.size.x)
	var best := r.size.x
	var best_err := INF
	for p in range(4, maxp + 1):
		var err := 0.0
		var n := 0
		for y in range(r.position.y, r.end.y, maxi(1, r.size.y / 24)):
			for x in range(r.position.x, r.end.x - p, maxi(1, (r.size.x - p) / 24)):
				var c1 := img.get_pixel(x, y)
				var c2 := img.get_pixel(x + p, y)
				err += absf(c1.r - c2.r) + absf(c1.g - c2.g) + absf(c1.b - c2.b)
				n += 1
		if n < 8:
			break
		err /= n
		if err < best_err - 0.01:
			best_err = err
			best = p
	return mini(best, 256) if best_err < 0.15 else mini(r.size.x, 256)

# ------------------------------------------------------------------ see-through (the real room shows there)

var _clear_last := Vector2i.ZERO
var _live_dirty := false
var _live_t := 0.0
var _clear_set := {}             # the room's see-through pixels (while a stroke goes on)

func _clear_px(p: Vector2i) -> void:
	if p.x < 0 or p.y < 0 or p.x >= room_size.x or p.y >= room_size.y:
		return
	if _clear_set.is_empty():
		for s in layouts.room(room_name)["shapes"]:
			if s["type"] == "clear":
				for yy in range(int(s["y"]), int(s["y"]) + int(s["h"])):
					for xx in range(int(s["x"]), int(s["x"]) + int(s["w"])):
						_clear_set[Vector2i(xx, yy)] = true
	if _clear_set.has(p):
		return
	_clear_set[p] = true
	(layouts.room(room_name)["shapes"] as Array).append({"type": "clear", "x": p.x, "y": p.y, "w": 1, "h": 1, "height": 1})
	_live_dirty = true   # the game and the 3D follow a few times a second while you draw
	map.queue_redraw()

## every pixel between two mouse positions (a fast stroke leaves no gaps)
func _clear_line(a: Vector2i, b: Vector2i) -> void:
	var n := maxi(absi(b.x - a.x), absi(b.y - a.y))
	for i in range(1, n + 1):
		var t := float(i) / n
		_clear_px(Vector2i(roundi(lerpf(a.x, b.x, t)), roundi(lerpf(a.y, b.y, t))))
	if n == 0:
		_clear_px(b)

## The room's see-through pixels as few rectangles: runs in each row, joined with the same run in the rows below.
func _merge_clear() -> void:
	var shapes: Array = layouts.room(room_name)["shapes"]
	var px := {}
	var keep: Array = []
	for s in shapes:
		if s["type"] == "clear":
			for yy in range(int(s["y"]), int(s["y"]) + int(s["h"])):
				for xx in range(int(s["x"]), int(s["x"]) + int(s["w"])):
					px[Vector2i(xx, yy)] = true
		else:
			keep.append(s)
	shapes.clear()
	shapes.append_array(keep)
	shapes.append_array(_rects_of(px))
	_clear_set.clear()

static func _rects_of(px: Dictionary) -> Array:
	var rows := {}
	for p in px:
		if not rows.has(p.y):
			rows[p.y] = []
		(rows[p.y] as Array).append(p.x)
	var open := {}      # "x0,x1" -> the rect still growing downward
	var out: Array = []
	var ys := rows.keys()
	ys.sort()
	var prev_y := -999999
	for y in ys:
		var xs: Array = rows[y]
		xs.sort()
		var runs := []
		var x0: int = xs[0]
		var x1: int = xs[0]
		for i in range(1, xs.size()):
			if xs[i] == x1 + 1:
				x1 = xs[i]
			else:
				runs.append(Vector2i(x0, x1))
				x0 = xs[i]
				x1 = xs[i]
		runs.append(Vector2i(x0, x1))
		var nopen := {}
		for r in runs:
			var key := "%d,%d" % [r.x, r.y]
			if y == prev_y + 1 and open.has(key):
				var rc: Dictionary = open[key]
				rc["h"] = int(rc["h"]) + 1
				nopen[key] = rc
			else:
				var rc2 := {"type": "clear", "x": r.x, "y": y, "w": r.y - r.x + 1, "h": 1, "height": 1}
				out.append(rc2)
				nopen[key] = rc2
		open = nopen
		prev_y = y
	return out

## Paint-bucket see-through: the patch of one colour around p (in the room's own picture).
func _clear_fill(p: Vector2i) -> void:
	if p.x < 0 or p.y < 0 or p.x >= room_size.x or p.y >= room_size.y:
		return
	_msg = "Filling..."
	var img: Image = await _capture_room()
	var c := img.get_pixelv(p)
	var seen := {}
	var stack: Array[Vector2i] = [p]
	seen[p] = true
	var w := img.get_width()
	var h := img.get_height()
	while not stack.is_empty() and seen.size() < 300000:
		var q: Vector2i = stack.pop_back()
		for d in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
			var n: Vector2i = q + d
			if n.x < 0 or n.y < 0 or n.x >= w or n.y >= h or seen.has(n):
				continue
			if img.get_pixelv(n).is_equal_approx(c):
				seen[n] = true
				stack.append(n)
	_change()
	var shapes: Array = layouts.room(room_name)["shapes"]
	shapes.append_array(_rects_of(seen))
	_merge_clear()
	_commit("see-through fill: %d pixels" % seen.size())

# ------------------------------------------------------------------ resizing the selected shape (like a text box)

## The handle of the selected shape under room pixel p ("" none): corners first, then edges.
func _handle_at(p: Vector2i) -> String:
	if _sel == null or not (layouts.room(room_name)["shapes"] as Array).has(_sel):
		return ""
	var r := _handle_reach()
	var x0 := int(_sel["x"])
	var y0 := int(_sel["y"])
	var x1 := x0 + int(_sel["w"]) - 1
	var y1 := y0 + int(_sel["h"]) - 1
	var near_l := absf(p.x - x0) <= r
	var near_r := absf(p.x - x1) <= r
	var near_t := absf(p.y - y0) <= r
	var near_b := absf(p.y - y1) <= r
	var in_x := p.x >= x0 - r and p.x <= x1 + r
	var in_y := p.y >= y0 - r and p.y <= y1 + r
	if not (in_x and in_y):
		return ""
	var h := ""
	if near_t: h += "t"
	elif near_b: h += "b"
	if near_l: h += "l"
	elif near_r: h += "r"
	return h

## How close (room pixels) counts as on a handle: about 7 screen pixels.
func _handle_reach() -> float:
	if mode3d and model != null:
		var cam := get_viewport().get_camera_3d()
		if cam:
			var d := cam.global_position.distance_to(model.global_position)
			var px_on_screen := get_viewport().get_visible_rect().size.y / (2.0 * d * tan(deg_to_rad(cam.fov) * 0.5)) * model.px
			return maxf(1.5, 7.0 / maxf(px_on_screen, 0.01))
		return 3.0
	return maxf(1.5, 7.0 / (_map_rect().size.x / VW))

func _resize_to(p: Vector2i) -> void:
	var x0 := int(_sel["x"])
	var y0 := int(_sel["y"])
	var x1 := x0 + int(_sel["w"]) - 1
	var y1 := y0 + int(_sel["h"]) - 1
	if _resizing.contains("l"): x0 = mini(p.x, x1)
	if _resizing.contains("r"): x1 = maxi(p.x, x0)
	if _resizing.contains("t"): y0 = mini(p.y, y1)
	if _resizing.contains("b"): y1 = maxi(p.y, y0)
	if _sel.has("sx"):   # a moved shape: its picture's edges move with its own edges
		_sel["sx"] = int(_sel["sx"]) + x0 - int(_sel["x"])
		_sel["sy"] = int(_sel["sy"]) + y0 - int(_sel["y"])
	if x0 == int(_sel["x"]) and y0 == int(_sel["y"]) and x1 - x0 + 1 == int(_sel["w"]) and y1 - y0 + 1 == int(_sel["h"]):
		return
	_sel["x"] = x0
	_sel["y"] = y0
	_sel["w"] = x1 - x0 + 1
	_sel["h"] = y1 - y0 + 1
	game.console(layouts.to_runner_text())
	_rebuild_model()
	_update_preview()
	map.queue_redraw()

func _brush_at(p: Vector2i) -> void:
	var b := brush_size
	var cell := Vector2i(floori(float(p.x) / b) * b, floori(float(p.y) / b) * b)
	if cell == _last_brush:
		return
	_last_brush = cell
	var ty := "clear" if tool == "cleararea" else tool
	for s in layouts.room(room_name)["shapes"]:
		if s["type"] == ty and int(s["x"]) == cell.x and int(s["y"]) == cell.y and int(s["w"]) == b and int(s["h"]) == b:
			return
	_add_shape(Rect2i(cell, Vector2i(b, b)))
	game.console(layouts.to_runner_text())
	_rebuild_model()

func _shape_at(p: Vector2i) -> Variant:
	var shapes: Array = layouts.room(room_name)["shapes"]
	for i in range(shapes.size() - 1, -1, -1):
		var s: Dictionary = shapes[i]
		if s["type"] == "clear":
			continue
		if Rect2i(int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"])).has_point(p):
			return s
	return null

func _end_move() -> void:
	var s: Dictionary = _moving
	_moving = null
	_commit("%s shape moved to %d, %d%s" % [TOOL_NAMES.get(s["type"], s["type"]), int(s["x"]), int(s["y"]),
		("  up %d" % int(s.get("lift", 0))) if int(s.get("lift", 0)) != 0 else ("  height %d" % int(s.get("height", 14)) if s["type"] in ["raise", "lower", "upper"] else "")])
	_update_preview()

## Right button held on a shape: WASD moves it around the room, Up / Down arrows move it up / down
## (a lowered area: Up = shallower, Down = deeper; a raised box: taller / lower).
func _move_key(k: InputEventKey) -> bool:
	var s: Dictionary = _moving
	var step := 8 if k.shift_pressed else 1
	match k.keycode:
		KEY_W: s["y"] = int(s["y"]) - step
		KEY_S: s["y"] = int(s["y"]) + step
		KEY_A: s["x"] = int(s["x"]) - step
		KEY_D: s["x"] = int(s["x"]) + step
		KEY_Z, KEY_C:   # 8.4: spin a standing wall (Shift = 1° steps)
			if s["type"] != "stand" or k.ctrl_pressed:   # (Ctrl+Z stays Undo)
				return false
			s["rot"] = fposmod(float(s.get("rot", 0.0)) + (1.0 if k.shift_pressed else 5.0) * (-1.0 if k.keycode == KEY_Z else 1.0), 360.0)
			_msg = "spun %.0f°" % float(s["rot"])
		KEY_Q, KEY_E:   # a standing wall: how far back it goes
			if s["type"] != "stand":
				return false
			var cur := int(s.get("depth", 0))
			if cur <= 0:
				cur = mini(int(s["h"]), 10)
			s["depth"] = clampi(cur + (step if k.keycode == KEY_E else -step), 1, 250)
			_msg = "depth %d px" % int(s["depth"])
		KEY_UP, KEY_DOWN:
			var up := k.keycode == KEY_UP
			match s["type"]:
				"lower": s["height"] = clampi(int(s.get("height", 14)) + (-step if up else step), 1, 200)
				"raise", "upper": s["height"] = clampi(int(s.get("height", 14)) + (step if up else -step), 1, 200)
				_: s["lift"] = clampi(int(s.get("lift", 0)) + (step if up else -step), -200, 200)
		_:
			return false
	game.console(layouts.to_runner_text())
	_rebuild_model()
	_update_preview()
	map.queue_redraw()
	return true

func _erase_at(p: Vector2i, commit: bool) -> void:
	var shapes: Array = layouts.room(room_name)["shapes"]
	for i in range(shapes.size() - 1, -1, -1):
		var s: Dictionary = shapes[i]
		if Rect2i(int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"])).has_point(p):
			if commit:
				_change()
			shapes.remove_at(i)
			if commit:
				_commit("shape removed")
			else:
				game.console(layouts.to_runner_text())
				_rebuild_model()
				map.queue_redraw()
			return

## Right-click: which character / object is drawn there (the game's view is moved over it if needed).
func _object_menu(p: Vector2i) -> void:
	if not Rect2i(view, Vector2i(VW, VH)).has_point(p):
		_want = Vector2i(clampi(p.x - VW / 2, 0, maxi(0, room_size.x - VW)), clampi(p.y - VH / 2, 0, maxi(0, room_size.y - VH)))
		game.console("edit view %d %d" % [_want.x, _want.y])
		view = _want
		var s0 := game.serial
		var t0 := Time.get_ticks_msec()
		while game.serial < s0 + 2 and Time.get_ticks_msec() - t0 < 2000:
			await get_tree().process_frame
	var vp := p - view
	_obj_pick = game.console("edit at %d %d" % [vp.x, vp.y]).strip_edges()
	if _obj_pick == "":
		_msg = "No character / object there (things painted into the room's picture can't be picked: use shapes)"
		return
	var cur: String = (layouts.room(room_name)["objects"] as Dictionary).get(_obj_pick, "automatic")
	obj_menu.title = "%s  (now: %s)" % [_obj_pick, {"stand": "pop out", "flat": "flat", "wall": "on the wall"}.get(cur, cur)]
	obj_menu.position = Vector2i(get_viewport().get_mouse_position())
	obj_menu.popup()

func _on_obj_mode(id: int) -> void:
	if _obj_pick == "":
		return
	_change()
	var objs: Dictionary = layouts.room(room_name)["objects"]
	var names := {1: "stand", 2: "flat", 3: "wall"}
	if id == 0:
		objs.erase(_obj_pick)
	else:
		objs[_obj_pick] = names[id]
	_commit("%s: %s" % [_obj_pick, {1: "pop out", 2: "flat", 3: "on the wall"}.get(id, "automatic")])

# ------------------------------------------------------------------ the 2D map

var map_zoom := 1.0
var _zc := Vector2(VW * 0.5, VH * 0.5)   # the view pixel at the map's middle (zoomed in)

func _map_rect() -> Rect2:
	var s := map.size
	var k := minf(s.x / VW, s.y / VH) * map_zoom
	var sz := Vector2(VW, VH) * k
	if map_zoom <= 1.0:
		return Rect2((s - sz) * 0.5, sz)
	return Rect2(s * 0.5 - _zc * k, sz)

## Mouse wheel over the 2D map: zoom in / out around the mouse.
func _zoom_map(at: Vector2, zin: bool) -> void:
	var r := _map_rect()
	var vp := (at - r.position) / r.size * Vector2(VW, VH)   # the view pixel under the mouse
	map_zoom = clampf(map_zoom * (1.25 if zin else 0.8), 1.0, 12.0)
	if map_zoom <= 1.0:
		_zc = Vector2(VW * 0.5, VH * 0.5)
	else:
		var k := minf(map.size.x / VW, map.size.y / VH) * map_zoom
		_zc = (vp - (at - map.size * 0.5) / k).clamp(Vector2.ZERO, Vector2(VW, VH))
	_msg = "2D zoom x%.1f (wheel)" % map_zoom
	map.queue_redraw()

func _to_room(local: Vector2) -> Vector2i:
	var r := _map_rect()
	var p := (local - r.position) / r.size * Vector2(VW, VH)
	return Vector2i(floori(p.x), floori(p.y)) + view

func _to_local(room: Vector2) -> Vector2:
	var r := _map_rect()
	return r.position + (room - Vector2(view)) / Vector2(VW, VH) * r.size

func _draw_map() -> void:
	var r := _map_rect()
	map.draw_rect(Rect2(Vector2.ZERO, map.size), Color(0.02, 0.02, 0.04))
	if game.frame_tex:
		map.draw_texture_rect(game.frame_tex, r, false)
	var k := r.size.x / VW
	for s in layouts.rooms.get(room_name, {}).get("shapes", []):
		var c: Color = COLORS.get(s["type"], Color.WHITE)
		var rr := Rect2(_to_local(Vector2(s["x"], s["y"])), Vector2(s["w"], s["h"]) * k)
		if s["type"] == "clear":   # see-through: a light veil, no outline
			map.draw_rect(rr, Color(0.85, 0.9, 1.0, 0.75))
			continue
		map.draw_rect(rr, Color(c, 0.6 if s["type"] == "black" else 0.25))
		map.draw_rect(rr, c, false, 1.5)
	if _moving != null:
		var mr := Rect2(_to_local(Vector2(_moving["x"], _moving["y"])), Vector2(_moving["w"], _moving["h"]) * k)
		map.draw_rect(mr.grow(2), Color.WHITE, false, 3.0)
	if _sel != null and (layouts.rooms.get(room_name, {}).get("shapes", []) as Array).has(_sel):
		var sr := Rect2(_to_local(Vector2(_sel["x"], _sel["y"])), Vector2(_sel["w"], _sel["h"]) * k)
		map.draw_rect(sr, Color(1, 1, 1, 0.8), false, 1.0)
		for hp in [sr.position, Vector2(sr.end.x, sr.position.y), sr.end, Vector2(sr.position.x, sr.end.y),
				Vector2(sr.get_center().x, sr.position.y), Vector2(sr.get_center().x, sr.end.y), Vector2(sr.position.x, sr.get_center().y), Vector2(sr.end.x, sr.get_center().y)]:
			map.draw_rect(Rect2(hp - Vector2(4, 4), Vector2(8, 8)), Color.WHITE)
			map.draw_rect(Rect2(hp - Vector2(4, 4), Vector2(8, 8)), Color.BLACK, false, 1.0)
	if cur_tex.size() == 4:
		var tr := Rect2(_to_local(Vector2(cur_tex[0], cur_tex[1])), Vector2(cur_tex[2], cur_tex[3]) * k)
		map.draw_rect(tr, COLORS["paint"], false, 2.0)
		map.draw_string(ThemeDB.fallback_font, tr.position + Vector2(2, -4), "texture", HORIZONTAL_ALIGNMENT_LEFT, -1, 14, COLORS["paint"])
	if _drag_from != Vector2i(-1, -1) and not (brush and _drag_button == MOUSE_BUTTON_LEFT):
		var d := _rect_of(_drag_from, _drag_to)
		var dc: Color = COLORS["paint"] if tool == "texture" else COLORS.get(tool, Color.WHITE)
		map.draw_rect(Rect2(_to_local(Vector2(d.position)), Vector2(d.size) * k), dc, false, 2.0)
	map.draw_rect(Rect2(_to_local(Vector2.ZERO), Vector2(room_size) * k), Color(1, 1, 1, 0.25), false, 1.0)
	_cp_draw_pastes(k)
	_cp_draw(k)

func _map_input(ev: InputEvent) -> void:
	if ev is InputEventMouseButton:
		var mb := ev as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_MIDDLE:
			_pan_from = mb.position if mb.pressed else Vector2(-1, -1)
			return
		if mb.pressed and (mb.button_index == MOUSE_BUTTON_WHEEL_UP or mb.button_index == MOUSE_BUTTON_WHEEL_DOWN):
			_zoom_map(mb.position, mb.button_index == MOUSE_BUTTON_WHEEL_UP)
			map.accept_event()
			return
		if mb.button_index != MOUSE_BUTTON_LEFT and mb.button_index != MOUSE_BUTTON_RIGHT:
			return
		if tool == "copier" and mb.button_index == MOUSE_BUTTON_LEFT:
			if mb.pressed:
				get_viewport().gui_release_focus()
			_cp_mouse(mb.position, mb.pressed)
			map.accept_event()
			return
		var p := _to_room(mb.position)
		if mb.pressed:
			get_viewport().gui_release_focus()
			_press(p, mb.button_index)
		else:
			_release(p, mb.button_index)
		map.accept_event()
	elif ev is InputEventMouseMotion:
		var mm := ev as InputEventMouseMotion
		if _pan_from.x >= 0:
			var d := (_pan_from - mm.position) / (_map_rect().size.x / VW)
			if absf(d.x) >= 1 or absf(d.y) >= 1:
				_want += Vector2i(roundi(d.x), roundi(d.y))
				_pan_from = mm.position
			return
		if tool == "copier" and _cp_drag != "":
			_cp_motion(mm.position)
			return
		if _drag_from != Vector2i(-1, -1):
			_motion(_to_room(mm.position))

# ------------------------------------------------------------------ every frame

const MOVE_KEYS := [KEY_W, KEY_A, KEY_S, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_Q, KEY_E]

func _input(ev: InputEvent) -> void:
	if not visible:
		return
	if ev is InputEventMouseButton and (ev as InputEventMouseButton).pressed and not over_panel((ev as InputEventMouseButton).position):
		get_viewport().gui_release_focus()   # clicking the 3D: the panel lets go of the keys
	if _moving != null and ev is InputEventKey and ev.pressed:
		if _move_key(ev as InputEventKey):
			get_viewport().set_input_as_handled()
			return
	# WASD / arrows only ever move the view or a shape - never a list or a button of the panel
	if ev is InputEventKey and (ev as InputEventKey).keycode in MOVE_KEYS and not _typing():
		get_viewport().set_input_as_handled()
	if tool == "copier" and _cp_on and ev is InputEventKey and ev.pressed and (ev as InputEventKey).keycode == KEY_ESCAPE:
		_cp_drop()
		get_viewport().set_input_as_handled()
	if ev is InputEventKey and ev.pressed and not ev.echo and (ev as InputEventKey).ctrl_pressed and (ev as InputEventKey).keycode == KEY_Z:
		_undo_last()
		get_viewport().set_input_as_handled()

func _process(delta: float) -> void:
	if not visible:
		return
	if _moving != null and not Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT):
		_end_move()
	_live_t -= delta
	if _live_dirty and _live_t <= 0.0:
		_live_dirty = false
		_live_t = 0.15
		game.console(layouts.to_runner_text())
		_rebuild_model()
	if not _typing() and not _capturing and _moving == null:
		var d := Vector2i.ZERO
		if Input.is_key_pressed(KEY_LEFT) or Input.is_key_pressed(KEY_A): d.x -= 1
		if Input.is_key_pressed(KEY_RIGHT) or Input.is_key_pressed(KEY_D): d.x += 1
		if Input.is_key_pressed(KEY_UP) or Input.is_key_pressed(KEY_W): d.y -= 1
		if Input.is_key_pressed(KEY_DOWN) or Input.is_key_pressed(KEY_S): d.y += 1
		if d != Vector2i.ZERO:
			if mode3d:
				world.call("_editor_pan", Vector2(d) * (3.0 if Input.is_key_pressed(KEY_SHIFT) else 1.0))
			else:
				_want += d * (12 if Input.is_key_pressed(KEY_SHIFT) else 4)
	if not _capturing:
		_want.x = clampi(_want.x, 0, maxi(0, room_size.x - VW))
		_want.y = clampi(_want.y, 0, maxi(0, room_size.y - VH))
		if _want != view:
			game.console("edit view %d %d" % [_want.x, _want.y])
			view = _want
		_info_t -= delta
		if _info_t <= 0.0:
			_info_t = 0.5
			_read_info()
	var r: Dictionary = layouts.rooms.get(room_name, {})
	var objs: Dictionary = r.get("objects", {})
	var ot := ""
	for o in objs:
		ot += "  %s=%s" % [o, {"stand": "pop out", "flat": "flat", "wall": "on the wall"}.get(objs[o], objs[o])]
	status.text = "%s   room %d x %d   game view at %d, %d   shapes %d%s\n%s" % [room_name, room_size.x, room_size.y, view.x, view.y,
		(r.get("shapes", []) as Array).size(), ("   objects:" + ot) if ot != "" else "", _msg]
	map.queue_redraw()

## A layout file (one I sent, say): its rooms replace the same rooms here; everything else stays.
func _import_dialog() -> void:
	var fd := FileDialog.new()
	fd.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	fd.access = FileDialog.ACCESS_FILESYSTEM
	fd.filters = PackedStringArray(["*.json ; Layout files"])
	fd.title = "A layout file to import (its rooms replace the same rooms here)"
	fd.use_native_dialog = true
	add_child(fd)
	fd.file_selected.connect(func(p: String):
		fd.queue_free()
		for n in layouts.rooms.keys():
			_undo.append([n, (layouts.rooms[n] as Dictionary).duplicate(true)])
		var got := layouts.import_file(p)
		_commit("imported: " + (", ".join(got) if not got.is_empty() else "nothing (not a layout file?)"))
		if mode3d:
			_show_model())
	fd.canceled.connect(func(): fd.queue_free())
	fd.popup_centered_ratio(0.7)

# ------------------------------------------------------------------ the Copier (8.3, 2D map)
# A box on the map: drawn with the left button, white handles change its size, the round handle above it turns it,
# dragging inside moves it. Copy takes the picture inside (as the box is turned) into the box; from then on the box
# carries that picture wherever it goes, turned with it. A left-click outside puts it there: a "paint" shape with
# "copy" (the runner draws it into the room's picture, so walls made over it - Stand up - carry it).

var _cp_on := false
var _cp_c := Vector2.ZERO         # the box's middle (room pixels)
var _cp_sz := Vector2.ZERO        # its size (room pixels)
var _cp_a := 0.0                  # its turn (degrees, clockwise)
var _cp_stamp: Image = null       # the copied picture (box-sized), or null
var _cp_stamp_tex: ImageTexture = null
var _cp_src := []                 # where it was copied: [middle x, middle y, turn]
var _cp_drag := ""                # "new" "move" "turn" or a handle ("l" "r" "t" "b" "tl" ...)
var _cp_from := Vector2.ZERO
var _cp_c0 := Vector2.ZERO
var _cp_sz0 := Vector2.ZERO
var _cp_a0 := 0.0
var _paste_tex := {}              # a paste's key -> ImageTexture (to show pastes on the map; the frame doesn't show them)

func _to_roomf(local: Vector2) -> Vector2:
	var r := _map_rect()
	return (local - r.position) / r.size * Vector2(VW, VH) + Vector2(view)

func _cp_local(p: Vector2) -> Vector2:   # a room point -> the box's own frame (its middle = 0, not turned)
	return (p - _cp_c).rotated(-deg_to_rad(_cp_a))

func _cp_world(l: Vector2) -> Vector2:
	return _cp_c + l.rotated(deg_to_rad(_cp_a))

func _cp_handle(p: Vector2) -> String:
	var k := _map_rect().size.x / VW
	var reach := 7.0 / k
	var l := _cp_local(p)
	var h := _cp_sz * 0.5
	if l.distance_to(Vector2(0, -h.y - 18.0 / k)) <= reach * 1.3:
		return "turn"
	if _cp_stamp == null:   # the size changes only before copying
		var hx := "l" if absf(l.x + h.x) <= reach else ("r" if absf(l.x - h.x) <= reach else "")
		var hy := "t" if absf(l.y + h.y) <= reach else ("b" if absf(l.y - h.y) <= reach else "")
		if (hx != "" or hy != "") and absf(l.x) <= h.x + reach and absf(l.y) <= h.y + reach:
			if hx != "" and hy != "":
				return hy + hx
			if hx != "" and absf(l.y) <= h.y:
				return hx
			if hy != "" and absf(l.x) <= h.x:
				return hy
	if absf(l.x) <= h.x and absf(l.y) <= h.y:
		return "move"
	return ""

func _cp_mouse(at: Vector2, pressed: bool) -> void:
	var p := _to_roomf(at)
	if not pressed:
		if _cp_drag == "new" and (_cp_sz.x < 2 or _cp_sz.y < 2):
			_cp_drop()
		_cp_drag = ""
		map.queue_redraw()
		return
	var h := _cp_handle(p) if _cp_on else ""
	if h == "":
		if _cp_on and _cp_stamp != null:   # outside the box with a picture in it: put it here
			_cp_paste()
			return
		_cp_drop()
		_cp_on = true
		_cp_drag = "new"
		_cp_from = p.floor()
		_cp_c = _cp_from
		_cp_sz = Vector2.ZERO
		_cp_a = 0.0
	else:
		_cp_drag = h
		_cp_from = p
	_cp_c0 = _cp_c
	_cp_sz0 = _cp_sz
	_cp_a0 = _cp_a
	map.queue_redraw()

func _cp_motion(at: Vector2) -> void:
	var p := _to_roomf(at)
	if _cp_drag == "new":
		var a := _cp_from
		var b := p.floor()
		_cp_sz = Vector2(absf(b.x - a.x) + 1, absf(b.y - a.y) + 1).min(Vector2(256, 256))
		_cp_c = Vector2(minf(a.x, b.x), minf(a.y, b.y)) + _cp_sz * 0.5
	elif _cp_drag == "move":
		_cp_c = _cp_c0 + (p - _cp_from).round()
	elif _cp_drag == "turn":
		var a0 := (_cp_from - _cp_c0).angle()
		var a1 := (p - _cp_c0).angle()
		_cp_a = _cp_a0 + rad_to_deg(a1 - a0)
		if Input.is_key_pressed(KEY_SHIFT):
			_cp_a = snappedf(_cp_a, 15.0)
		_cp_a = fposmod(_cp_a, 360.0)
		_msg = "Copier: turned %.0f°  (Shift = steps of 15°)" % _cp_a
	else:   # a size handle: the opposite side stays put
		var l0 := (_cp_from - _cp_c0).rotated(-deg_to_rad(_cp_a))
		var l1 := (p - _cp_c0).rotated(-deg_to_rad(_cp_a))
		var d := (l1 - l0).round()
		var lo := -_cp_sz0 * 0.5
		var hi := _cp_sz0 * 0.5
		if _cp_drag.contains("l"): lo.x = minf(lo.x + d.x, hi.x - 2)
		if _cp_drag.contains("r"): hi.x = maxf(hi.x + d.x, lo.x + 2)
		if _cp_drag.contains("t"): lo.y = minf(lo.y + d.y, hi.y - 2)
		if _cp_drag.contains("b"): hi.y = maxf(hi.y + d.y, lo.y + 2)
		_cp_sz = (hi - lo).min(Vector2(256, 256))
		_cp_c = _cp_c0 + ((lo + hi) * 0.5).rotated(deg_to_rad(_cp_a))
	map.queue_redraw()

## The picture under the box (as it is turned) -> the box. Taken from the game's picture on the screen now.
func _cp_copy() -> void:
	if not _cp_on or _cp_sz.x < 2:
		_msg = "Copier: draw a box first (LEFT-drag on the map)"
		return
	var img := game.frame_tex.get_image()
	img.convert(Image.FORMAT_RGBA8)
	var sx := float(img.get_width()) / VW
	var sy := float(img.get_height()) / VH
	var w := int(_cp_sz.x)
	var h := int(_cp_sz.y)
	var st := Image.create_empty(w, h, false, Image.FORMAT_RGBA8)
	var outside := 0
	for j in range(h):
		for i in range(w):
			var rp := _cp_world(Vector2(i + 0.5 - w * 0.5, j + 0.5 - h * 0.5)) - Vector2(view)
			var ix := floori(rp.x * sx)
			var iy := floori(rp.y * sy)
			if ix < 0 or iy < 0 or ix >= img.get_width() or iy >= img.get_height():
				outside += 1
				continue
			st.set_pixel(i, j, img.get_pixel(ix, iy))
	_cp_stamp = st
	_cp_stamp_tex = ImageTexture.create_from_image(st)
	_cp_src = [_cp_c.x, _cp_c.y, _cp_a]
	_msg = "Copied %d x %d. Move / turn it, then LEFT-click outside the box to put it there." % [w, h] + \
		("  (part of it was off the screen: that part stays empty)" if outside > 0 else "")
	map.queue_redraw()

func _cp_turn(deg: float) -> void:
	if not _cp_on:
		return
	_cp_a = fposmod(_cp_a + deg, 360.0)
	_msg = "Copier: turned %.0f°" % _cp_a
	map.queue_redraw()

func _cp_drop() -> void:
	_cp_on = false
	_cp_stamp = null
	_cp_stamp_tex = null
	_cp_drag = ""
	if map:
		map.queue_redraw()

func _cp_corners(c: Vector2, sz: Vector2, a: float) -> Array[Vector2]:
	var out: Array[Vector2] = []
	for v in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]:
		out.append(c + (sz * 0.5 * v).rotated(deg_to_rad(a)))
	return out

func _aabb(pts: Array[Vector2]) -> Rect2i:
	var lo := Vector2(INF, INF)
	var hi := Vector2(-INF, -INF)
	for q in pts:
		lo = lo.min(q)
		hi = hi.max(q)
	return Rect2i(floori(lo.x), floori(lo.y), ceili(hi.x) - floori(lo.x), ceili(hi.y) - floori(lo.y))

func _cp_paste() -> void:
	var dst := _aabb(_cp_corners(_cp_c, _cp_sz, _cp_a))
	var src := _aabb(_cp_corners(Vector2(_cp_src[0], _cp_src[1]), _cp_sz, _cp_src[2]))
	src.size = src.size.min(Vector2i(256, 256))
	_change()
	var shp := {"type": "paint", "x": dst.position.x, "y": dst.position.y, "w": dst.size.x, "h": dst.size.y, "height": 1,
		"tex": [src.position.x, src.position.y, src.size.x, src.size.y],
		"copy": [int(_cp_sz.x), int(_cp_sz.y), snappedf(_cp_src[2], 0.01), snappedf(_cp_a, 0.01), snappedf(_cp_src[0], 0.01),
			snappedf(_cp_src[1], 0.01), snappedf(_cp_c.x, 0.01), snappedf(_cp_c.y, 0.01)]}
	(layouts.room(room_name)["shapes"] as Array).append(shp)
	_paste_tex[_paste_key(shp)] = _cp_stamp_tex
	_cp_drop()
	_commit("pasted %d x %d - Stand up over it to make it a wall" % [int(shp["copy"][0]), int(shp["copy"][1])])

func _paste_key(s: Dictionary) -> String:
	return "%s %s" % [room_name, str(s["copy"])]

## Pastes on the map (the game's picture on the map doesn't show them).
func _cp_draw_pastes(k: float) -> void:
	for s in layouts.rooms.get(room_name, {}).get("shapes", []):
		if not s.has("copy"):
			continue
		var t: ImageTexture = _paste_tex.get(_paste_key(s))
		var c: Array = s["copy"]
		var ctr := _to_local(Vector2(c[6], c[7]))
		var half := Vector2(c[0], c[1]) * 0.5 * k
		map.draw_set_transform(ctr, deg_to_rad(c[3]))
		if t != null:
			map.draw_texture_rect(t, Rect2(-half, half * 2), false)
		map.draw_rect(Rect2(-half, half * 2), Color(COLORS["copier"], 0.5), false, 1.0)
		map.draw_set_transform(Vector2.ZERO, 0.0)

func _cp_draw(k: float) -> void:
	if not _cp_on:
		return
	var ctr := _to_local(_cp_c)
	var half := _cp_sz * 0.5 * k
	map.draw_set_transform(ctr, deg_to_rad(_cp_a))
	if _cp_stamp_tex != null:
		map.draw_texture_rect(_cp_stamp_tex, Rect2(-half, half * 2), false)
	map.draw_rect(Rect2(-half, half * 2), COLORS["copier"], false, 2.0)
	map.draw_line(Vector2(0, -half.y), Vector2(0, -half.y - 18), COLORS["copier"], 1.5)
	map.draw_circle(Vector2(0, -half.y - 18), 6, Color.WHITE)
	map.draw_arc(Vector2(0, -half.y - 18), 6, 0, TAU, 16, Color.BLACK, 1.0)
	if _cp_stamp == null:
		for hp in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1), Vector2(0, -1), Vector2(0, 1), Vector2(-1, 0), Vector2(1, 0)]:
			var q: Vector2 = hp * half
			map.draw_rect(Rect2(q - Vector2(4, 4), Vector2(8, 8)), Color.WHITE)
			map.draw_rect(Rect2(q - Vector2(4, 4), Vector2(8, 8)), Color.BLACK, false, 1.0)
	map.draw_set_transform(Vector2.ZERO, 0.0)

## 8.4: the selected Stand up wall spun 90° (Z / C while holding it with the right button: 5° steps, Shift = 1°).
func _spin_sel(deg: float) -> void:
	if _sel == null or not (layouts.rooms.get(room_name, {}).get("shapes", []) as Array).has(_sel) or _sel["type"] != "stand":
		_msg = "Spin: select a Stand up wall first (RIGHT-click it)"
		return
	_change()
	if not _sel.has("sx"):   # it keeps its own picture
		_sel["sx"] = int(_sel["x"])
		_sel["sy"] = int(_sel["y"])
	_sel["rot"] = fposmod(float(_sel.get("rot", 0.0)) + deg, 360.0)
	_commit("wall spun to %.0f°" % float(_sel["rot"]))
