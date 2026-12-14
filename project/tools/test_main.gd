extends SceneTree
## Headless test of the whole app (desktop mode, no headset) with the user's own Undertale files:
## loading -> idle projector -> both triggers -> opening animation -> playing (scripted keys) -> windows panels ->
## Options held 5 s -> back to idle -> start again; Lock Quick Saves; quick save / load when unlocked; Delete All Progress;
## sound streams from the user's files.
## Run: godot --headless --script tools/test_main.gd -- --base=<folder with game/data.win> --nothread

var fails := 0
var main: Node3D

func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		fails += 1

func app(n: int, input := {}, dt := 0.05) -> void:
	# n app frames: input to main, one game frame each (the game is stepped by hand: --nothread)
	for i in range(n):
		main.test_input = input
		main._process(dt)
		if main.game.is_playing():
			main.game.step(1)
		main.holo.update(dt, main.camera.global_position)
		await process_frame
	main.test_input = {}

func tap(key: String, gap := 6) -> void:
	await app(2, {key: true})
	await app(gap)

func _initialize() -> void:
	_run()

func _run() -> void:
	main = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	await process_frame
	var g: Game = main.game
	check(g.host != null, "the UndertaleHost extension is loaded")
	# 1. loading happens in the background; then idle
	var t0 := Time.get_ticks_msec()
	while g.state == "loading" and Time.get_ticks_msec() - t0 < 30000:
		await process_frame
	print("     loading took %d ms" % (Time.get_ticks_msec() - t0))
	check(g.state == "idle", "loaded -> idle (state %s %s)" % [g.state, g.error_text])
	await app(3)
	check(main.holo.idle_label.visible and main.holo.idle_label.text == ("Press both triggers to start" if main.xr_active else "Press Z or Enter to start"), "idle: the projector shows how to start ('%s')" % main.holo.idle_label.text)
	check(not main.holo.display.visible, "idle: no game picture, only the projector")
	# 2. one trigger alone does nothing, both triggers open the game
	await app(5, {"rtrig": true})
	check(g.state == "idle", "R2 alone does not start the game")
	await app(2, {"ltrig": true, "rtrig": true})
	check(g.state == "playing", "L2 + R2 start the game")
	var opened_mid: float = main.holo.show_game
	await app(40)
	check(opened_mid < 0.5 and main.holo.show_game > 0.99, "opening animation: the projection grows in (%.2f -> %.2f)" % [opened_mid, main.holo.show_game])
	check(not main.holo.idle_label.visible, "the idle line is gone while playing")
	# 3. play: Z presses get through the intro to the menu (the game reads Circle as Z)
	for k in range(6):
		await app(30)
		await tap("z")
	var room: String = g.console("where")
	print("     " + room)
	check(room.contains("room_intromenu") or room.contains("room_introimage"), "the game reacts to the pad (intro skipped to the menu)")
	check(g.game_frame > 200, "game frames run (%d)" % g.game_frame)
	# 4. sound: the game plays music; its stream comes from the user's .ogg
	var v: PackedFloat32Array = g.host.get_voices()
	check(v.size() >= 7, "the runner reports playing sounds (%d)" % (v.size() / 7))
	var busy := 0
	for p in g._players:
		if p["id"] != -1:
			busy += 1
	check(busy >= 1, "sound players follow the game (%d busy)" % busy)
	var kinds := {}
	for s in range(g.host.sound_count()):
		var info: Dictionary = g.host.sound_info(s)
		var k := int(info.get("kind", 0))
		if not kinds.has(k):
			kinds[k] = s
	for k in kinds:
		check(g._stream(int(kinds[k]), false) != null, "sound of kind %d (1 WAV, 2 OGG in data.win, 3 .ogg file) loads" % k)
	# 5. Lock Quick Saves (default ON): stick clicks do nothing, buttons grey
	check(main.settings["lock_quick"] == true, "Lock Quick Saves is ON by default")
	main.save_win.rebuild()
	var grey := true
	for it in main.save_win.items:
		if it["id"] in ["quick_save", "quick_load", "save", "load"]:
			grey = grey and not it["enabled"]
	check(grey, "locked: Quick Save / Quick Load / Save Game / Load Game are grey")
	await tap("qsave")
	check(g.list_states().is_empty(), "locked: the quick-save stick click makes no save")
	var del_ok := false
	for it in main.save_win.items:
		if it["id"] == "delete_all":
			del_ok = it["enabled"]
	check(del_ok, "Delete All Progress is not affected by the lock")
	# unlock -> quick save + quick load
	main.save_win._activate({"id": "lock"})
	check(main.settings["lock_quick"] == false, "unlocking is remembered in the settings")
	await tap("qsave")
	check(g.list_states().size() == 1, "unlocked: left stick click = quick save")
	var f1: int = g.game_frame
	await app(60)
	await tap("qload")
	check(g.game_frame < f1 + 10, "unlocked: right stick click = quick load (frame %d -> %d)" % [f1 + 60, g.game_frame])
	main.save_win._activate({"id": "lock"})
	# 6. Options: a short tap = menu key; held 5 s = the game closes, back to idle
	await app(3, {"options": true}, 0.05)
	await app(2)
	check(g.is_playing(), "a short Options press does not close the game")
	var ring_seen := false
	for i in range(110):
		await app(1, {"options": true}, 0.05)
		if main.holo.hold_label.visible:
			ring_seen = true
	check(ring_seen, "holding Options shows the ring and 'Keep holding OPTIONS to close the game'")
	check(g.state == "idle", "Options held 5 s closes the game -> idle")
	await app(25)
	check(main.holo.idle_label.visible and not main.holo.display.visible, "after closing: only the projector and its line again")
	check(not main.holo.hold_label.visible, "the ring is gone after closing")
	# 7. open again: a fresh start
	await app(2, {"ltrig": true, "rtrig": true})
	await app(5)
	check(g.is_playing() and g.console("where").contains("room_intro"), "both triggers open the game again (fresh start: %s)" % g.console("where"))
	# 8. the game closes itself (game_end via console 'end' = what Undertale does) -> idle
	g.console("end")
	await app(3)
	check(g.state == "idle", "when the game ends itself the app goes back to idle")
	# 9. Delete All Progress: quick saves and the game's own files go, settings stay
	await app(2, {"ltrig": true, "rtrig": true})
	await app(3)
	main.save_win._activate({"id": "lock"})
	await tap("qsave")
	main.save_win._activate({"id": "lock"})
	var fa := FileAccess.open(main.storage.saves_dir.path_join("undertale.ini"), FileAccess.WRITE)
	fa.store_string("[General]\nName=\"TEST\"\n")
	fa.close()
	main._save_settings()
	main.save_win._activate({"id": "delete_all"})
	check(main.save_win.page == "confirm_delete", "Delete All Progress asks first")
	main.save_win._activate({"id": "del_yes"})
	await app(3)
	check(g.state == "idle", "Delete All Progress closed the running game")
	check(g.list_states().is_empty() and DirAccess.get_files_at(main.storage.saves_dir).is_empty(), "all quick saves and the game's save files are gone")
	check(FileAccess.file_exists("user://settings.cfg"), "the app's settings are kept")
	print("app test: %d failed" % fails)
	main.game.stop()
	quit(1 if fails else 0)
