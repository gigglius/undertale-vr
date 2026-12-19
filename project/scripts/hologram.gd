class_name Hologram
extends Node3D
## The table-top hologram.
## This node's origin is the spot on the table where the projector stands; +Y is up, -Z points away from the player ("north").
##
##  - The projector: a small round retro projector (built from simple shapes, our own design) with a glowing ring.
##    Its lens (the blue dot) shows only while your 3D hands are shown (build 1.1).
##  - Face me (Settings, build 1.4): ON = the screen and menus turn toward you; OFF = they keep the projection's own
##    direction and a rotate dot (right of the projection, only with your 3D hands) turns it.
##  - Idle (build U-1): only the projector, projecting one line "Press both triggers to start"; pressing L2 + R2 opens
##    the game with an animation (the projection grows out of the lens), and when the game closes it goes back to idle.
##  - Holding Options for 5 seconds closes the game: a ring around the projector fills up while you hold it.
##  - The game's layers (back colour, floor, figures, top, windows) as separate see-through planes:
##      MAP mode    (walking around): the board above the projector, its layers stacked in height. Map tilt (Settings,
##                  0-80 degrees) lifts its far edge toward you; everything on it tilts along. The windows (BG3: text
##                  boxes, menus, money, HP/PP) are lifted off the board: one panel per window, above the board's far
##                  ("north") edge, empty gaps between them closed up, always drawn on top, tilted toward you.
##      SCREEN mode (title, file select, logos, battles): a floating holographic screen above the projector, tilted
##                  toward you, its layers a little apart in depth.
##  - Voxel figures (phase 2): every sprite as blocks, one block per pixel, each figure standing at its own feet on the
##    board (from the game's sprite table, so figures close together stay separate - build 1.1). With map tilt the
##    figures stay upright; only their feet follow the tilted board (build 1.2).
##  - Flat view (Settings): the normal picture on one plane instead of the layers.

const PX_W := 320.0             # Undertale's game pixels
const PX_H := 240.0
# stack order, bottom -> top (plane numbers as in game.gd)
const STACK := [4, 0, 1, 2, 3]   # BACK, FLOOR, OBJ (figures), TOP, WIN (windows)
const HOLD_SEGMENTS := 40
const BASE_H := 0.075            # metres: projector height; the planes start a little above it
const SCREEN_BOTTOM := 0.02      # Build 13.2: metres from the table to the flat screen's bottom edge
const MODE_HOLD := 0.2           # seconds a new game situation must last before the layout changes (the game waits meanwhile)
const SETTLE := 0.1              # Build 13.2: and this long after the switch
var _settle_t := 0.0
const BLEND_SPEED := 2.2         # layout change speed (1 / seconds)
const MAX_PANELS := 8
const PANEL_GAP_PX := 4          # at most this many game pixels between windows stacked on the panel
const VOXEL_MAX := 40000   # 6.4: was 20000 (the last corridor's pillars are ~11,000 blocks each)
const VOXEL_DEPTH := 1.0         # block thickness in game pixels (1 = cubes)
const SCREEN_VOXEL_DEPTH := 4.0  # on the screen (title, menus, battles) the figures stick out this far (the heart, bullets)

var game: Game
var board_width := 0.70          # metres across the 320 game pixels (Settings: board size)
var layer_gap := 0.0             # metres between planes (Settings: layer depth / 3D strength)
var holo := 0.0                  # see-through glow (Settings)
var keep_shadows := true         # 6.1: black on the objects layer stays solid with any hologram look (false = Build 6)
var flat_setting := false        # one plane instead of layers (Settings)
## Build 12.1: also in rooms the core marks as one flat picture (the opera: its stage scenery came apart in layers)
var flat_view: bool:
	get:
		return flat_setting or (game != null and (game.status & Game.ST_FLATPIC) != 0)
	set(v):
		flat_setting = v
var voxels := true               # sprites as voxel figures (Settings)
var scanlines := 0.0             # Settings: Scanlines (the projector's stripes); 0 = off
var tilt_deg := 0.0              # map tilt (Settings): 0 = flat on the table, 80 = almost standing, facing you
var panel_zoom := 1.35           # the windows panels are this much bigger than the board's pixels
var auto_face := true            # Settings "Face me": the screen / menus turn toward you, the projector faces you when put down
var rotate_dot: Node3D           # shown when auto_face is off (and your 3D hands are shown): pinch + drag it to turn the projection
var _handles_shown := true

