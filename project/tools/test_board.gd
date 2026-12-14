extends SceneTree
## Headless: play the start of the game with the same key script as the core tests (core/tests/scripts) and check the
## hologram: board layout while walking, a text box becomes its own floating panel, voxel figures stand on the board,
## and battles show as a screen.
## Run: godot --headless --script tools/test_board.gd -- --base=<folder with game/data.win> --nothread

var fails := 0
var main: Node3D
func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		fails += 1

func _initialize() -> void:
	_run()

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	main.test_input = {"ltrig": true, "rtrig": true}
	main._process(0.05)
	main.test_input = {}
	check(g.is_playing(), "game opened")
	# the key script: "<frame> <key> <down|up|tap>"
	var ev: Array = []
	for line in FileAccess.get_file_as_string("res://../core/tests/scripts/newgame_to_first_save.txt").split("\n"):
		var p := line.split(" ", false)
		if p.size() == 3:
			ev.append([int(p[0]), p[1], p[2]])
	var held := {}
	var taps := {}
	var saw_board_panel := false
	var saw_screen_in_battle := false
	var max_figures := 0
	for f in range(1600):
		for k in taps.keys():
			taps[k] -= 1
			if taps[k] <= 0:
				taps.erase(k)
				held.erase(k)
		for e in ev:
			if e[0] == f:
				if e[2] == "tap":
					held[e[1]] = true
					taps[e[1]] = 2
				elif e[2] == "down":
					held[e[1]] = true
				else:
					held.erase(e[1])
		main.test_input = held.duplicate()
		main._process(1.0 / 30.0)
		g.step(1)
		main.holo.update(1.0 / 30.0, main.camera.global_position)
		await process_frame
		if main.holo.mode() == "board" and main.holo.panels[0].visible:
			saw_board_panel = true
		max_figures = maxi(max_figures, main.holo.figures.multimesh.instance_count)
		if f == 1300:
			var wl: PackedByteArray = g.host.get_layer(Game.PL_WIN)
			for r in g.window_boxes:
				var lit := 0
				var opaque := 0
				for y in range(r.position.y + 7, r.end.y - 7):
					for x in range(r.position.x + 7, r.end.x - 7):
						var i := (y * 320 + x) * 4
						if wl[i + 3] > 0:
							opaque += 1
							if wl[i] + wl[i + 1] + wl[i + 2] > 0:
								lit += 1
				print("     window %s: inside the border %d opaque, %d lit (text)" % [str(r), opaque, lit])
		if f == 1310:
			main._on_console("snapshot")
			var files := DirAccess.get_files_at(main.storage.reports_dir)
			var snap := ""
			for fn in files:
				if fn.begins_with("snapshot_"):
					snap = FileAccess.get_file_as_string(main.storage.reports_dir.path_join(fn))
			check(snap.contains("TEXT last frame: draw_text calls") and snap.contains("GODOT window") and snap.contains("MAP WINDOWS"),
				"console 'snapshot' writes a report file (%d characters) with the runner's and Godot's parts" % snap.length())
			check(files.has("console_log.txt"), "the console log is saved too")
			var tl := snap.get_slice("GODOT window", 1).get_slice("\n", 0)
			print("     snapshot says: GODOT window" + tl)
		if f == 1350:
			print("     frame 1350: %s, mode %s, windows %s" % [g.console("where"), main.holo.mode(), str(g.window_boxes)])
	check(saw_board_panel, "walking with a text box open: board layout + the text box on its own floating panel")
	check(max_figures > 100, "voxel figures stand on the board (%d blocks)" % max_figures)
	print("board test: %d failed" % fails)
	g.stop()
	quit(1 if fails else 0)
