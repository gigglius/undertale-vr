class_name SaveWindow
extends FloatWindow
## Save / Load: its own window (moved by the white dot under it).
##   Quick Save | Quick Load | Save Game | Load Game (list with pictures, newest first)
##   Lock Quick Saves: ON by default. While ON, Quick Save / Quick Load / Save Game / Load Game are grey and can't be used,
##     and the stick-click shortcuts do nothing - so the game is played the intended way (Undertale's own SAVE points).
##   Delete All Progress: NOT affected by the lock. Asks "Are you sure you want to delete all progress?"; Yes closes the
##     game if it is running, then deletes all quick saves and the game's own save files (a fresh start). The app's
##     settings are kept.
## Quick saves never touch the game's own save files.

signal notify(text: String, good: bool)
signal lock_changed(locked: bool)
signal cheats_changed(allowed: bool)

var game: Game
var locked_quick := true
var allow_cheats := false     # Release: the console (cheats) opens only when this is ON
var page := "root"           # root | load | entry | confirm_delete
var states: Array = []
var entry: Dictionary = {}

func _init() -> void:
	title = "Save / Load"
	W = 0.66
	H = 0.56
	VW = 1000
	VH = 850

func _build_items() -> void:
	list_rect = Rect2()
	scroll_max = 0.0
	var playing := game != null and game.is_playing()
	var en := not locked_quick
	match page:
		"root":
			title = "Save / Load"
			add_item("quick_save", "button", Rect2(60, 110, 420, 110), "Quick Save", {"enabled": en and playing})
			add_item("quick_load", "button", Rect2(520, 110, 420, 110), "Quick Load", {"enabled": en and playing})
			add_item("save", "button", Rect2(60, 240, 420, 110), "Save Game", {"enabled": en and playing})
			add_item("load", "button", Rect2(520, 240, 420, 110), "Load Game", {"enabled": en})
			add_item("lock", "button", Rect2(60, 380, 430, 100), "Lock Quick Saves: " + ("ON" if locked_quick else "OFF"), {"size": 28})
			add_item("cheats", "button", Rect2(510, 380, 430, 100), "Allow Cheats: " + ("ON" if allow_cheats else "OFF"), {"size": 28})
			add_item("delete_all", "button", Rect2(60, 500, 880, 100), "Delete All Progress", {"size": 34, "color": C_BAD})
			if locked_quick:
				add_item("i1", "info", Rect2(60, 620, 880, 50), "Locked: play the intended way, with the game's own SAVE points.")
			else:
				add_item("i1", "info", Rect2(60, 620, 880, 50), "Quick save: click the LEFT stick.  Quick load: click the RIGHT stick.")
			add_item("i2", "info", Rect2(60, 670, 880, 50), "Quick saves never change the game's own save files.")
			if not playing and not locked_quick:
				add_item("i3", "info", Rect2(60, 720, 880, 50), "Start the game (both triggers) to save or load.")
		"confirm_delete":
			title = "Delete All Progress"
			add_item("q", "info", Rect2(60, 200, 880, 80), "Are you sure you want to delete all progress?", {"size": 40, "align": HORIZONTAL_ALIGNMENT_CENTER, "color": C_TEXT})
			add_item("q2", "info", Rect2(60, 290, 880, 120), "All quick saves and all of the game's own save files will be deleted.\nThe game starts fresh. Your app settings are kept.", {"size": 28, "align": HORIZONTAL_ALIGNMENT_CENTER})
			add_item("del_yes", "button", Rect2(110, 480, 360, 110), "Yes", {"size": 40})
			add_item("del_no", "button", Rect2(530, 480, 360, 110), "No", {"size": 40})
		"load":
			title = "Load Game"
			add_item("back", "button", Rect2(40, 96, 200, 70), "< Back", {"size": 30})
			list_rect = Rect2(40, 186, 900, 580)
			if states.is_empty():
				add_item("none", "info", Rect2(60, 300, 880, 60), "No saves yet.", {"align": HORIZONTAL_ALIGNMENT_CENTER, "size": 34})
			var y := 186.0
			for i in range(states.size()):
				var st: Dictionary = states[i]
				var when := Time.get_datetime_string_from_unix_time(int(st["time"]) + _tz_bias(), true)
				var name := ("Quick save %d" if st["quick"] else "Save %d") % int(st["slot"])
				add_item("state_%d" % i, "row", Rect2(40, y, 900, 112), "%s\n%s" % [name, when], {"scroll": true, "thumb": st["thumb"], "data": i, "size": 28})
				y += 120.0
			scroll_max = maxf(0.0, y - (list_rect.position.y + list_rect.size.y))
		"entry":
			var name := ("Quick save %d" if entry["quick"] else "Save %d") % int(entry["slot"])
			title = name
			add_item("pic", "info", Rect2(250, 100, 500, 0), "")
			add_item("when", "info", Rect2(60, 590, 880, 50), Time.get_datetime_string_from_unix_time(int(entry["time"]) + _tz_bias(), true), {"align": HORIZONTAL_ALIGNMENT_CENTER})
			add_item("do_load", "button", Rect2(60, 660, 280, 90), "Load", {"enabled": playing})
			add_item("do_delete", "button", Rect2(360, 660, 280, 90), "Delete")
			add_item("back", "button", Rect2(660, 660, 280, 90), "Back")

