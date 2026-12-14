extends SceneTree
## Copier check (8.3): copy a box of ruins5's picture, turn it 90°, paste it elsewhere; the game's floor picture must
## show the turned copy there. Then Stand up over it and see the wall carries its colours. Env OUT=<picture prefix>.

var main
var fails := 0

func _initialize() -> void:
	_run()

func ok(cond: bool, what: String) -> void:
	print(("PASS  " if cond else "FAIL  ") + what)
	if not cond:
		fails += 1

func wait(sec: float) -> void:
	await create_timer(sec).timeout

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	var e := InputEventKey.new()
	e.keycode = KEY_F2
	e.pressed = true
	Input.parse_input_event(e)
	await process_frame
	e = e.duplicate()
	e.pressed = false
	Input.parse_input_event(e)
	await wait(1.5)
	var ed: LevelEditor = main.editor
	ed._all_rooms = PackedStringArray(["room_ruins5"])
	ed._fill_rooms()
	ed.room_list.select(0)
	await ed._on_room_pick(0)
	await wait(1.0)
	ed.layouts.rooms.erase("room_ruins5")
	ed._commit("")
	await wait(0.8)
	ed._set_tool("copier")
	var before: Image = g.frame_tex.get_image()
	before.convert(Image.FORMAT_RGBA8)
	# a 40 x 30 box at 60..100 x 100..130 of the view, copied, turned 90° right, put with its middle at 220, 120
	ed._cp_on = true
	ed._cp_c = Vector2(ed.view) + Vector2(80, 115)
	ed._cp_sz = Vector2(40, 30)
	ed._cp_a = 0.0
	ed._cp_copy()
	ok(ed._cp_stamp != null, "Copy takes the picture (%s)" % ed._msg)
	ed._cp_turn(90.0)
	ed._cp_c = Vector2(ed.view) + Vector2(220, 120)
	ed.map.queue_redraw()
	await wait(0.3)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + "copier_box.png")
	ed._cp_paste()
	var shapes: Array = ed.layouts.room("room_ruins5")["shapes"]
	ok(shapes.size() == 1 and shapes[0].has("copy"), "a click outside puts it there: one paste shape")
	await wait(1.5)
	var fl: Image = g.plane_tex[Game.PL_FLOOR].get_image()
	fl.convert(Image.FORMAT_RGBA8)
	var sx := float(fl.get_width()) / 320.0
	var bx := float(before.get_width()) / 320.0
	var same := 0
	var n := 0
	for j in range(-14, 15, 2):
		for i in range(-19, 20, 2):
			var l := Vector2(i + 0.5, j + 0.5)
			var src := Vector2(80, 115) + l
			var dst := Vector2(220, 120) + l.rotated(PI / 2)
			var a := before.get_pixel(int(src.x * bx), int(src.y * bx))
			var b := fl.get_pixel(int(dst.x * sx), int(dst.y * sx))
			n += 1
			if absf(a.r - b.r) < 0.03 and absf(a.g - b.g) < 0.03 and absf(a.b - b.b) < 0.03:
				same += 1
	ok(same >= n * 9 / 10, "the game's picture has the turned copy there: %d of %d points match" % [same, n])
	# make it a wall
	var walls0: int = main.game.host.get_walls(1.0, 60000, 0.0).size()
	shapes.append({"type": "stand", "x": int(ed.view.x) + 205, "y": int(ed.view.y) + 100, "w": 30, "h": 40, "height": 14})
	ed._commit("")
	await wait(1.5)
	var walls1: int = main.game.host.get_walls(1.0, 60000, 0.0).size()
	ok(walls1 > walls0, "Stand up over the paste makes a wall (%d -> %d wall blocks)" % [walls0, walls1])
	ed.set_mode3d(true)
	await wait(3.0)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + "copier_wall3d.png")
	ed.layouts.rooms.erase("room_ruins5")
	ed._commit("")
	print("copier: %d failed" % fails)
	quit(fails)
