extends SceneTree
## Level editor check (real rendering under xvfb, the game threaded like the real app). Env: OUT=<prefix for pictures>.

var main
var fails := 0

func _initialize() -> void:
	_run()

func ok(cond: bool, what: String) -> void:
	print(("PASS  " if cond else "FAIL  ") + what)
	if not cond:
		fails += 1

func key(code: Key) -> void:
	for down in [true, false]:
		var e := InputEventKey.new()
		e.keycode = code
		e.pressed = down
		Input.parse_input_event(e)
		await process_frame

func wait(sec: float) -> void:
	await create_timer(sec).timeout

func shot(name: String) -> void:
	await wait(0.4)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + name + ".png")

func _msg_of(ed) -> String:
	return ed._msg

func walls_total() -> int:
	return main.game.host.get_walls(1.0, 60000, 0.0).size()

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	await key(KEY_F2)
	await wait(1.5)
	var ed: LevelEditor = main.editor
	ok(ed != null and ed.visible, "F2 opens the editor")
	ok(g.is_playing(), "the game was started for it")
	ok(g.vol_master == 0.0, "no game sound in the editor")
	ok(ed._all_rooms.size() > 300, "room list: %d rooms" % ed._all_rooms.size())
	ed.search.text = "ruins5"
	ed._fill_rooms()
	var idx := -1
	for i in range(ed.room_list.item_count):
		if ed.room_list.get_item_metadata(i) == "room_ruins5":
			idx = i
	ok(idx >= 0, "search finds room_ruins5")
	ed.room_list.select(idx)
	await ed._on_room_pick(idx)
	await wait(1.0)
	ok(ed.room_name == "room_ruins5", "picking it goes there (%s, %d x %d)" % [ed.room_name, ed.room_size.x, ed.room_size.y])
	var f0: int = g.game_frame
	await wait(1.0)
	await shot("1_ruins5")
	# the keys never reach the panel's lists / buttons
	ok(ed.room_list.focus_mode == Control.FOCUS_NONE, "the room list never takes the keyboard")
	var sel_before := ed.room_list.get_selected_items()
	ed.room_list.grab_focus()
	await key(KEY_DOWN)
	await key(KEY_S)
	ok(ed.room_list.get_selected_items() == sel_before and ed.room_name == "room_ruins5", "Down / S don't scroll the room list")
	# 2D zoom around the mouse
	var mpos: Vector2 = ed.map.size * Vector2(0.3, 0.6)
	var under: Vector2i = ed._to_room(mpos)
	ed._zoom_map(mpos, true)
	ed._zoom_map(mpos, true)
	ok(ed.map_zoom > 1.5 and (ed._to_room(mpos) - under).length() <= 1.5, "wheel zooms the 2D map x%.2f, the point under the mouse stays (%s / %s)" % [ed.map_zoom, under, ed._to_room(mpos)])
	await shot("1b_zoomed")
	for i in range(6):
		ed._zoom_map(mpos, false)
	ok(ed.map_zoom == 1.0, "and back out")
	# move the view
	ed._want = Vector2i(200, 0)
	await wait(0.8)
	ok(ed.view.x == 200, "the view moves (now at %d)" % ed.view.x)
	var auto_walls := walls_total()
	# draw a raised box with the rectangle tool
	ed._set_tool("raise")
	ed.height = 30
	ed._press(Vector2i(300, 150), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(360, 200), MOUSE_BUTTON_LEFT)
	await wait(0.6)
	var room: Dictionary = main.layouts.rooms.get("room_ruins5", {})
	ok((room.get("shapes", []) as Array).size() == 1, "a Raise shape is in the layout")
	ok(FileAccess.file_exists(main.layouts.path), "saved to " + main.layouts.path)
	var w1 := walls_total()
	ok(auto_walls == 0, "no automatic walls any more (only the editor's shapes)")
	ok(w1 > 0, "the Raise shape is 3D (%d floats)" % w1)
	await shot("2_raised")
	# texture + stand up shape
	ed._set_tool("texture")
	ed._press(Vector2i(230, 30), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(260, 60), MOUSE_BUTTON_LEFT)
	ok(ed.cur_tex.size() == 4, "texture taken")
	ed._set_tool("stand")
	ed._press(Vector2i(400, 20), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(440, 80), MOUSE_BUTTON_LEFT)
	await wait(0.6)
	ok((room.get("shapes", []) as Array).size() == 2 and (room["shapes"][1] as Dictionary).has("tex"), "Stand up shape with the texture")
	# brush
	ed.shape_opt.select(1)
	ed.brush = true
	ed._set_tool("lower")
	ed._press(Vector2i(240, 170), MOUSE_BUTTON_LEFT)
	for x in range(240, 290, 4):
		ed._drag_to = Vector2i(x, 170)
		ed._brush_at(ed._drag_to)
	ed._release(Vector2i(290, 170), MOUSE_BUTTON_LEFT)
	await wait(0.6)
	ok((room["shapes"] as Array).size() > 4, "brush made %d cells" % ((room["shapes"] as Array).size() - 2))
	await shot("3_more")
	# undo
	var n_before: int = (room["shapes"] as Array).size()
	ed._undo_last()
	room = main.layouts.rooms.get("room_ruins5", {})
	ok((room["shapes"] as Array).size() == 2, "undo takes back the whole brush stroke (%d -> %d)" % [n_before, (room["shapes"] as Array).size()])
	# erase
	ed.brush = false
	ed._set_tool("erase")
	ed._press(Vector2i(320, 170), MOUSE_BUTTON_LEFT)
	room = main.layouts.rooms.get("room_ruins5", {})
	ok((room["shapes"] as Array).size() == 1, "erase removes the box")
	# objects: the player
	var pos := g.console("where")
	print("where: ", pos)
	var sp := pos.split(" ")
	var px := int(sp[5].trim_suffix(",")) if sp.size() > 6 else 0
	var py := int(sp[6]) if sp.size() > 6 else 0
	ed._want = Vector2i(maxi(0, px - 160), 0)
	await wait(0.8)
	ed._set_tool("stand")
	ed._press(Vector2i(px + 9, py + 20), MOUSE_BUTTON_RIGHT)
	await wait(0.3)
	ok(ed._obj_pick == "obj_mainchara", "Objects: clicking the player finds '%s'" % ed._obj_pick)
	ed._on_obj_mode(2)
	ed.obj_menu.hide()
	room = main.layouts.rooms.get("room_ruins5", {})
	ok((room.get("objects", {}) as Dictionary).get("obj_mainchara", "") == "flat", "the player set to Flat")
	await wait(0.6)
	await shot("4_objects")
	# texture: right-drag places it
	ed._set_tool("texture")
	ed._press(Vector2i(500, 150), MOUSE_BUTTON_RIGHT)
	ed._release(Vector2i(560, 200), MOUSE_BUTTON_RIGHT)
	room = main.layouts.rooms.get("room_ruins5", {})
	ok((room["shapes"] as Array).back()["type"] == "paint", "right-drag places the texture")
	# the 3D room view: the whole room as one model
	ed.set_mode3d(true)
	var t0 := Time.get_ticks_msec()
	while (ed.model == null or not ed.model.visible or ed.model.picture == null) and Time.get_ticks_msec() - t0 < 15000:
		await process_frame
	ok(ed.model != null and ed.model.visible and ed.model.picture.get_width() == 1200, "3D room view: the whole room (%s)" % (str(ed.model.picture.get_size()) if ed.model and ed.model.picture else "none"))
	ok(not main.holo.visible, "the game's hologram is hidden meanwhile")
	ok(ed.model._mesh_i.mesh != null and ed.model._mesh_i.mesh.get_surface_count() >= 2, "the model has the floor and the shapes")
	await wait(0.5)
	await shot("5_room3d")
	# draw in 3D: a click on the screen lands on the room's floor
	var cam: Camera3D = main.camera
	var target: Vector3 = ed.model.global_transform * ed.model.at(100, 200)
	var sp3 := cam.unproject_position(target)
	var hit: Variant = ed._room_at_screen(sp3)
	ok(hit != null and absi(hit.x - 100) <= 2 and absi(hit.y - 200) <= 2, "a click in 3D finds the room pixel under it (%s)" % str(hit))
	ed._set_tool("raise")
	ed._press(Vector2i(60, 160), MOUSE_BUTTON_LEFT)
	ed._motion(Vector2i(120, 220))
	ed._release(Vector2i(120, 220), MOUSE_BUTTON_LEFT)
	await wait(0.4)
	await shot("6_room3d_drawn")
	main._orb_dist *= 0.45
	main._orb_yaw += 0.5
	main._orb_dirty = true
	await shot("7_room3d_close")
	room = main.layouts.rooms.get("room_ruins5", {})
	ok((room["shapes"] as Array).back()["type"] == "raise", "drawn in the 3D view")
	# move a shape: hold the right button on it, WASD + Up / Down
	var box: Dictionary = (room["shapes"] as Array).back()
	var bx := int(box["x"])
	var bh := int(box["height"])
	ed._press(Vector2i(90, 190), MOUSE_BUTTON_RIGHT)
	ok(ed._moving == box, "right button on a shape picks it to move")
	for kc in [KEY_D, KEY_D, KEY_D, KEY_UP, KEY_UP]:
		var e := InputEventKey.new()
		e.keycode = kc
		e.pressed = true
		ed._move_key(e)
	ed._release(Vector2i(90, 190), MOUSE_BUTTON_RIGHT)
	ok(int(box["x"]) == bx + 3 and int(box["height"]) == bh + 2 and ed._moving == null, "D x3 moved it 3 px, Up x2 made the box 2 px taller")
	# a standing wall moved up
	ed._set_tool("stand")
	ed._press(Vector2i(200, 40), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(240, 90), MOUSE_BUTTON_LEFT)
	var wall: Dictionary = (room["shapes"] as Array).back()
	ok(ed._sel == wall, "the new shape is selected (handles)")
	var w0 := int(wall["w"])
	var right := int(wall["x"]) + w0 - 1
	var mid := int(wall["y"]) + int(wall["h"]) / 2
	ok(ed._handle_at(Vector2i(right, mid)) == "r", "its right edge is a handle")
	ed._press(Vector2i(right, mid), MOUSE_BUTTON_LEFT)
	ed._motion(Vector2i(right + 20, mid))
	ed._release(Vector2i(right + 20, mid), MOUSE_BUTTON_LEFT)
	ok(int(wall["w"]) == w0 + 20 and (room["shapes"] as Array).back() == wall, "dragging the right edge made it 20 px wider (no new shape)")
	var bot := int(wall["y"]) + int(wall["h"]) - 1
	ed._press(Vector2i(int(wall["x"]), bot), MOUSE_BUTTON_LEFT)
	ed._motion(Vector2i(int(wall["x"]) + 5, bot + 10))
	ed._release(Vector2i(int(wall["x"]) + 5, bot + 10), MOUSE_BUTTON_LEFT)
	ok(int(wall["w"]) == w0 + 15 and int(wall["h"]) == 51 + 10, "the bottom-left corner moves two edges (%d x %d)" % [int(wall["w"]), int(wall["h"])])
	ed._press(Vector2i(220, 60), MOUSE_BUTTON_RIGHT)
	for i in range(10):
		var e2 := InputEventKey.new()
		e2.keycode = KEY_UP
		e2.pressed = true
		ed._move_key(e2)
	ed._release(Vector2i(220, 60), MOUSE_BUTTON_RIGHT)
	ok(int(wall.get("lift", 0)) == 10, "Up x10 lifted the wall 10 px")
	ok(wall.has("sx") and int(wall["sx"]) == int(wall["x"]), "moving remembers where its picture comes from")
	ed._press(Vector2i(int(wall["x"]) + 5, int(wall["y"]) + 5), MOUSE_BUTTON_RIGHT)
	for i in range(12):
		var e3 := InputEventKey.new()
		e3.keycode = KEY_D
		e3.pressed = true
		ed._move_key(e3)
	ed._release(Vector2i(0, 0), MOUSE_BUTTON_RIGHT)
	ok(int(wall["x"]) == int(wall["sx"]) + 12, "D x12: the wall moved 12 px, its picture stays its own")
	ok(main.layouts.to_runner_text().contains(" %d %d %d" % [int(wall["sx"]), int(wall["sy"]), int(wall.get("depth", 0))]), "the game is told where the picture comes from")
	var saved := FileAccess.get_file_as_string(main.layouts.path)
	ok(saved.contains("\"lift\": 10"), "the lift is saved")
	main._orb_dirty = true
	await shot("8_moved")
	# Pop out: a painted patch becomes a standing voxel figure
	ed._set_tool("figure")
	ed.brush = false
	ed._press(Vector2i(980, 30), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(1000, 60), MOUSE_BUTTON_LEFT)
	await wait(0.6)
	ok((room["shapes"] as Array).back()["type"] == "figure", "Pop out shape added")
	main._orb_dirty = true
	await shot("8b_figure")
	# see-through: pixel stroke and fill
	ed._set_tool("clearpx")
	ed._press(Vector2i(300, 120), MOUSE_BUTTON_LEFT)
	ed._motion(Vector2i(340, 120))
	ed._motion(Vector2i(340, 130))
	ed._release(Vector2i(340, 130), MOUSE_BUTTON_LEFT)
	var clears := 0
	var cpx := 0
	for sh in room["shapes"]:
		if sh["type"] == "clear":
			clears += 1
			cpx += int(sh["w"]) * int(sh["h"])
	ok(cpx == 51 and clears <= 11, "pixel stroke: 51 see-through pixels as %d rectangles" % clears)
	ed._set_tool("clearfill")
	var c0 := cpx
	await ed._clear_fill(Vector2i(700, 120))
	cpx = 0
	for sh in room["shapes"]:
		if sh["type"] == "clear":
			cpx += int(sh["w"]) * int(sh["h"])
	ok(cpx > c0 + 100, "fill: %d more see-through pixels" % (cpx - c0))
	await wait(0.5)
	await shot("9_seethrough")
	# the Texture tool on a standing face (3D): a ray straight at a wall's front
	ed._set_tool("stand")
	ed._press(Vector2i(600, 30), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(639, 79), MOUSE_BUTTON_LEFT)
	var front: Dictionary = (room["shapes"] as Array).back()
	var o := ed.model.at(620, 120, 25)
	var hit3: Dictionary = ed.model.pick(o, Vector3(0, 0, -1), room["shapes"])
	ok(not hit3.is_empty() and hit3["shape"] == front and hit3["face"] == "front", "a ray at the wall finds its front")
	var px3: Variant = ed.model.face_pixel(hit3, o, Vector3(0, 0, -1)) if not hit3.is_empty() else null
	ok(px3 != null and absi(px3.x - 620) <= 1 and absi(px3.y - 55) <= 1, "25 px up its front = picture pixel (620, 55): %s" % str(px3))
	var side_o := ed.model.at(700, 75, 20)
	var hit4: Dictionary = ed.model.pick(side_o, Vector3(-1, 0, 0), room["shapes"])
	ok(not hit4.is_empty() and hit4["face"] == "side", "a ray at its end finds a side")
	ed._set_tool("texture")
	ed.cur_tex = [230, 30, 16, 16]
	ed._drag_from = Vector2i(605, 40)
	ed._drag_button = MOUSE_BUTTON_RIGHT
	ed._release(Vector2i(625, 60), MOUSE_BUTTON_RIGHT)
	ok((room["shapes"] as Array).back()["type"] == "paint", "a texture placed on the wall's front (its picture)")
	main._orb_dirty = true
	await shot("8c_wall_textured")
	# Upper: Lower the other way, moved up / down the same way
	ed._set_tool("upper")
	ed.height = 12
	ed._press(Vector2i(760, 140), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(799, 169), MOUSE_BUTTON_LEFT)
	var upr: Dictionary = (room["shapes"] as Array).back()
	ed._press(Vector2i(770, 150), MOUSE_BUTTON_RIGHT)
	for kc in [KEY_UP, KEY_UP, KEY_UP, KEY_D]:
		var e6 := InputEventKey.new()
		e6.keycode = kc
		e6.pressed = true
		ed._move_key(e6)
	ed._release(Vector2i(0, 0), MOUSE_BUTTON_RIGHT)
	ok(upr["type"] == "upper" and int(upr["height"]) == 15 and int(upr["x"]) == 761, "Upper: Up x3 = 3 px higher, D moved it (%s)" % str(upr))
	var hit6: Dictionary = ed.model.pick(ed.model.at(780, 155, 40), Vector3(0, -1, 0), room["shapes"])
	ok(not hit6.is_empty() and hit6["shape"] == upr and hit6["face"] == "top", "in 3D it has a top you can draw on")
	# a Lower in 3D: looking into it finds its bottom; aiming at its inner wall finds a side
	ed._set_tool("lower")
	ed.height = 20
	ed._press(Vector2i(820, 140), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(859, 179), MOUSE_BUTTON_LEFT)
	var low: Dictionary = (room["shapes"] as Array).back()
	var o7 := ed.model.at(840, 160, 30)
	var hit7: Dictionary = ed.model.pick(o7, Vector3(0, -1, 0), room["shapes"])
	ok(not hit7.is_empty() and hit7["shape"] == low and hit7["face"] == "bottom", "looking down into a Lower finds its bottom")
	var px7: Variant = ed.model.face_pixel(hit7, o7, Vector3(0, -1, 0)) if not hit7.is_empty() else null
	ok(px7 != null and absi(px7.x - 840) <= 1 and absi(px7.y - 160) <= 1, "its bottom is its own picture (%s)" % str(px7))
	var o8 := ed.model.at(840, 160, -10)
	var hit8: Dictionary = ed.model.pick(o8, Vector3(1, 0, 0), room["shapes"])
	ok(not hit8.is_empty() and hit8["shape"] == low and hit8["face"] == "side", "inside it, its wall is a side (texture: right-click)")
	low["tex"] = [230, 30, 16, 16]
	front["tex"] = [230, 30, 16, 16]
	ed._commit("t")
	main._orb_yaw += 1.2
	main._orb_dirty = true
	await shot("8d_textured_sides")
	main._orb_yaw -= 1.2
	main._orb_dirty = true
	# Join walls: two Stand up walls (on the room's real bricks, 220-249 and 290-319), the gap between becomes wall
	ed._set_tool("stand")
	ed._press(Vector2i(160, 2), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(199, 49), MOUSE_BUTTON_LEFT)
	var wa: Dictionary = (room["shapes"] as Array).back()
	ed._press(Vector2i(260, 2), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(299, 49), MOUSE_BUTTON_LEFT)
	var wb: Dictionary = (room["shapes"] as Array).back()
	ed._set_tool("join")
	ed._press(Vector2i(270, 20), MOUSE_BUTTON_LEFT)   # the right one first: the order doesn't matter
	await ed._join_click(wa)
	await wait(0.3)
	var joined: Dictionary = (room["shapes"] as Array).back()
	ok(joined["type"] == "stand" and int(joined["x"]) == 200 and int(joined["w"]) == 60 and int(joined["y"]) == 2 and int(joined["h"]) == 48, "Join walls: the gap 200-259 is a wall now, same top and bottom (%s)" % str(joined))
	var paint: Dictionary = (room["shapes"] as Array)[(room["shapes"] as Array).size() - 2]
	ok(paint["type"] == "paint" and int((paint["tex"] as Array)[2]) < 40, "its picture is the left wall's bricks, repeating every %d px" % int((paint["tex"] as Array)[2]))
	print("join: ", _msg_of(ed))
	# walls at different depths, touching: the front one reaches back to the other
	ed._set_tool("stand")
	ed._press(Vector2i(300, 9), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(339, 69), MOUSE_BUTTON_LEFT)
	var wc: Dictionary = (room["shapes"] as Array).back()
	ed._set_tool("join")
	await ed._join_click(wb)
	await ed._join_click(wc)
	ok(int(wc.get("depth", 0)) == 20 and wc.has("tex"), "Join walls at different depths: the front one goes 20 px back, its end textured (%s)" % _msg_of(ed))
	# See-through: area (drag a rectangle)
	ed._set_tool("cleararea")
	ed.brush = false
	var nclear_px := 0
	ed._press(Vector2i(700, 150), MOUSE_BUTTON_LEFT)
	ed._release(Vector2i(719, 159), MOUSE_BUTTON_LEFT)
	for sh in room["shapes"]:
		if sh["type"] == "clear" and Rect2i(int(sh["x"]), int(sh["y"]), int(sh["w"]), int(sh["h"])).has_point(Vector2i(710, 155)):
			nclear_px += 1
	ok(nclear_px == 1, "See-through: area made the dragged rectangle see-through")
	# a tool dragged on a wall's front in 3D works on that wall's picture (here: Pop out)
	ed._set_tool("figure")
	var hit5: Dictionary = ed.model.pick(ed.model.at(620, 120, 25), Vector3(0, 0, -1), room["shapes"])
	var a5: Variant = ed.model.face_pixel(hit5, ed.model.at(612, 120, 30), Vector3(0, 0, -1))
	var b5: Variant = ed.model.face_pixel(hit5, ed.model.at(628, 120, 15), Vector3(0, 0, -1))
	ed._press(a5, MOUSE_BUTTON_LEFT)
	ed._release(b5, MOUSE_BUTTON_LEFT)
	var fig5: Dictionary = (room["shapes"] as Array).back()
	ok(fig5["type"] == "figure" and int(fig5["x"]) == 611 and int(fig5["y"]) == 50 and int(fig5["h"]) == 16, "Pop out dragged on the wall's front: its picture rows 50-65 (%s)" % str(fig5))
	ed.set_mode3d(false)
	await wait(0.3)
	ok(main.holo.visible, "back to 2D: the hologram is back")
	# the saved file reloads the same
	var l2 := RoomLayouts.new()
	l2.load_file(main.layouts.path)
	ok((l2.rooms.get("room_ruins5", {}).get("shapes", []) as Array).size() == (main.layouts.rooms["room_ruins5"]["shapes"] as Array).size(), "the saved file loads back the same")
	ok(not FileAccess.get_file_as_string(main.layouts.path).contains("data.win"), "the file has only shapes and numbers")
	# close: the game goes on
	var fa: int = g.game_frame
	await key(KEY_F2)
	await wait(0.8)
	ok(not ed.visible and main.settings_win.visible, "F2 closes it, the windows are back")
	ok(g.vol_master > 0.0, "the sound is back")
	print("EDITOR TEST: %d failed" % fails)
	DirAccess.remove_absolute(main.layouts.path)
	g.stop()
	quit(1 if fails else 0)
