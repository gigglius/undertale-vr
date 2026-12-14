extends SceneTree
## Real rendering test (needs a display: run under xvfb-run with --rendering-driver opengl3): plays to Flowey's first
## line, then measures the RENDERED picture: bright pixels inside the text-box panel's border (= text) and how much of
## the screen-mode area is lit in the intro. Numbers only.
## Run: xvfb-run -s "-screen 0 1280x720x24" godot --rendering-driver opengl3 --script tools/test_render.gd -- --base=... --nothread

var main: Node3D
var g: Game

func _initialize() -> void:
	_run()

func shot() -> Image:
	await process_frame
	await process_frame
	return root.get_viewport().get_texture().get_image()

func corners(mi: MeshInstance3D) -> Rect2:
	var qs: Vector2 = (mi.mesh as QuadMesh).size
	var r := Rect2()
	var first := true
	for c in [Vector3(-0.5, -0.5, 0), Vector3(0.5, -0.5, 0), Vector3(0.5, 0.5, 0), Vector3(-0.5, 0.5, 0)]:
		var w: Vector3 = mi.global_transform * Vector3(c.x * qs.x, c.y * qs.y, 0)
		var p: Vector2 = main.camera.unproject_position(w)
		if first:
			r = Rect2(p, Vector2.ZERO)
			first = false
		else:
			r = r.expand(p)
	return r

func count(img: Image, r: Rect2, inset: float) -> Dictionary:
	var bright := 0
	var dark := 0
	var total := 0
	var x0 := int(r.position.x + r.size.x * inset)
	var x1 := int(r.end.x - r.size.x * inset)
	var y0 := int(r.position.y + r.size.y * inset)
	var y1 := int(r.end.y - r.size.y * inset)
	for y in range(maxi(y0, 0), mini(y1, img.get_height())):
		for x in range(maxi(x0, 0), mini(x1, img.get_width())):
			var c := img.get_pixel(x, y)
			total += 1
			if c.r > 0.8 and c.g > 0.8 and c.b > 0.8:
				bright += 1
			elif c.r + c.g + c.b < 0.15:
				dark += 1
	return {"bright": bright, "dark": dark, "total": total, "lit_pct": 100.0 * (total - dark) / maxf(total, 1)}

func step(n: int, input := {}) -> void:
	if g.threaded:   # real time: the game thread runs by itself; wait for n game frames with the input held
		var target := g.game_frame + n
		var t0 := Time.get_ticks_msec()
		while g.game_frame < target and Time.get_ticks_msec() - t0 < 5000:
			main.test_input = input
			await process_frame
		main.test_input = {}
		return
	for i in range(n):
		main.test_input = input
		main._process(1.0 / 30.0)
		g.step(1)
		main.holo.update(1.0 / 30.0, main.camera.global_position)
		await process_frame
	main.test_input = {}

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	g = main.game
	while g.state == "loading":
		await process_frame
	print("RENDER viewport %s, driver %s" % [str(root.get_viewport().get_visible_rect().size), RenderingServer.get_current_rendering_driver_name()])
	await step(1, {"ltrig": true, "rtrig": true})
	# intro story: screen mode; how much of the screen's area shows something (a few seconds in: the text has typed out)
	if OS.get_environment("SKIP_INTRO") == "":
		await step(240)
	var img := await shot()
	if OS.get_environment("SHOT_INTRO") != "":
		img.save_png(OS.get_environment("SHOT_INTRO"))
	for i in range(Game.PLANES):
		var pm: MeshInstance3D = main.holo.planes[i]
		var mt: ShaderMaterial = pm.material_override
		var ti: Image = g.plane_tex[i].get_image()
		var n := 0
		var d := ti.get_data()
		for k in range(3, d.size(), 4):
			if d[k] > 0: n += 1
		print("RENDER plane %d visible %s opacity %.2f prio %d pos %s tex pixels %d" % [i, str(pm.visible), float(mt.get_shader_parameter("opacity")), mt.render_priority, str(pm.global_position), n])
	var planeback: MeshInstance3D = main.holo.planes[Game.PL_BACK]
	var r := corners(planeback)
	var c := count(img, r, 0.02)
	var data: PackedByteArray = g.host.get_frame()
	var lit_data := 0
	for i in range(0, data.size(), 4):
		if data[i] + data[i + 1] + data[i + 2] > 60:
			lit_data += 1
	print("RENDER intro: %.1f%% of the screen area lit on the rendered picture" % c["lit_pct"])
	print("RENDER intro frame %d: screen area %s px, bright %d, dark %d; the game's own picture has %d lit of 76800 game pixels (%.1f%%)" % [g.game_frame, str(r.size), c["bright"], c["dark"], lit_data, lit_data * 100.0 / 76800.0])
	var figs: int = main.holo.figures.multimesh.instance_count
	print("RENDER intro voxel blocks %d (max %d)" % [figs, Hologram.VOXEL_MAX])
	# walk to Flowey's first line with the core test's key script
	var ev: Array = []
	for line in FileAccess.get_file_as_string("res://../core/tests/scripts/newgame_to_first_save.txt").split("\n"):
		var p := line.split(" ", false)
		if p.size() == 3:
			ev.append([int(p[0]), p[1], p[2]])
	var held := {}
	var taps := {}
	while g.game_frame < 1260:
		var f := g.game_frame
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
		await step(1, held.duplicate())
		if g.game_frame % 100 == 0:
			print("RENDER trace frame %d %s" % [g.game_frame, g.console("where")])
	await step(10)
	img = await shot()
	if OS.get_environment("SHOT_BOARD") != "":
		img.save_png(OS.get_environment("SHOT_BOARD"))
	var pn: MeshInstance3D = main.holo.panels[0]
	print("RENDER where: " + g.console("where"))
	print("RENDER frame %d mode %s, panel visible %s, windows %s" % [g.game_frame, main.holo.mode(), str(pn.visible), str(g.window_boxes)])
	r = corners(pn)
	c = count(img, r, 0.06)
	print("RENDER text panel on screen %s: inside the border bright %d, dark %d of %d" % [str(r), c["bright"], c["dark"], c["total"]])
	main._on_console("snapshot")
	for fn in DirAccess.get_files_at(main.storage.reports_dir):
		if fn.begins_with("snapshot_"):
			var snap := FileAccess.get_file_as_string(main.storage.reports_dir.path_join(fn))
			print("RENDER snapshot: GODOT window" + snap.get_slice("GODOT window", 1).get_slice("\n", 0))
			print("RENDER snapshot: " + snap.get_slice("GODOT TEXTURES:", 1).get_slice("\n", 0))
	g.stop()
	quit(0)