var projector: Node3D
var lens: MeshInstance3D
var _ring_mat: StandardMaterial3D
var _beam: MeshInstance3D
var _beam_mat: StandardMaterial3D
var display: Node3D
var planes: Array[MeshInstance3D] = []
var plane_mats: Array[ShaderMaterial] = []
var panels: Array[MeshInstance3D] = []
var panel_mats: Array[ShaderMaterial] = []
var panel_frames: Array[MeshInstance3D] = []
var panel: MeshInstance3D        # the first panel (kept for tests / older code)
var figures: MultiMeshInstance3D
var walls: MultiMeshInstance3D
var panel_blocks: Array[MultiMeshInstance3D] = []
var screen_blocks: MultiMeshInstance3D
var voxel_mat: ShaderMaterial
var text_mat: ShaderMaterial
var walls_on := true
var wall_height := 1.25          # Settings: walls a little taller than painted
var text_blocks := true          # letters and small sprites in the windows pop out as blocks
const TEXT_DEPTH := 3.0          # how far they pop out (640x480 pixels = half game pixels)
const TEXT_MAX := 12000
const WALL_MAX := 60000
var _wall_serial := -1
var _text_serial := -1
var _vox_serial := -1
var _vox_standing := false
var _vox_tilt := -1.0
var _mode := "screen"
var _want := "screen"
var _want_t := 0.0
var _blend := 0.0                # 0 = screen layout, 1 = board layout
var _panel_a := 0.0
var _panel_rects: Array = []     # [Rect2i of the window in the game picture, Vector2 its place on the panel (pixels)]
var _cam_pos := Vector3(0, 1.4, 0.6)
var _screen_yaw := 0.0
var _t := 0.0
# idle / opening (build U-1)
var show_game := 0.0             # 0 = idle (only the projector), 1 = the game fully shown
var _opening_t := -1.0           # seconds since the opening animation started (-1 = not opening)
var _game_on := false
var idle_label: Label3D
var hold_label: Label3D
var hold_segments: Array[MeshInstance3D] = []
var _hold_mats: Array[StandardMaterial3D] = []
var _hold := 0.0                 # 0..1 how far the Options hold is
var idle_text := "Press both triggers to start"

func build(g: Game) -> void:
	game = g
	_build_projector()
	_build_rotate_dot()
	display = Node3D.new()
	display.name = "Display"
	add_child(display)
	var shader := load("res://shaders/hologram.gdshader") as Shader
	var top_shader := load("res://shaders/hologram_top.gdshader") as Shader
	for i in range(Game.PLANES):
		var qm := QuadMesh.new()
		qm.size = Vector2(1.0, PX_H / PX_W)
		var m := ShaderMaterial.new()
		m.shader = top_shader if i == Game.PL_WIN else shader   # the windows layer is never cut by figures
		m.set_shader_parameter("tex", game.plane_tex[i])
		m.set_shader_parameter("time_offset", float(i) * 0.17)
		var mi := MeshInstance3D.new()
		mi.name = "Plane%d" % i
		mi.mesh = qm
		mi.material_override = m
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		display.add_child(mi)
		planes.append(mi)
		plane_mats.append(m)
	for k in range(STACK.size()):
		plane_mats[STACK[k]].render_priority = k
	plane_mats[Game.PL_WIN].render_priority = 20
	# the windows panels (board mode): exact pixels, no effects, always on top
	for i in range(MAX_PANELS):
		var fr := MeshInstance3D.new()
		fr.mesh = QuadMesh.new()
		var fm := StandardMaterial3D.new()
		fm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		fm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		fm.albedo_color = Color(0.45, 0.95, 1.0, 0.18)
		fm.cull_mode = BaseMaterial3D.CULL_DISABLED
		fm.no_depth_test = true
		fm.render_priority = 30
		fr.material_override = fm
		fr.visible = false
		add_child(fr)
		panel_frames.append(fr)
		var pn := MeshInstance3D.new()
		pn.name = "WindowsPanel%d" % i
		pn.mesh = QuadMesh.new()
		var pm := ShaderMaterial.new()
		pm.shader = top_shader
		pm.set_shader_parameter("tex", game.plane_tex[Game.PL_WIN])
		pm.set_shader_parameter("holo", 0.0)
		pm.set_shader_parameter("tint_mix", 0.0)
		pm.set_shader_parameter("scanlines", 0.0)
		pm.set_shader_parameter("edge_fade", 0.0)
		pm.render_priority = 31
		pn.material_override = pm
		pn.visible = false
		add_child(pn)
		panels.append(pn)
		panel_mats.append(pm)
	panel = panels[0]
	# voxel figures: one block per sprite pixel, coloured by the pixel, lit so the sides shade
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	var bm := BoxMesh.new()
	bm.size = Vector3.ONE
	mm.mesh = bm
	voxel_mat = ShaderMaterial.new()
	voxel_mat.shader = load("res://shaders/voxel.gdshader")
	var vm := voxel_mat
	figures = MultiMeshInstance3D.new()
	figures.name = "VoxelFigures"
	figures.multimesh = mm
	figures.material_override = vm
	figures.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	display.add_child(figures)
	# Build 5: 3D north walls (from the game's collision objects) and pop-out text / sprites in the windows
	walls = MultiMeshInstance3D.new()
	walls.name = "Walls"
	walls.multimesh = _new_mm()
	walls.material_override = voxel_mat
	walls.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	display.add_child(walls)
	text_mat = ShaderMaterial.new()
	text_mat.shader = load("res://shaders/voxel_top.gdshader")
	text_mat.render_priority = 40      # after the panels (31) and the windows layer (20)
	for i in range(MAX_PANELS):
		var pv := MultiMeshInstance3D.new()
		pv.name = "PanelBlocks%d" % i
		pv.multimesh = _new_mm()
		pv.material_override = text_mat
		pv.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		panels[i].add_child(pv)
		panel_blocks.append(pv)
	screen_blocks = MultiMeshInstance3D.new()
	screen_blocks.name = "ScreenTextBlocks"
	screen_blocks.multimesh = _new_mm()
	screen_blocks.material_override = text_mat
	screen_blocks.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	planes[Game.PL_WIN].add_child(screen_blocks)
	_build_idle()
	var sun := DirectionalLight3D.new()
	sun.light_energy = 0.9
	sun.rotation = Vector3(deg_to_rad(-55.0), deg_to_rad(30.0), 0.0)
	sun.shadow_enabled = false
	add_child(sun)

