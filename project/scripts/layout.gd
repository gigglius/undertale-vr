class_name RoomLayouts
extends RefCounted
## Itamar's hand-made room layouts (the level editor). Only shapes and numbers, never the game's art:
## {"version": 1, "rooms": {"room_ruins5": {"keep_auto": true,
##     "shapes": [{"type": "stand" | "raise" | "lower" | "black" | "flat" | "paint", "x": 0, "y": 0, "w": 10, "h": 10,
##                 "height": 14, "tex": [x, y, w, h], "lift": 0}],  (paint = the texture placed over the area; clear = see-through; figure = stands up as a voxel figure; upper = Lower the other way (up);
##                 lift = a standing wall moved up / down, px; sx, sy = where its picture comes from - a moved
##                 shape carries its picture; depth = how far back a standing wall goes, px, 0 = the usual)
##     "objects": {"obj_name": "stand" | "flat" | "wall"}}}}
## A Stand up wall can be spun: "rot" (degrees, round the middle of its foot).
## A Copier paste is a paint shape with "copy": [box w, box h, source turn, its turn, source middle x, y, its middle x, y]
## (turns in degrees; x, y, w, h = the area it covers; tex = the area its picture is taken from).
## Room coordinates are the game's own (room pixels). The game uses an edited room exactly like this file says.
## Saved next to the program (UndertaleAR/layout.json); a copy bundled with a build (res://layout.json) is the default.

const TYPES := {"stand": 1, "raise": 2, "lower": 3, "black": 4, "flat": 5, "paint": 6, "clear": 7, "figure": 8, "upper": 9}
const MODES := {"stand": 1, "flat": 2, "wall": 3}
const BUNDLED := "res://layout.json"

var rooms: Dictionary = {}
var path := ""

func room(name: String) -> Dictionary:
	if not rooms.has(name):
		rooms[name] = {"keep_auto": true, "shapes": [], "objects": {}}
	return rooms[name]

func has_room(name: String) -> bool:
	return rooms.has(name)

## Drop rooms that hold nothing (no shapes, no object rules, automatic walls on).
func tidy() -> void:
	for n in rooms.keys():
		var r: Dictionary = rooms[n]
		if (r["shapes"] as Array).is_empty() and (r["objects"] as Dictionary).is_empty() and r["keep_auto"]:
			rooms.erase(n)

func load_file(p: String) -> bool:
	path = p
	var f := FileAccess.open(p, FileAccess.READ) if FileAccess.file_exists(p) else null
	if f == null:
		f = FileAccess.open(BUNDLED, FileAccess.READ) if FileAccess.file_exists(BUNDLED) else null
	if f == null:
		rooms = {}
		return false
	var d: Variant = JSON.parse_string(f.get_as_text())
	rooms = (d as Dictionary).get("rooms", {}) if d is Dictionary else {}
	return true

func save_file() -> bool:
	tidy()
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return false
	f.store_string(JSON.stringify({"version": 1, "rooms": rooms}, "  ", true))
	return true

## The text the runner reads (console "layout").
func to_runner_text() -> String:
	var out := PackedStringArray(["layout"])
	for n in rooms:
		var r: Dictionary = rooms[n]
		out.append("room %s %d" % [n, 1 if r.get("keep_auto", true) else 0])
		for s in r.get("shapes", []):
			var t: Array = s.get("tex", [0, 0, 0, 0])
			out.append("shape %s %d %d %d %d %d %d %d %d %d %d %d %d %d %d" % [n, TYPES.get(s["type"], 5), int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"]),
				int(s.get("height", 14)), int(t[0]), int(t[1]), int(t[2]), int(t[3]), int(s.get("lift", 0)),
				int(s.get("sx", s["x"])), int(s.get("sy", s["y"])), int(s.get("depth", 0))])
			if absf(float(s.get("rot", 0.0))) > 0.01:   # a spun wall (8.4)
				out[out.size() - 1] += " rot %.2f" % float(s["rot"])
			if s.has("copy"):   # a Copier paste: box w h, source turn, its turn, source middle x y, its middle x y
				var c: Array = s["copy"]
				out[out.size() - 1] += " %d %d %.2f %.2f %.2f %.2f %.2f %.2f" % [int(c[0]), int(c[1]), float(c[2]), float(c[3]), float(c[4]), float(c[5]), float(c[6]), float(c[7])]
		var objs: Dictionary = r.get("objects", {})
		for o in objs:
			out.append("obj %s %s %d" % [n, o, MODES.get(objs[o], 0)])
	return "\n".join(out)

## Rooms from another layout file (one I made, say) replace the same rooms here; the rest stays. Returns the room names.
func import_file(p: String) -> PackedStringArray:
	var out := PackedStringArray()
	var f := FileAccess.open(p, FileAccess.READ)
	if f == null:
		return out
	var d: Variant = JSON.parse_string(f.get_as_text())
	if not (d is Dictionary):
		return out
	var r: Dictionary = (d as Dictionary).get("rooms", {})
	for n in r:
		rooms[n] = r[n]
		out.append(n)
	return out
