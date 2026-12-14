extends SceneTree
## Build 15.6: proof that joining same-colour blocks (15.2 walls, 15.4 figures) changes no picture. For every quick save
## in STATES (a folder) it takes one frame and builds the blocks both ways - joined, and one block per pixel as before -
## breaks the joined ones back into single cells, and checks both give exactly the same cells (place, depth, colour).
## Figures are checked on the board and on the flat screen, walls on the board. Run with --nothread.

func _initialize() -> void:
	_run()

func _cells(buf: PackedFloat32Array, uy: float) -> Dictionary:
	# every block -> its 1-wide (x) and uy-tall (y) cells; key = place + depth + colour
	var d := {}
	var n := buf.size() / 16
	for i in n:
		var b := i * 16
		var w := buf[b]; var h := buf[b + 5]; var dp := buf[b + 10]
		var cx := buf[b + 3]; var cy := buf[b + 7]; var cz := buf[b + 11]
		var col := "%d,%d,%d" % [roundi(buf[b + 12] * 255.0), roundi(buf[b + 13] * 255.0), roundi(buf[b + 14] * 255.0)]
		var ux := 1.0 if w >= 1.0 else w
		var vy := uy if h >= uy - 0.0001 else h
		var nx := maxi(1, roundi(w / ux)); var ny := maxi(1, roundi(h / vy))
		for ix in nx:
			for iy in ny:
				var x := cx - w * 0.5 + ux * (ix + 0.5)
				var y := cy - h * 0.5 + vy * (iy + 0.5)
				var key := "%d|%d|%d|%d|%s" % [roundi(x * 100.0), roundi(y * 100.0), roundi(cz * 100.0), roundi(dp * 100.0), col]
				d[key] = d.get(key, 0) + 1
	return d

func _same(a: Dictionary, b: Dictionary) -> bool:
	if a.size() != b.size():
		return false
	for k in a:
		if b.get(k, -1) != a[k]:
			return false
	return true

func _run() -> void:
	var main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	while g.state == "loading":
		await process_frame
	main.test_input = {"ltrig": true, "rtrig": true}
	main._process(0.05)
	main.test_input = {}
	var files: Array[String] = []
	for dir in OS.get_environment("STATES").split(";"):
		for f in DirAccess.get_files_at(dir):
			if f.ends_with(".utqs"):
				files.append(dir.path_join(f))
	var ok := 0
	var bad: Array[String] = []
	var tot_old := 0
	var tot_new := 0
	for path in files:
		var r := g.load_state(path, "test")
		if not r["ok"]:
			print("skip ", path.get_file(), ": ", r["msg"])
			continue
		g.step(2)
		var where: String = str(g.console("where")).get_slice(",", 0)
		var good := true
		var notes := ""
		for standing in [true, false]:
			var dep: float = main.holo.VOXEL_DEPTH if standing else main.holo.SCREEN_VOXEL_DEPTH
			g.host.set_nojoin(true)
			var a: PackedFloat32Array = g.host.get_voxels(standing, dep, main.holo.VOXEL_MAX, 0.0)
			g.host.set_nojoin(false)
			var b: PackedFloat32Array = g.host.get_voxels(standing, dep, main.holo.VOXEL_MAX, 0.0)
			tot_old += a.size() / 16; tot_new += b.size() / 16
			if not _same(_cells(a, 1.0), _cells(b, 1.0)):
				good = false
				notes += " figures(%s) %d->%d" % ["board" if standing else "screen", a.size() / 16, b.size() / 16]
		var hs: float = main.holo.wall_height
		g.host.set_nojoin(true)
		var wa: PackedFloat32Array = g.host.get_walls(hs, 60000, 0.0)
		g.host.set_nojoin(false)
		var wb: PackedFloat32Array = g.host.get_walls(hs, 60000, 0.0)
		if wa.size() > 1 or wb.size() > 1:
			tot_old += wa.size() / 16; tot_new += wb.size() / 16
			if not _same(_cells(wa, hs), _cells(wb, hs)):
				good = false
				notes += " walls %d->%d" % [wa.size() / 16, wb.size() / 16]
		if good:
			ok += 1
		else:
			bad.append(path.get_file() + " (" + where + ")" + notes)
	print("JOINCHECK %d states the same, %d different; blocks %d -> %d" % [ok, bad.size(), tot_old, tot_new])
	for s in bad:
		print("JOINCHECK DIFFERENT: ", s)
	quit()
