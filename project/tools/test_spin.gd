extends SceneTree
## Spun walls (8.4): a Stand up wall in ruins5 at 0, 45 and 90 degrees - the game's wall blocks and pictures. OUT=<prefix>.
var main
func _initialize() -> void:
	_run()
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
	var wall := {"type": "stand", "x": 120, "y": 8, "w": 60, "h": 34, "height": 14, "depth": 8}
	ed.layouts.rooms["room_ruins5"] = {"keep_auto": false, "shapes": [wall], "objects": {}}
	for deg in [0.0, 45.0, 90.0]:
		wall["rot"] = deg
		ed._commit("")
		await wait(1.5)
		var n: int = g.host.get_walls(1.0, 60000, 0.0).size()
		print("rot %d: %d wall numbers" % [int(deg), n])
		root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + "spin_%d.png" % int(deg))
	ed.set_mode3d(true)
	await wait(3.0)
	root.get_viewport().get_texture().get_image().save_png(OS.get_environment("OUT") + "spin_model90.png")
	ed.layouts.rooms.erase("room_ruins5")
	ed._commit("")
	quit(0)