## A small round retro projector: dark base, metal band, a glowing ring and a lens on top. Our own simple design.
func _build_projector() -> void:
	projector = Node3D.new()
	projector.name = "Projector"
	add_child(projector)
	var dark := StandardMaterial3D.new()
	dark.albedo_color = Color(0.11, 0.11, 0.14)
	dark.roughness = 0.55
	dark.metallic = 0.35
	var band := StandardMaterial3D.new()
	band.albedo_color = Color(0.62, 0.6, 0.55)
	band.roughness = 0.35
	band.metallic = 0.8
	var base := _cyl(0.062, 0.068, 0.04, dark)
	base.position.y = 0.02
	projector.add_child(base)
	var b2 := _cyl(0.064, 0.064, 0.008, band)
	b2.position.y = 0.044
	projector.add_child(b2)
	var top := _cyl(0.05, 0.06, 0.022, dark)
	top.position.y = 0.059
	projector.add_child(top)
	_ring_mat = StandardMaterial3D.new()
	_ring_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_ring_mat.albedo_color = Color(0.45, 0.95, 1.0)
	var ring := MeshInstance3D.new()
	var tm := TorusMesh.new()
	tm.inner_radius = 0.036
	tm.outer_radius = 0.043
	tm.rings = 32
	tm.ring_segments = 8
	ring.mesh = tm
	ring.material_override = _ring_mat
	ring.position.y = 0.071
	projector.add_child(ring)
	lens = MeshInstance3D.new()
	lens.name = "Lens"
	var sm := SphereMesh.new()
	sm.radius = 0.022
	sm.height = 0.022
	sm.is_hemisphere = true
	lens.mesh = sm
	var lm := StandardMaterial3D.new()
	lm.albedo_color = Color(0.3, 0.85, 1.0)
	lm.emission_enabled = true
	lm.emission = Color(0.3, 0.85, 1.0)
	lm.emission_energy_multiplier = 1.5
	lm.roughness = 0.1
	lens.material_override = lm
	_lens_mat = lm
	lens.position.y = 0.07
	projector.add_child(lens)
	for k in range(3):   # three little feet
		var foot := _cyl(0.008, 0.01, 0.004, dark)
		var ang := TAU * k / 3.0
		foot.position = Vector3(cos(ang) * 0.05, 0.002, sin(ang) * 0.05)
		projector.add_child(foot)
	_beam = MeshInstance3D.new()
	var cm := CylinderMesh.new()
	cm.top_radius = 0.2
	cm.bottom_radius = 0.02
	cm.height = 0.2
	cm.radial_segments = 24
	cm.rings = 1
	cm.cap_top = false
	cm.cap_bottom = false
	_beam.mesh = cm
	_beam_mat = StandardMaterial3D.new()
	_beam_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_beam_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	_beam_mat.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	_beam_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	_beam_mat.depth_draw_mode = BaseMaterial3D.DEPTH_DRAW_DISABLED
	_beam_mat.albedo_color = Color(0.25, 0.6, 0.75, 0.10)
	_beam.material_override = _beam_mat
	_beam.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_beam.visible = false        # build U-2: the user found the cone's circle around the game annoying - removed
	add_child(_beam)