func _tz_bias() -> int:
	return int(Time.get_time_zone_from_system().get("bias", 0)) * 60

func _draw_extra() -> void:
	if page == "entry":
		var tex := load_texture(entry["thumb"])
		var r := Rect2(250, 100, 500, 375)
		if tex:
			var trc := TextureRect.new()
			trc.texture = tex
			trc.position = r.position
			trc.size = r.size
			trc.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
			trc.stretch_mode = TextureRect.STRETCH_SCALE
			trc.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
			_canvas.add_child(trc)
		else:
			_rect(r, Color(0.06, 0.06, 0.1))

func open_page(p: String) -> void:
	page = p
	if p == "load":
		forget_textures()
		states = game.list_states()
		scroll = 0.0
	rebuild()

func _back() -> bool:
	if page == "entry":
		open_page("load")
		return true
	if page in ["load", "confirm_delete"]:
		open_page("root")
		return true
	return false

func _activate(it: Dictionary) -> void:
	var id: String = it["id"]
	match id:
		"quick_save":
			_report(game.save_state(true))
		"quick_load":
			_report(game.quick_load())
		"save":
			_report(game.save_state(false))
		"load":
			open_page("load")
		"lock":
			locked_quick = not locked_quick
			lock_changed.emit(locked_quick)
		"cheats":
			allow_cheats = not allow_cheats
			cheats_changed.emit(allow_cheats)
			notify.emit("Cheats allowed: open them with the touchpad or Options + R1 + R2 (PC: the ` key)" if allow_cheats else "Cheats off: the console can't be opened", true)
			rebuild()
			if page == "load" or page == "entry":
				page = "root"
			rebuild()
		"delete_all":
			open_page("confirm_delete")
		"del_yes":
			var n := game.delete_all_progress()
			open_page("root")
			_report({"ok": true, "msg": "All progress deleted (%d files). Fresh start." % n})
		"del_no":
			open_page("root")
		"back":
			_back()
		"do_load":
			var r := game.load_state(entry["path"], title)
			_report(r)
			if r["ok"]:
				open_page("root")
		"do_delete":
			game.delete_state(entry["path"])
			notify.emit("Deleted: " + title, true)
			open_page("load")
		_:
			if id.begins_with("state_"):
				entry = states[int(it["data"])]
				page = "entry"
				rebuild()

func _report(r: Dictionary) -> void:
	show_message(r["msg"], r["ok"])
	notify.emit(r["msg"], r["ok"])
