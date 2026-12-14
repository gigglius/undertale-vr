class_name ConsoleWindow
extends FloatWindow
## The console (cheats): help, god (on / off), encounters on / off, checkpoint <number> / next / pre, map <room>, snapshot.
## Type on the on-screen keyboard (pinch a key, or select the window with R2 and use the D-pad + Cross),
## or on a Bluetooth keyboard. Enter runs the line. The command-word buttons type a whole word.

signal command(line: String)

const ROWS := ["1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm_.,"]   # Release: "_" instead of "-" (room names use it)
const WORDS := ["help", "god", "ghost", "encounters", "on", "off", "checkpoint", "next", "pre", "map", "snapshot"]
const MAX_LOG := 9

var line := ""
var log_lines: Array[String] = []
var history: Array[String] = []
var _hist_i := -1

func _init() -> void:
	title = "Console"
	W = 0.74
	H = 0.62
	VW = 1100
	VH = 920

func _build_items() -> void:
	# keyboard keys
	var kw := 96.0
	var kh := 66.0
	var y0 := 440.0
	for r in range(ROWS.size()):
		var row: String = ROWS[r]
		var x0 := 50.0 + r * 22.0
		for c in range(row.length()):
			var ch := row[c]
			add_item("k_" + ch, "key", Rect2(x0 + c * (kw + 6), y0 + r * (kh + 6), kw, kh), ch, {"size": 34, "data": ch})
	var y := y0 + 4 * (kh + 6)
	add_item("space", "key", Rect2(50, y, 470, kh), "space", {"size": 30, "data": " "})
	add_item("del", "key", Rect2(530, y, 200, kh), "delete", {"size": 30})
	add_item("enter", "key", Rect2(740, y, 310, kh), "ENTER", {"size": 30})
	y += kh + 14
	var x := 50.0
	for w: String in WORDS:
		var ww := 30.0 + w.length() * 16.0
		if x + ww > VW - 40:
			x = 50.0
			y += 58
		add_item("w_" + w, "key", Rect2(x, y, ww, 50), w, {"size": 24, "data": w})
		x += ww + 8

func _draw_extra() -> void:
	# the log and the line being typed
	_rect(Rect2(40, 84, VW - 80, 280), Color(0.0, 0.0, 0.03))
	var yy := 90.0
	var first := maxi(0, log_lines.size() - MAX_LOG)
	for i in range(first, log_lines.size()):
		var t: String = log_lines[i]
		_text(t, Rect2(54, yy, VW - 108, 30), 22, C_CYAN if t.begins_with("> ") else C_TEXT, HORIZONTAL_ALIGNMENT_LEFT)
		yy += 30.0
	_rect(Rect2(40, 374, VW - 80, 52), Color(0.08, 0.08, 0.18))
	var blink := "_" if int(Time.get_ticks_msec() / 500) % 2 == 0 else " "
	_text("> " + line + blink, Rect2(54, 374, VW - 108, 52), 30, Color.WHITE, HORIZONTAL_ALIGNMENT_LEFT)

## Circle (cancel) while the console is selected = delete the last character (it never lets go of the console).
func _back() -> bool:
	key_special(KEY_BACKSPACE)
	return true

func add_log(t: String) -> void:
	for part in t.split("\n"):
		log_lines.append(part)
	while log_lines.size() > 60:
		log_lines.pop_front()
	mark_dirty()

func _activate(it: Dictionary) -> void:
	var id: String = it["id"]
	if id == "del":
		key_special(KEY_BACKSPACE)
	elif id == "enter":
		key_special(KEY_ENTER)
	elif id.begins_with("w_"):
		var w: String = it["data"]
		if line != "" and not line.ends_with(" "):
			line += " "
		line += w + " "
		mark_dirty()
	elif id.begins_with("k_") or id == "space":
		key_text(it["data"])

func key_text(ch: String) -> void:
	if line.length() < 80:
		line += ch
	mark_dirty()

func key_special(code: int) -> void:
	match code:
		KEY_BACKSPACE:
			if line.length() > 0:
				line = line.substr(0, line.length() - 1)
		KEY_ENTER, KEY_KP_ENTER:
			var l := line.strip_edges()
			line = ""
			if l != "":
				history.append(l)
				_hist_i = -1
				add_log("> " + l)
				command.emit(l)
		KEY_UP:
			if not history.is_empty():
				_hist_i = history.size() - 1 if _hist_i < 0 else maxi(0, _hist_i - 1)
				line = history[_hist_i]
		KEY_DOWN:
			if _hist_i >= 0:
				_hist_i += 1
				if _hist_i >= history.size():
					_hist_i = -1
					line = ""
				else:
					line = history[_hist_i]
	mark_dirty()

func _process(_d: float) -> void:
	if visible and Engine.get_process_frames() % 30 == 0:
		mark_dirty()   # the blinking cursor