## Idle line above the projector, and the hold-to-close ring around it.
func _build_idle() -> void:
	idle_label = Label3D.new()
	idle_label.name = "IdleLine"
	idle_label.text = idle_text
	idle_label.font_size = 56
	idle_label.pixel_size = 0.0007
	idle_label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	idle_label.outline_size = 10
	idle_label.modulate = Color(0.55, 0.97, 1.0)
	idle_label.no_depth_test = true
	idle_label.position = Vector3(0, 0.17, 0)
	add_child(idle_label)
	hold_label = Label3D.new()
	hold_label.name = "HoldLine"
	hold_label.font_size = 44
	hold_label.pixel_size = 0.0007
	hold_label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	hold_label.outline_size = 10
	hold_label.modulate = Color(1.0, 0.7, 0.3)
	hold_label.no_depth_test = true
	hold_label.render_priority = 40
	hold_label.position = Vector3(0, 0.125, 0.04)
	hold_label.visible = false
	add_child(hold_label)
	for k in range(HOLD_SEGMENTS):
		var seg := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = Vector3(0.006, 0.006, 0.011)
		seg.mesh = bm
		var m := StandardMaterial3D.new()
		m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		m.no_depth_test = true
		m.render_priority = 40
		seg.material_override = m
		var ang := -PI * 0.5 + TAU * k / HOLD_SEGMENTS      # starts toward the player side, goes around clockwise
		seg.position = Vector3(cos(ang) * 0.09, 0.075, -sin(ang) * 0.09)
		seg.rotation.y = ang
		seg.visible = false
		add_child(seg)
		hold_segments.append(seg)
		_hold_mats.append(m)

## The game starts: the projection grows out of the lens (about 1.6 s). Off: back to only the projector.
func set_game_on(on: bool) -> void:
	if on and not _game_on:
		_opening_t = 0.0
	_game_on = on
	if not on:
		_opening_t = -1.0

func set_idle_text(t: String) -> void:
	idle_text = t
	idle_label.text = t

## Options hold: 0 = not held, 1 = the game closes now. seconds_left is shown under the ring.
func set_hold(amount: float, seconds_left: float) -> void:
	_hold = clampf(amount, 0.0, 1.0)
	var on := _hold > 0.0
	hold_label.visible = on
	if on:
		hold_label.text = "Keep holding OPTIONS to close the game\n%d" % int(ceil(seconds_left))
	var lit := int(round(_hold * HOLD_SEGMENTS))
	for k in range(HOLD_SEGMENTS):
		hold_segments[k].visible = on
		var c := Color(1.0, 0.55, 0.15, 1.0) if k < lit else Color(0.45, 0.95, 1.0, 0.25)
		_hold_mats[k].albedo_color = c

func _update_show(delta: float) -> void:
	if _game_on:
		if _opening_t >= 0.0:
			_opening_t += delta
			var t := clampf((_opening_t - 0.35) / 1.25, 0.0, 1.0)
			show_game = t * t * (3.0 - 2.0 * t)
			if _opening_t > 1.7:
				_opening_t = -1.0
				show_game = 1.0
		else:
			show_game = 1.0
	else:
		show_game = move_toward(show_game, 0.0, delta * 3.0)
	var flare := 0.0
	if _opening_t >= 0.0:
		flare = sin(clampf(_opening_t / 1.7, 0.0, 1.0) * PI)   # the ring and beam flash while the game opens
	idle_label.visible = not _game_on and show_game < 0.05
	idle_label.modulate.a = 0.75 + 0.25 * sin(_t * 2.0)
	display.visible = show_game > 0.005
	display.scale = Vector3.ONE * lerpf(0.03, 1.0, show_game)
	_ring_mat.albedo_color = Color(0.45, 0.95, 1.0) * (0.85 + 0.15 * sin(_t * (2.3 + flare * 10.0)) + flare * 0.8)
	_ring_mat.albedo_color.a = _proj_a   # (the glow above multiplies the alpha too)
	_beam_mat.albedo_color.a = (0.10 + 0.35 * flare) * maxf(show_game, flare)

## The rotate dot: a small knob in the projector's style (dark metal ball with a glowing ring), to the right of the projection.
func _build_rotate_dot() -> void:
	rotate_dot = Node3D.new()
	rotate_dot.name = "RotateDot"
	add_child(rotate_dot)
	var dark := StandardMaterial3D.new()
	dark.albedo_color = Color(0.11, 0.11, 0.14)
	dark.roughness = 0.5
	dark.metallic = 0.5
	var ball := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 0.014
	sm.height = 0.028
	sm.radial_segments = 16
	sm.rings = 8
	ball.mesh = sm
	ball.material_override = dark
	rotate_dot.add_child(ball)
	var ring := MeshInstance3D.new()
	var tm := TorusMesh.new()
	tm.inner_radius = 0.016
	tm.outer_radius = 0.019
	tm.rings = 24
	tm.ring_segments = 6
	ring.mesh = tm
	ring.material_override = _ring_mat
	rotate_dot.add_child(ring)
	rotate_dot.visible = false

func _cyl(rt: float, rb: float, h: float, m: Material) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var c := CylinderMesh.new()
	c.top_radius = rt
	c.bottom_radius = rb
	c.height = h
	c.radial_segments = 32
	c.rings = 1
	mi.mesh = c
	mi.material_override = m
	return mi

## The blue dot (the lens) only while your 3D hands are shown, so it doesn't sit under the character while you play.
func is_game_on() -> bool:
	return _game_on

func set_reveal(on: bool) -> void:
	_reveal = on

