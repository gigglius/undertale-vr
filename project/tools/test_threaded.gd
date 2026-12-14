extends SceneTree
## Real-time test with the game on its own thread (as on the headset): 30 game frames a second, the frame time, the
## Options hold in real seconds, back to idle.
## Run: godot --headless --script tools/test_threaded.gd -- --base=<folder with game/data.win>

var fails := 0
func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		fails += 1

func _initialize() -> void:
	_run()

func secs(t: float, input := {}) -> void:
	var end := Time.get_ticks_msec() + int(t * 1000)
	while Time.get_ticks_msec() < end:
		var m = root.get_node("Main") if root.has_node("Main") else null
		if m:
			m.test_input = input
		await process_frame

func _run() -> void:
	var main = (load("res://main.tscn") as PackedScene).instantiate()
	main.name = "Main"
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	await secs(4.0)
	check(g.state == "idle", "loaded on the loader thread -> idle")
	await secs(0.2, {"ltrig": true, "rtrig": true})
	await secs(0.1)
	var f0: int = g.game_frame
	var t0 := Time.get_ticks_msec()
	await secs(4.0)
	var fps := (g.game_frame - f0) * 1000.0 / (Time.get_ticks_msec() - t0)
	check(g.is_playing() and fps > 27.0 and fps < 33.0, "the game runs at its own 30 frames a second (%.1f)" % fps)
	print("     game code time per frame on this PC: %.2f ms average, %.2f ms max" % [g.frame_ms, g.frame_ms_max])
	var t1 := Time.get_ticks_msec()
	while g.is_playing() and Time.get_ticks_msec() - t1 < 8000:
		await secs(0.05, {"options": true})
	var held := (Time.get_ticks_msec() - t1) / 1000.0
	check(g.state == "idle" and held > 4.8 and held < 5.6, "Options held %.1f s closed the game" % held)
	await secs(0.5)
	check(main.holo.idle_label.visible, "back to the idle projector")
	print("threaded test: %d failed" % fails)
	g.stop()
	quit(1 if fails else 0)
