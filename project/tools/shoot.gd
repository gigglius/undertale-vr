extends SceneTree
## Play-test helper (real rendering under xvfb): start the app, load a quick save made by the runner, run some frames,
## save a screenshot. Env: STATE=<.utqs> FRAMES=<n> OUT=<png> [HOLD=<key>]  Run with --nothread.

func _initialize() -> void:
	_run()

func _run() -> void:
	var main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	if OS.get_environment("QUEST") != "":   # 15.1: Quest limits mode
		var qs := QuestSim.new()
		qs.name = "QuestSim"
		main.add_child(qs)
		qs.setup(main.camera, float(OS.get_environment("QUEST")))
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	main.test_input = {"ltrig": true, "rtrig": true}
	main._process(0.05)
	main.test_input = {}
	var r := g.load_state(OS.get_environment("STATE"), "test")
	if OS.get_environment("HOLO") != "":   # the "Hologram look" setting (0 = picture as it is)
		main.holo.holo = float(OS.get_environment("HOLO"))
	if OS.get_environment("OLDLOOK") != "":   # Build 6's look for before/after pictures: black on the objects layer see-through
		main.holo.keep_shadows = false
	print("SHOT load: ", r)
	if OS.get_environment("CMD") != "":
		for c in OS.get_environment("CMD").split(";"):
			print("SHOT cmd: ", g.console(c.strip_edges()))
	var hold := OS.get_environment("HOLD")
	for i in range(int(OS.get_environment("FRAMES"))):
		main.test_input = {hold: true} if hold != "" else {}
		if i == 15 and OS.get_environment("CMD2") != "":
			print("SHOT cmd2: ", g.console(OS.get_environment("CMD2")))
		main._process(1.0 / 30.0)
		g.step(1)
		main.holo.update(1.0 / 30.0, main.camera.global_position)
		await process_frame
	main.test_input = {}
	var guard := 0
	while main.holo.show_game < 0.999 and guard < 200:   # 6.1: wait for the game's fade-in, or everything is half see-through
		main._process(1.0 / 30.0)
		main.holo.update(1.0 / 30.0, main.camera.global_position)
		await process_frame
		guard += 1
	for i in range(3):
		main._process(1.0 / 30.0)
		main.holo.update(1.0 / 30.0, main.camera.global_position)
		await process_frame
	var pb := 0
	if OS.get_environment("GAMEOUT") != "":   # the game's own picture at the same moment as the shot
		g.frame_tex.get_image().save_png(OS.get_environment("GAMEOUT"))
	if OS.get_environment("PRECHK") != "":   # 15.5: the game thread's prebuilt figures = the main thread's own build
		var same := 0; var diff := 0
		for i in 30:
			await process_frame
			main._process(1.0 / 30.0)
			var s0: int = g.host.get_seq()
			var a: PackedFloat32Array = g.host.get_voxels(main.holo._mode == "board", main.holo.VOXEL_DEPTH if main.holo._mode == "board" else main.holo.SCREEN_VOXEL_DEPTH, main.holo.VOXEL_MAX, 0.0)
			var b: PackedFloat32Array = g.host.get_voxels(main.holo._mode == "board", main.holo.VOXEL_DEPTH if main.holo._mode == "board" else main.holo.SCREEN_VOXEL_DEPTH, main.holo.VOXEL_MAX + 1, 0.0)
			if g.host.get_seq() != s0: continue   # a new game frame came in between: not comparable
			if a == b: same += 1
			else: diff += 1
		print("PRECHK prebuilt vs built here: %d frames the same, %d different (%d floats)" % [same, diff, g.host.get_voxels(true, 2.0, 40000, 0.0).size()])
	if OS.get_environment("PROFF") != "":   # 15.5: the figures step in real frames (the hologram's own call)
		main.holo.prof_f = [0, 0, 0]
		var nf := 0
		var last := g.serial
		for i in 90:
			main._process(1.0 / 30.0)
			if g.serial != last:
				last = g.serial; nf += 1
			await process_frame
		print("PROFF figures on %d new game frames: get %d  buffer %d us (avg)" % [nf, main.holo.prof_f[0] / maxi(nf, 1), main.holo.prof_f[2] / maxi(nf, 1)])
	if OS.get_environment("PROF") != "":   # timing: game step / 3D update per frame (usec)
		var n := int(OS.get_environment("PROF"))
		var tg := 0; var th := 0; var mg := 0; var mh := 0
		for i in n:
			var t0 := Time.get_ticks_usec()
			main._process(1.0 / 30.0)
			var t1 := Time.get_ticks_usec()
			main.holo.update(1.0 / 30.0, main.camera.global_position)
			var t2 := Time.get_ticks_usec()
			tg += t1 - t0; th += t2 - t1; mg = max(mg, t1 - t0); mh = max(mh, t2 - t1)
			await process_frame
		print("PROF frames %d  game step avg %d max %d us   3D update avg %d max %d us" % [n, tg / n, mg, th / n, mh])
		var tw := 0; var ts := 0
		for i in 20:
			var a0 := Time.get_ticks_usec()
			var wb: PackedFloat32Array = g.walls(main.holo.wall_height, 60000, 0.0)
			var a1 := Time.get_ticks_usec()
			if wb.size() > 1:
				main.holo.walls.multimesh.instance_count = wb.size() / 16
				main.holo.walls.multimesh.buffer = wb
			var a2 := Time.get_ticks_usec()
			tw += a1 - a0; ts += a2 - a1
		g.host.forget_walls()   # the loop above set the buffer itself: let the hologram send the walls again
		main.holo._wall_serial = -1
		print("PROF walls build %d us, GPU buffer set %d us (avg of 20)" % [tw / 20, ts / 20])
		var tl := [0, 0, 0, 0, 0, 0]; var tu := [0, 0, 0, 0, 0, 0]
		for i in 20:
			for pl in 6:
				var b0 := Time.get_ticks_usec()
				var d: PackedByteArray = g.host.get_frame() if pl == 5 else (g.host.get_windows_full() if pl == Game.PL_WIN else g.host.get_layer(pl))
				var b1 := Time.get_ticks_usec()
				var im: Image = g._img if pl == 5 else g._imgs[pl]
				var ww := Game.W * (2 if pl == Game.PL_WIN else 1); var hh := Game.H * (2 if pl == Game.PL_WIN else 1)
				im.set_data(ww, hh, false, Image.FORMAT_RGBA8, d)
				(g.frame_tex if pl == 5 else g.plane_tex[pl]).update(im)
				var b2 := Time.get_ticks_usec()
				tl[pl] += b1 - b0; tu[pl] += b2 - b1
		var parts := {"game._pull": 0, "holo._layout": 0, "holo._update_show": 0, "main._update_hands": 0, "main._update_status": 0, "game.voxels": 0, "game.win_voxels": 0}
		main.holo.prof_t = [0, 0, 0, 0, 0]; main.holo.prof_f = [0, 0, 0]
		for i in 20:
			var c0 := Time.get_ticks_usec(); g._seq = -1; g._pull(); parts["game._pull"] += Time.get_ticks_usec() - c0
			c0 = Time.get_ticks_usec(); main.holo._layout(1.0 / 72.0); parts["holo._layout"] += Time.get_ticks_usec() - c0
			c0 = Time.get_ticks_usec(); main.holo._update_show(1.0 / 72.0); parts["holo._update_show"] += Time.get_ticks_usec() - c0
			c0 = Time.get_ticks_usec(); main._update_hands(main._read_input(), 1.0 / 72.0); parts["main._update_hands"] += Time.get_ticks_usec() - c0
			c0 = Time.get_ticks_usec(); main._update_status(1.0 / 72.0); parts["main._update_status"] += Time.get_ticks_usec() - c0
			c0 = Time.get_ticks_usec(); g.voxels(true, 2.0, 40000, 0.0); parts["game.voxels"] += Time.get_ticks_usec() - c0
		for k in parts: parts[k] /= 20
		print("PROF figures: get %d  count %d  buffer %d us, %d blocks now" % [main.holo.prof_f[0] / 20, main.holo.prof_f[1] / 20, main.holo.prof_f[2] / 20, main.holo.figures.multimesh.instance_count])
		print("PROF _layout split (us, 20 frames): planes %d figures %d beam %d panels %d blocks %d" % [main.holo.prof_t[0] / 20, main.holo.prof_t[1] / 20, main.holo.prof_t[2] / 20, main.holo.prof_t[3] / 20, main.holo.prof_t[4] / 20])
		print("PROF parts on a new game frame (us): %s" % str(parts))
		var per := {}
		var all: Array[Node] = []
		var stack: Array[Node] = [root]
		while stack.size() > 0:
			var nd: Node = stack.pop_back()
			all.append(nd)
			for ch in nd.get_children(): stack.append(ch)
		for i in 10:
			for nd in all:
				if nd == null or not is_instance_valid(nd) or nd == main: continue
				if nd.get_script() != null and nd.has_method("_process") and nd.is_processing():
					var c0 := Time.get_ticks_usec(); nd._process(1.0 / 72.0); var dt := Time.get_ticks_usec() - c0
					var key: String = str(nd.get_path()).get_file() + " (" + str(nd.get_script().resource_path.get_file()) + ")"
					per[key] = per.get(key, 0) + dt
		var keys := per.keys(); keys.sort_custom(func(a, b): return per[a] > per[b])
		for k in keys.slice(0, 8): print("PROF node %s: %d us" % [k, per[k] / 10])
		var m0 := Time.get_ticks_usec()
		for i in 10: main._process(1.0 / 72.0)
		print("PROF main._process alone: %d us" % ((Time.get_ticks_usec() - m0) / 10))
		var fb: PackedFloat32Array = g.voxels(true, 2.0, 40000, 0.0)
		var mmf: MultiMesh = main.holo.figures.multimesh
		var f0 := Time.get_ticks_usec()
		for i in 10: mmf.instance_count = fb.size() / 16; mmf.buffer = fb
		var f1 := Time.get_ticks_usec()
		mmf.custom_aabb = AABB(Vector3(-1000, -1000, -1000), Vector3(2000, 2000, 2000))
		for i in 10: mmf.instance_count = fb.size() / 16; mmf.buffer = fb
		var f2 := Time.get_ticks_usec()
		print("PROF figures buffer set: %d us, with a fixed AABB %d us (%d blocks)" % [(f1 - f0) / 10, (f2 - f1) / 10, fb.size() / 16])
		print("PROF per plane (get / upload us): %s" % str(range(6).map(func(k): return "%d:%d/%d" % [k, tl[k] / 20, tu[k] / 20])))
	if OS.get_environment("QUEST") != "":
		print("QUEST " + main.get_node("QuestSim")._label.text.replace("\n", " | ") if main.has_node("QuestSim") else "")
	for p in main.holo.panel_blocks:
		pb += p.multimesh.instance_count
	print("SHOT %s, mode %s, figures %d blocks, walls %d blocks, text blocks on panels %d, on the screen %d" % [g.console("where"), main.holo.mode(),
		main.holo.figures.multimesh.instance_count, main.holo.walls.multimesh.instance_count, pb, main.holo.screen_blocks.multimesh.instance_count])
	if OS.get_environment("CAM") == "side":   # look from the front-left, lower, closer: shows the walls' height
		var c: Camera3D = main.camera
		var target: Vector3 = main.holo.global_position + Vector3(0, 0.10, -0.25)
		c.global_position = main.holo.global_position + Vector3(-0.45, 0.22, 0.35)
		c.look_at(target)
		for i in range(3):
			main.holo.update(1.0 / 30.0, c.global_position)
			await process_frame
	if OS.get_environment("CAM") == "close":   # close, from the front, a little to the side (the PC camera's own controls)
		main._orb_dist = float(OS.get_environment("DIST")) if OS.get_environment("DIST") != "" else 0.42
		main._orb_pitch = float(OS.get_environment("PITCH")) if OS.get_environment("PITCH") != "" else 0.62
		main._orb_yaw = float(OS.get_environment("YAW")) if OS.get_environment("YAW") != "" else 0.22
		main._ed_pan = Vector3(float(OS.get_environment("PANX")) if OS.get_environment("PANX") != "" else 0.0, float(OS.get_environment("PANY")) if OS.get_environment("PANY") != "" else -0.08, 0.0)
		main._orb_dirty = true
		for i in range(4):
			main.holo.update(1.0 / 30.0, main.camera.global_position)
			await process_frame
		main.settings_win.visible = false
		main.save_win.visible = false
		await process_frame
	if OS.get_environment("CAM") == "rear":   # from behind (north), high: the backs of the walls
		var c3: Camera3D = main.camera
		c3.global_position = main.holo.global_position + Vector3(0.15, 0.5, -0.75)
		c3.look_at(main.holo.global_position + Vector3(0, 0.08, 0))
		for i in range(3):
			main.holo.update(1.0 / 30.0, c3.global_position)
			await process_frame
	if OS.get_environment("CAM") == "back":   # from the right side, high: the walls' hidden ends and sides
		var c2: Camera3D = main.camera
		c2.global_position = main.holo.global_position + Vector3(0.55, 0.55, 0.05)
		c2.look_at(main.holo.global_position + Vector3(0, 0.1, -0.2))
		for i in range(3):
			main.holo.update(1.0 / 30.0, c2.global_position)
			await process_frame
	if OS.get_environment("DBG") != "":
		print("DBG holo=", main.holo.holo, " gap=", main.holo.layer_gap, " show=", main.holo.show_game)
		for pl in range(5):
			var ti: Image = g.plane_tex[pl].get_image()
			var n := 0; var nb := 0; var na := 0
			for y in range(0, ti.get_height(), 2):
				for x in range(0, ti.get_width(), 2):
					var c := ti.get_pixel(x, y)
					if c.a > 0.01: n += 1
					if c.a > 0.01 and c.r < 0.05 and c.g < 0.05 and c.b < 0.05:
						nb += 1
						if c.a < 0.99: na += 1
			print("DBG plane ", pl, " size ", ti.get_size(), " px ", n, " black ", nb, " black-not-opaque ", na)
	if OS.get_environment("PLANES") != "":
		for pl in range(5):
			g.plane_tex[pl].get_image().save_png(OS.get_environment("PLANES") + str(pl) + ".png")
	var img: Image = root.get_viewport().get_texture().get_image()
	img.save_png(OS.get_environment("OUT"))
	g.stop()
	quit(0)