func set_lens_visible(v: bool) -> void:
	_handles_shown = v
	rotate_dot.visible = v and not auto_face
	_lens_goal = 1.0 if v else 0.0

## Build 8 (Itamar): the whole projector model goes away while your hands are together on the controller and comes back
## when they're apart. While a game runs it's quick (0.25 s); before the game starts it fades slowly (1.5 s).
## Build 13.2 (Itamar): while a game runs the projector body is hidden; only the blue dot (the lens) shows, while your
## hands are apart. Before the game starts the whole projector shows and fades with your hands (as in Build 8).
var _proj_goal := 1.0
var _reveal := false   # Release Build 3: show the projector during the game too (a Quest controller is near it)
var _proj_a := 1.0
var _lens_goal := 1.0
var _lens_a := 1.0
var _lens_mat: StandardMaterial3D
var _proj_mats: Array[BaseMaterial3D] = []
func _fade_projector(delta: float) -> void:
	var secs := 0.25 if _game_on else 1.5
	_proj_goal = 0.0 if (_game_on and not _reveal) else _lens_goal
	var a := move_toward(_proj_a, _proj_goal, delta / secs)
	var la := move_toward(_lens_a, _lens_goal, delta / secs)
	if is_equal_approx(a, _proj_a) and is_equal_approx(la, _lens_a) and not _proj_mats.is_empty():
		return
	_proj_a = a
	_lens_a = la
	if _proj_mats.is_empty():
		for n in projector.find_children("*", "MeshInstance3D", true, false):
			var m := (n as MeshInstance3D).material_override as BaseMaterial3D
			if m != null and m != _lens_mat and not _proj_mats.has(m):
				_proj_mats.append(m)
	projector.visible = a > 0.01 or la > 0.01
	for n in projector.get_children():
		if n is MeshInstance3D and n != lens:
			(n as MeshInstance3D).visible = a > 0.01
	for m in _proj_mats:
		m.transparency = BaseMaterial3D.TRANSPARENCY_DISABLED if a >= 0.999 else BaseMaterial3D.TRANSPARENCY_ALPHA
		m.albedo_color.a = a
		if m.emission_enabled:
			m.emission_energy_multiplier = 1.5 * a
	if _lens_mat:
		_lens_mat.transparency = BaseMaterial3D.TRANSPARENCY_DISABLED if la >= 0.999 else BaseMaterial3D.TRANSPARENCY_ALPHA
		_lens_mat.albedo_color.a = la
		_lens_mat.emission_energy_multiplier = 1.5 * la   # the lens glows: fade its light too
	lens.visible = la > 0.01

## The rotate dot sits to the right of the projection; its distance follows the board size.
func rotate_dot_local() -> Vector3:
	return Vector3(board_width * 0.5 + 0.05, BASE_H * 0.5, 0.0)

func near_rotate_dot(p: Vector3, reach := 0.05) -> bool:
	return rotate_dot.visible and to_local(p).distance_to(rotate_dot_local()) < reach

## Call every frame. cam_pos = the headset position (world space).
func update(delta: float, cam_pos: Vector3) -> void:
	_fade_projector(delta)
	_t += delta
	_cam_pos = cam_pos
	var want := "board" if (game.on_map() and not game.in_battle()) else "screen"
	if want != _want:
		_want = want
		_want_t = 0.0
	else:
		_want_t += delta
	if _want != _mode and _want_t >= MODE_HOLD:
		_mode = _want
		_settle_t = SETTLE
	# Build 13.2: while the view hasn't caught up with the game (and for a moment after, while the new view's blocks are
	# built), the game is frozen - no hits you can't see
	_settle_t = maxf(_settle_t - delta, 0.0)
	game.set_view_wait(_want != _mode or _settle_t > 0.0)
	var goal := 1.0 if _mode == "board" else 0.0
	_blend = goal   # Build 5: switches instantly, like the game itself (no slide between the map and battles)
	_layout(delta)
	_update_show(delta)

func mode() -> String:
	return _mode

func blend() -> float:
	return _blend

## The board's frame (local to this node): origin = board centre, x right, y = up out of the board, z toward you.
## Tilted about its near edge by the map tilt: the far edge rises toward you.
func board_frame() -> Transform3D:
	var h := board_width * PX_H / PX_W
	var a := deg_to_rad(clampf(tilt_deg, 0.0, 80.0))
	var c := Vector3(0, BASE_H + 0.012, 0)
	return Transform3D(Basis.IDENTITY, c + Vector3(0, 0, h * 0.5)) * Transform3D(Basis(Vector3.RIGHT, a), Vector3.ZERO) \
		* Transform3D(Basis.IDENTITY, Vector3(0, 0, -h * 0.5))

var _prof_on := OS.has_environment("UT_PROFL")
var prof_t := [0, 0, 0, 0, 0]
var prof_f := [0, 0, 0]   # tests: figures get / count / buffer (us)   # tests: planes / figures / beam / panels / blocks (us)

func _layout(delta: float) -> void:
	var _t0 := Time.get_ticks_usec()
	var s := board_width
	var h := s * PX_H / PX_W
	var e := _blend * _blend * (3.0 - 2.0 * _blend)
	var to_cam := to_local(_cam_pos)
	to_cam.y = 0.0
	rotate_dot.position = rotate_dot_local()
	rotate_dot.visible = _handles_shown and not auto_face
	var yaw_goal := atan2(to_cam.x, to_cam.z) if (to_cam.length() > 0.05 and auto_face) else 0.0
	_screen_yaw = lerp_angle(_screen_yaw, yaw_goal, clampf(delta * 3.0, 0.0, 1.0))
	var screen_basis := Basis(Vector3.UP, _screen_yaw) * Basis(Vector3.RIGHT, deg_to_rad(-15.0))
	# Build 13.2 (Itamar): the flat screen sits low - its bottom edge 2 cm over the table (was above the projector, 10.5 cm)
	# and 4 cm back, so the blue dot stays in front of it (the projector body is hidden while a game runs)
	var screen_center := Vector3(0, SCREEN_BOTTOM + h * 0.5, -0.04)
	var bf := board_frame()
	var flat := Basis(Vector3.RIGHT, -PI * 0.5)   # a picture plane lying in the board
	for k in range(STACK.size()):
		var i: int = STACK[k]
		var mi := planes[i]
		var m := plane_mats[i]
		var vis := true
		var alpha := 1.0
		if flat_view:
			vis = (i == Game.PL_BACK)
		elif i == Game.PL_WIN:
			alpha = 1.0 - e   # on the board the windows move to the panels
		vis = vis and alpha > 0.01
		mi.visible = vis
		var ks := float(k)
		var sx := Transform3D(screen_basis, screen_center + screen_basis * Vector3(0, 0, ks * layer_gap * 0.6))
		var bx := bf * Transform3D(flat, Vector3(0, ks * layer_gap, 0))
		var b := sx.basis.slerp(bx.basis.orthonormalized(), e)
		mi.transform = Transform3D(b.scaled(Vector3(s, s, s)), sx.origin.lerp(bx.origin, e))   # placed even while hidden
		if not vis:
			continue
		m.set_shader_parameter("tex", game.frame_tex if flat_view else game.plane_tex[i])
		m.set_shader_parameter("opacity", alpha * show_game)
		m.set_shader_parameter("holo", holo)
		m.set_shader_parameter("scanlines", scanlines)
		m.set_shader_parameter("solid_black", 1.0 if (i == Game.PL_BACK and holo < 0.05) else 0.0)
		# 6.1: black on the objects layer is the game's shadow shapes (Snowdin's black trees you walk behind): solid, never
		# see-through, whatever the hologram look - Frisk still disappears behind them like in the game
		m.set_shader_parameter("keep_black", 1.0 if (i == Game.PL_OBJ and keep_shadows) else 0.0)
		m.set_shader_parameter("edge_fade", lerpf(0.02, 0.09, e))
	var _t1 := Time.get_ticks_usec()
	_layout_figures(s, screen_basis, screen_center, bf, e)
	var _t2 := Time.get_ticks_usec()
	var top_y := lerpf(screen_center.y - h * 0.5, (bf * Vector3(0, 0, h * 0.5)).y, e)
	var beam_len := maxf(top_y - 0.07, 0.01)
	_beam.position.y = 0.07 + beam_len * 0.5
	(_beam.mesh as CylinderMesh).height = beam_len
	(_beam.mesh as CylinderMesh).top_radius = lerpf(s * 0.45, s * 0.55, e)
	_beam_mat.albedo_color.a = 0.10 * (1.0 - 0.5 * e)
	var _t3 := Time.get_ticks_usec()
	_layout_panels(delta, e, s, bf)
	var _t4 := Time.get_ticks_usec()
	_layout_blocks(s)
	var _t5 := Time.get_ticks_usec()
	if _prof_on:
		prof_t[0] += _t1 - _t0; prof_t[1] += _t2 - _t1; prof_t[2] += _t3 - _t2; prof_t[3] += _t4 - _t3; prof_t[4] += _t5 - _t4

## Voxel figures: on the map each figure stands up at its feet on the board (tilting with it); elsewhere the sprites get
## thickness in place.
func _layout_figures(s: float, screen_basis: Basis, screen_center: Vector3, bf: Transform3D, e: float) -> void:
	figures.visible = voxels and not flat_view
	if not figures.visible:
		return
	var standing := _mode == "board"
	var tilt := clampf(tilt_deg, 0.0, 80.0)
	if game.serial != _vox_serial or standing != _vox_standing or not is_equal_approx(tilt, _vox_tilt):
		_vox_serial = game.serial
		_vox_standing = standing
		_vox_tilt = tilt
		var _a0 := Time.get_ticks_usec()
		var buf := game.voxels(standing, VOXEL_DEPTH if standing else SCREEN_VOXEL_DEPTH, VOXEL_MAX, tilt)
		var _a1 := Time.get_ticks_usec()
		var n := buf.size() / 16
		if figures.multimesh.instance_count != n:   # 15.4: a new count re-creates the GPU buffer - only when it changes
			figures.multimesh.instance_count = n
		var _a2 := Time.get_ticks_usec()
		if n > 0:
			figures.multimesh.buffer = buf
		if _prof_on:
			prof_f[0] += _a1 - _a0; prof_f[1] += _a2 - _a1; prof_f[2] += Time.get_ticks_usec() - _a2
	var px := s / PX_W
	var k := float(STACK.find(Game.PL_OBJ))
	if standing:
		k = float(STACK.find(Game.PL_FLOOR))   # build U-2: feet ON the floor layer (they floated one layer above it)
		# build 1.2: the figures never rotate - they stand straight up like figurines. Their feet sit on the tilted board
		# (the tilt is applied to each figure's position in UndertaleHost.get_voxels), a layer step above the board.
		var center := Vector3(0, BASE_H + 0.012, 0)
		figures.transform = Transform3D(Basis.IDENTITY.scaled(Vector3(px, px, px)), center + bf.basis.y.normalized() * (k * layer_gap))
	else:
		var sp := screen_center + screen_basis * Vector3(0, 0, k * layer_gap * 0.6)
		figures.transform = Transform3D(screen_basis.slerp((bf.basis * Basis(Vector3.RIGHT, -PI * 0.5)).orthonormalized(), e).scaled(Vector3(px, px, px)), sp)

func _new_mm() -> MultiMesh:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	var bm := BoxMesh.new()
	bm.size = Vector3.ONE
	mm.mesh = bm
	return mm

func _set_mm(mmi: MultiMeshInstance3D, buf: PackedFloat32Array) -> void:
	var n := buf.size() / 16
	if mmi.multimesh.instance_count != n:   # 15.4: a new count re-creates the GPU buffer - only when it changes
		mmi.multimesh.instance_count = n
	if n > 0:
		mmi.multimesh.buffer = buf

## Build 5: walls stand on the board like the figures (only on the map), pop-out blocks on the panels / screen text.
func _layout_blocks(s: float) -> void:
	var standing := _mode == "board"
	walls.visible = walls_on and standing and not flat_view
	walls.transform = figures.transform
	if walls.visible and game.serial != _wall_serial:
		_wall_serial = game.serial
		var wb: PackedFloat32Array = game.walls(wall_height, WALL_MAX, clampf(tilt_deg, 0.0, 80.0))
		if not (wb.size() == 1 and wb[0] < 0.0):   # 15.2: [-1] = the same walls as last time (nothing to send)
			_set_mm(walls, wb)
	var tb := text_blocks and voxels and not flat_view
	if game.serial != _text_serial:
		_text_serial = game.serial
		for i in range(MAX_PANELS):
			if tb and panels[i].visible and i < _panel_rects.size():
				var r: Rect2i = _panel_rects[i][0]
				_set_mm(panel_blocks[i], game.win_voxels(Rect2i(r.position * 2, r.size * 2), TEXT_DEPTH, TEXT_MAX))
			else:
				panel_blocks[i].multimesh.instance_count = 0
		if tb and not standing and planes[Game.PL_WIN].visible:
			_set_mm(screen_blocks, game.win_voxels(Rect2i(0, 0, 640, 480), TEXT_DEPTH, TEXT_MAX))
		else:
			screen_blocks.multimesh.instance_count = 0
	# units: the panel quads are in metres (1 game pixel = s / PX_W * panel_zoom); blocks are 640-pixels = half that
	var ppx := s / PX_W * panel_zoom * 0.5
	for i in range(MAX_PANELS):
		panel_blocks[i].transform = Transform3D(Basis.IDENTITY.scaled(Vector3(ppx, ppx, ppx)), Vector3(0, 0, 0.0005))
	# the screen's windows plane: quad 1 wide = 640 pixels
	# in front of the screen's 3D figures (they stick out SCREEN_VOXEL_DEPTH game pixels): e.g. the text in a 3D speech bubble
	screen_blocks.transform = Transform3D(Basis.IDENTITY.scaled(Vector3(1.0 / 640.0, 1.0 / 640.0, 1.0 / 640.0)), Vector3(0, 0, (SCREEN_VOXEL_DEPTH + 0.5) * 2.0 / 640.0))

## Compact layout of the window boxes: keep their left-right places, close the empty rows between them (at most
## PANEL_GAP_PX), so e.g. the command window, the money window and the HP/PP boxes sit close together.
## Returns [[Rect2i box, Vector2 place on the panel in game pixels (y down from the top)], ...] and the total height.
static func compact_layout(boxes: Array) -> Array:
	var sorted := boxes.duplicate()
	sorted.sort_custom(func(a, b): return a.position.y < b.position.y)
	# rows taken by windows, merged into bands
	var bands: Array = []
	for r in sorted:
		var top: int = r.position.y
		var bot: int = r.position.y + r.size.y
		if bands.is_empty() or top > int(bands[-1][1]):
			bands.append([top, bot])
		else:
			bands[-1][1] = maxi(int(bands[-1][1]), bot)
	var shift := {}
	var cursor := 0
	var prev_end := -1
	for bd in bands:
		var gap := 0 if prev_end < 0 else mini(int(bd[0]) - prev_end, PANEL_GAP_PX)
		var new_top := cursor + gap
		shift[bd[0]] = new_top - int(bd[0])
		cursor = new_top + int(bd[1]) - int(bd[0])
		prev_end = int(bd[1])
	var out: Array = []
	for r in sorted:
		var off := 0
		for bd in bands:
			if r.position.y >= int(bd[0]) and r.position.y < int(bd[1]):
				off = shift[bd[0]]
		out.append([r, Vector2(r.position.x, r.position.y + off)])
	return [out, cursor]

## The windows panels: only in board mode, only while windows are open. One panel per window box, with exactly the
## windows layer's pixels inside it, above the board's far edge, tilted toward you, drawn on top of everything.
func _layout_panels(delta: float, e: float, s: float, bf: Transform3D) -> void:
	var boxes: Array = game.window_boxes
	var show := e > 0.5 and boxes.size() > 0 and not flat_view and show_game > 0.98
	_panel_a = move_toward(_panel_a, 1.0 if show else 0.0, delta * 6.0)
	if show:
		var lay := compact_layout(boxes)
		_panel_rects = lay[0]
		_panel_height = int(lay[1])
	var any := _panel_a > 0.01 and not _panel_rects.is_empty()
	for i in range(MAX_PANELS):
		var on := any and i < _panel_rects.size()
		panels[i].visible = on
		panel_frames[i].visible = on
	if not any:
		return
	var h := s * PX_H / PX_W
	var px := s / PX_W * panel_zoom   # metres per game pixel on the panels
	var total_h := _panel_height * px
	# anchor: just beyond the board's far ("north") edge, a little above it
	var far_edge := bf * Vector3(0, layer_gap * 5.0 + 0.02, -h * 0.5 - 0.02)
	var center := far_edge + Vector3(0, total_h * 0.5 + 0.02, 0)
	center += bf.basis.y.normalized() * (game.panel_lift * s / PX_W)   # Build 12: above the Pop outs (outsideworld, onionsan)
	var to_cam := to_local(_cam_pos) - center
	var yaw := atan2(to_cam.x, to_cam.z) if auto_face else 0.0
	var flat := Vector2(to_cam.x, to_cam.z).length()
	var pitch := clampf(atan2(to_cam.y, flat), deg_to_rad(-10.0), deg_to_rad(55.0)) if auto_face else deg_to_rad(25.0)
	var b := Basis(Vector3.UP, yaw) * Basis(Vector3.RIGHT, -pitch)
	for i in range(mini(_panel_rects.size(), MAX_PANELS)):
		var r: Rect2i = _panel_rects[i][0]
		var at: Vector2 = _panel_rects[i][1]
		var pm := panel_mats[i]
		pm.set_shader_parameter("uv_rect", Vector4(r.position.x / PX_W, r.position.y / PX_H, r.size.x / PX_W, r.size.y / PX_H))
		pm.set_shader_parameter("opacity", _panel_a)
		(panels[i].mesh as QuadMesh).size = Vector2(r.size.x * px, r.size.y * px)
		(panel_frames[i].mesh as QuadMesh).size = Vector2(r.size.x * px + 0.008, r.size.y * px + 0.008)
		var local := Vector3((at.x + r.size.x * 0.5 - PX_W * 0.5) * px, total_h * 0.5 - (at.y + r.size.y * 0.5) * px, 0.0)
		panels[i].transform = Transform3D(b, center + b * local)
		panel_frames[i].transform = Transform3D(b, center + b * local - b.z * 0.002)

var _panel_height := 0

# ------------------------------------------------------------------ placing it on the table

func near_projector(p: Vector3, reach := 0.09) -> bool:
	var l := to_local(p)
	return Vector2(l.x, l.z).length() < reach and l.y > -0.04 and l.y < 0.14

## Turn the whole projection about the projector (used by the rotate dot).
func set_yaw(yaw: float) -> void:
	global_basis = Basis(Vector3.UP, yaw)

func get_yaw() -> float:
	return global_basis.get_euler().y

func face_player(cam_pos: Vector3) -> void:
	var d := cam_pos - global_position
	d.y = 0.0
	if d.length() < 0.05:
		return
	global_basis = Basis(Vector3.UP, atan2(d.x, d.z))

func set_board_width(w: float) -> void:
	board_width = clampf(w, 0.2, 1.2)
