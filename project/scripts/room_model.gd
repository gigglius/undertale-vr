class_name RoomModel
extends Node3D
## The level editor's 3D view: the WHOLE room (not only what the game's camera shows) as one model, built from the
## room's picture (taken view by view) and Itamar's shapes - the same meaning the game gives them:
##   stand = the picture stands up from the shape's bottom edge     raise = a box, the picture on top
##   lower = down by its height (water, pits)                       black = the picture recoloured black (flat)
##   paint = the texture repeated over the area                     flat  = nothing
## Room x -> model x, room y -> model z (south = toward you), up = y. px = metres per room pixel.

const WALL_DEPTH := 10    # px, how deep a standing wall is (like the game's)

var px := 0.7 / 320.0
var height_scale := 1.25
var room_size := Vector2i(320, 240)
var picture: Image            # the whole room, as the game draws it (RGBA8)
var _mesh_i: MeshInstance3D
var _pic_mat: StandardMaterial3D
var _col_mat: StandardMaterial3D

func _ready() -> void:
	_mesh_i = MeshInstance3D.new()
	add_child(_mesh_i)
	_pic_mat = StandardMaterial3D.new()
	_pic_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_pic_mat.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
	_pic_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
	_pic_mat.alpha_scissor_threshold = 0.5
	_pic_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	_col_mat = StandardMaterial3D.new()
	_col_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_col_mat.vertex_color_use_as_albedo = true
	_col_mat.cull_mode = BaseMaterial3D.CULL_DISABLED

## room pixel (x, y) at height h (px) -> local position
var _lift := 0.0   # while building a standing wall that was moved up / down

var _spin := 0.0                 # 8.4: the wall being built is spun this much (degrees) round _spin_c
var _spin_c := Vector2.ZERO

func at(x: float, y: float, h := 0.0) -> Vector3:
	if _spin != 0.0:
		var q := _spin_c + (Vector2(x, y) - _spin_c).rotated(deg_to_rad(_spin))
		x = q.x
		y = q.y
	return Vector3((x - room_size.x * 0.5) * px, (h + _lift) * px * height_scale, (y - room_size.y * 0.5) * px)

## local point on the floor -> room pixel
func room_of(local: Vector3) -> Vector2:
	return Vector2(local.x / px + room_size.x * 0.5, local.z / px + room_size.y * 0.5)

func _tex_avg(img: Image, r: Rect2i) -> Color:
	var c := Color(0, 0, 0)
	var n := 0
	for y in range(r.position.y, r.end.y, maxi(1, r.size.y / 6)):
		for x in range(r.position.x, r.end.x, maxi(1, r.size.x / 6)):
			if x >= 0 and y >= 0 and x < img.get_width() and y < img.get_height():
				c += img.get_pixel(x, y)
				n += 1
	return Color(c.r / maxf(n, 1), c.g / maxf(n, 1), c.b / maxf(n, 1))

var view_pic: Image = null       # the picture with the Copier's pastes (what the room shows); textures come from picture

func rebuild(shapes: Array) -> void:
	if picture == null:
		return
	var w := picture.get_width()
	var h := picture.get_height()
	# the picture with placed textures painted in, and holes where things stand up / go down
	var pic := (view_pic if view_pic != null else picture).duplicate() as Image   # (8.6: pastes in; textures from picture = the original)
	for s in shapes:
		if s["type"] == "paint" and s.has("tex") and not s.has("copy"):   # (Copier pastes come in the picture already)
			var t: Array = s["tex"]
			var src := picture.get_region(Rect2i(int(t[0]), int(t[1]), maxi(1, int(t[2])), maxi(1, int(t[3]))))
			for y in range(int(s["y"]), int(s["y"]) + int(s["h"])):
				for x in range(int(s["x"]), int(s["x"]) + int(s["w"])):
					if x >= 0 and y >= 0 and x < w and y < h:
						pic.set_pixel(x, y, src.get_pixel((x - int(s["x"])) % src.get_width(), (y - int(s["y"])) % src.get_height()))
	for s in shapes:   # see-through: nothing there at all
		if s["type"] == "clear":
			pic.fill_rect(Rect2i(int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"])).intersection(Rect2i(0, 0, w, h)), Color(0, 0, 0, 0))
	for s in shapes:   # Black: the picture recoloured black - even where it was see-through
		if s["type"] == "black":
			pic.fill_rect(Rect2i(int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"])).intersection(Rect2i(0, 0, w, h)), Color(0, 0, 0, 1))
	var floor_img := pic.duplicate() as Image
	for s in shapes:
		if s["type"] in ["stand", "lower", "raise", "figure", "upper"]:
			floor_img.fill_rect(Rect2i(int(s["x"]), int(s["y"]), int(s["w"]), int(s["h"])).intersection(Rect2i(0, 0, w, h)), Color(0, 0, 0, 0))
	# 8.7: Lowers (Uppers) of one height that touch or overlap are one: their sides only where nothing of the same kind is
	_same.clear()
	for s in shapes:
		if s["type"] in ["lower", "upper"]:
			var key := "%s %d" % [s["type"], int(s.get("height", 14))]
			if not _same.has(key):
				var bm := PackedByteArray()
				bm.resize(w * h)
				_same[key] = bm
			var b: PackedByteArray = _same[key]
			for yy in range(maxi(0, int(s["y"])), mini(h, int(s["y"]) + int(s["h"]))):
				for xx in range(maxi(0, int(s["x"])), mini(w, int(s["x"]) + int(s["w"]))):
					b[yy * w + xx] = 1
	var pic_tex := ImageTexture.create_from_image(pic)
	var floor_tex := ImageTexture.create_from_image(floor_img)
	var am := ArrayMesh.new()
	# surface 0: the floor (its own texture: holes)
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	_quad_uv(st, at(0, 0), at(w, 0), at(w, h), at(0, h), Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1))
	st.commit(am)
	var fm := _pic_mat.duplicate() as StandardMaterial3D
	fm.albedo_texture = floor_tex
	am.surface_set_material(0, fm)
	# surface 1: picture faces (stand fronts, raise tops, lower bottoms)
	var sp := SurfaceTool.new()
	sp.begin(Mesh.PRIMITIVE_TRIANGLES)
	# surface 2: plain coloured faces (sides, backs, black)
	var sc := SurfaceTool.new()
	sc.begin(Mesh.PRIMITIVE_TRIANGLES)
	var n_pic := 0
	var n_col := 0
	# "Pop out" figures: touching shapes are one figure, standing on its lowest row (like the game)
	var figs: Array = []
	for s in shapes:
		if s["type"] == "figure":
			figs.append(s)
	var foot_of := {}
	var comp := range(figs.size())
	for i in range(figs.size()):
		for j in range(i + 1, figs.size()):
			var a := Rect2i(int(figs[i]["x"]), int(figs[i]["y"]), int(figs[i]["w"]), int(figs[i]["h"])).grow(1)
			var b := Rect2i(int(figs[j]["x"]), int(figs[j]["y"]), int(figs[j]["w"]), int(figs[j]["h"]))
			if a.intersects(b):
				var ci: int = comp[i]
				var cj: int = comp[j]
				for k in range(figs.size()):
					if comp[k] == cj:
						comp[k] = ci
	for i in range(figs.size()):
		var bottom := int(figs[i]["y"]) + int(figs[i]["h"])
		foot_of[comp[i]] = maxi(int(foot_of.get(comp[i], 0)), bottom)
	for i in range(figs.size()):
		var f: Dictionary = figs[i]
		var foot := float(foot_of[comp[i]])
		var fx0 := float(f["x"])
		var fx1 := fx0 + float(f["w"])
		var fy0 := float(f["y"])
		var fy1 := fy0 + float(f["h"])
		var fsx := float(f.get("sx", f["x"]))
		var fsy := float(f.get("sy", f["y"]))
		_quad_uv(sp, at(fx0, foot, foot - fy0), at(fx1, foot, foot - fy0), at(fx1, foot, foot - fy1), at(fx0, foot, foot - fy1),
			Vector2(fsx / w, fsy / h), Vector2((fsx + float(f["w"])) / w, fsy / h), Vector2((fsx + float(f["w"])) / w, (fsy + float(f["h"])) / h), Vector2(fsx / w, (fsy + float(f["h"])) / h))
		n_pic += 1
	for s in shapes:
		var x0 := float(s["x"])
		var y0 := float(s["y"])
		var x1 := x0 + float(s["w"])
		var y1 := y0 + float(s["h"])
		var hh := float(s.get("height", 14))
		var sx := float(s.get("sx", s["x"]))   # a moved shape carries its picture
		var sy := float(s.get("sy", s["y"]))
		var uv0 := Vector2(sx / w, sy / h)
		var uv1 := Vector2((sx + float(s["w"])) / w, (sy + float(s["h"])) / h)
		var side_col := _tex_avg(pic, Rect2i(int(x0), int(y0), int(s["w"]), int(s["h"]))) * 0.8
		if s.has("tex") and int((s["tex"] as Array)[2]) > 0:
			var t: Array = s["tex"]
			side_col = _tex_avg(picture, Rect2i(int(t[0]), int(t[1]), int(t[2]), int(t[3])))
		side_col.a = 1.0
		match s["type"]:
			"stand":
				var tall := y1 - y0            # it stands up: as tall as its picture
				var d := float(s["depth"]) if int(s.get("depth", 0)) > 0 else minf(WALL_DEPTH, tall)
				_lift = float(s.get("lift", 0))
				_spin = float(s.get("rot", 0.0))
				_spin_c = Vector2((x0 + x1) * 0.5, y1)
				var black: bool = s["type"] == "black"
				var col := Color.BLACK if black else side_col
				# front (the picture), standing on the bottom edge
				if black:
					_quad_col(sc, at(x0, y1, 0), at(x1, y1, 0), at(x1, y1, tall), at(x0, y1, tall), col)
					n_col += 1
				else:
					_quad_uv(sp, at(x0, y1, tall), at(x1, y1, tall), at(x1, y1, 0), at(x0, y1, 0), Vector2(uv0.x, uv0.y), Vector2(uv1.x, uv0.y), Vector2(uv1.x, uv1.y), Vector2(uv0.x, uv1.y))
					n_pic += 1
				_quad_col(sc, at(x0, y1 - d, tall), at(x1, y1 - d, tall), at(x1, y1, tall), at(x0, y1, tall), col * 0.9)      # top
				_side(s, sc, at(x0, y1 - d, tall), at(x0, y1, tall), at(x0, y1, 0), at(x0, y1 - d, 0), d, tall, col, 0.75)     # left end
				_side(s, sc, at(x1, y1, tall), at(x1, y1 - d, tall), at(x1, y1 - d, 0), at(x1, y1, 0), d, tall, col, 0.75)     # right end
				_side(s, sc, at(x1, y1 - d, tall), at(x0, y1 - d, tall), at(x0, y1 - d, 0), at(x1, y1 - d, 0), x1 - x0, tall, col, 0.6)  # back
				if _lift != 0.0:
					_quad_col(sc, at(x0, y1 - d, 0), at(x1, y1 - d, 0), at(x1, y1, 0), at(x0, y1, 0), col * 0.5)      # bottom
				_lift = 0.0
				_spin = 0.0
				n_col += 4
			"raise":
				_quad_uv(sp, at(x0, y0, hh), at(x1, y0, hh), at(x1, y1, hh), at(x0, y1, hh), Vector2(uv0.x, uv0.y), Vector2(uv1.x, uv0.y), Vector2(uv1.x, uv1.y), Vector2(uv0.x, uv1.y))
				n_pic += 1
				_box_sides(s, sc, x0, y0, x1, y1, 0.0, hh, side_col)
				n_col += 4
			"upper":   # Lower the other way: up by its height, sides in Lower's shade
				_quad_uv(sp, at(x0, y0, hh), at(x1, y0, hh), at(x1, y1, hh), at(x0, y1, hh), Vector2(uv0.x, uv0.y), Vector2(uv1.x, uv0.y), Vector2(uv1.x, uv1.y), Vector2(uv0.x, uv1.y))
				n_pic += 1
				_open_sides(s, sc, 0.0, hh, side_col * 0.6)
				n_col += 4
			"lower":
				_quad_uv(sp, at(x0, y0, -hh), at(x1, y0, -hh), at(x1, y1, -hh), at(x0, y1, -hh), Vector2(uv0.x, uv0.y), Vector2(uv1.x, uv0.y), Vector2(uv1.x, uv1.y), Vector2(uv0.x, uv1.y))
				n_pic += 1
				_open_sides(s, sc, -hh, 0.0, side_col * 0.6)
				n_col += 4
	if n_pic > 0:
		sp.commit(am)
		var pm := _pic_mat.duplicate() as StandardMaterial3D
		pm.albedo_texture = pic_tex
		am.surface_set_material(am.get_surface_count() - 1, pm)
	if n_col > 0:
		sc.commit(am)
		am.surface_set_material(am.get_surface_count() - 1, _col_mat)
	for key in _tsurf:   # textured sides: one surface per texture, repeated
		var st3: SurfaceTool = _tsurf[key][0]
		st3.commit(am)
		var tm := StandardMaterial3D.new()
		tm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		tm.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
		tm.texture_repeat = true
		tm.vertex_color_use_as_albedo = true
		tm.cull_mode = BaseMaterial3D.CULL_DISABLED
		tm.albedo_texture = ImageTexture.create_from_image(picture.get_region(_tsurf[key][1]))
		am.surface_set_material(am.get_surface_count() - 1, tm)
	_tsurf.clear()
	_mesh_i.mesh = am

var _same := {}   # "lower 14" -> which room pixels a Lower (Upper) of that height covers

## A Lower's / Upper's sides, only where the next pixel out isn't covered by one of the same kind and height (runs).
func _open_sides(s: Dictionary, sc: SurfaceTool, lo: float, hi: float, c: Color) -> void:
	var w := picture.get_width()
	var h := picture.get_height()
	var b: PackedByteArray = _same.get("%s %d" % [s["type"], int(s.get("height", 14))], PackedByteArray())
	var x0 := int(s["x"])
	var y0 := int(s["y"])
	var x1 := x0 + int(s["w"])
	var y1 := y0 + int(s["h"])
	var t := hi - lo
	var covered := func(xx: int, yy: int) -> bool:
		return xx >= 0 and yy >= 0 and xx < w and yy < h and b.size() == w * h and b[yy * w + xx] == 1
	for side in [[0, 1.0], [1, 0.7], [2, 0.85], [3, 0.85]]:   # south, north, west, east
		var n := x1 - x0 if side[0] < 2 else y1 - y0
		var i := 0
		while i < n:
			var px: int = x0 + i if side[0] < 2 else (x0 - 1 if side[0] == 2 else x1)
			var py: int = (y1 if side[0] == 0 else y0 - 1) if side[0] < 2 else y0 + i
			if covered.call(px, py):
				i += 1
				continue
			var j := i
			while j < n:
				var qx: int = x0 + j if side[0] < 2 else px
				var qy: int = py if side[0] < 2 else y0 + j
				if covered.call(qx, qy):
					break
				j += 1
			var a0 := float(i)
			var a1 := float(j)
			match side[0]:
				0: _side(s, sc, at(x0 + a0, y1, hi), at(x0 + a1, y1, hi), at(x0 + a1, y1, lo), at(x0 + a0, y1, lo), a1 - a0, t, c, side[1])
				1: _side(s, sc, at(x0 + a1, y0, hi), at(x0 + a0, y0, hi), at(x0 + a0, y0, lo), at(x0 + a1, y0, lo), a1 - a0, t, c, side[1])
				2: _side(s, sc, at(x0, y0 + a0, hi), at(x0, y0 + a1, hi), at(x0, y0 + a1, lo), at(x0, y0 + a0, lo), a1 - a0, t, c, side[1])
				3: _side(s, sc, at(x1, y0 + a1, hi), at(x1, y0 + a0, hi), at(x1, y0 + a0, lo), at(x1, y0 + a1, lo), a1 - a0, t, c, side[1])
			i = j

func _box_sides(s: Dictionary, sc: SurfaceTool, x0: float, y0: float, x1: float, y1: float, lo: float, hi: float, c: Color) -> void:
	var t := hi - lo
	_side(s, sc, at(x0, y1, hi), at(x1, y1, hi), at(x1, y1, lo), at(x0, y1, lo), x1 - x0, t, c, 1.0)    # south
	_side(s, sc, at(x1, y0, hi), at(x0, y0, hi), at(x0, y0, lo), at(x1, y0, lo), x1 - x0, t, c, 0.7)    # north
	_side(s, sc, at(x0, y0, hi), at(x0, y1, hi), at(x0, y1, lo), at(x0, y0, lo), y1 - y0, t, c, 0.85)   # west
	_side(s, sc, at(x1, y1, hi), at(x1, y0, hi), at(x1, y0, lo), at(x1, y1, lo), y1 - y0, t, c, 0.85)   # east

## A side face (a = top-left, b = top-right, c = bottom-right, d = bottom-left; len / tall in px): the shape's texture
## repeated over it when it has one (the game does the same), else its plain colour.
var _tsurf := {}
func _side(s: Dictionary, sc: SurfaceTool, a: Vector3, b: Vector3, c: Vector3, d: Vector3, len_px: float, tall_px: float, col: Color, shade: float) -> void:
	var t: Array = s.get("tex", [0, 0, 0, 0])
	if int(t[2]) <= 0 or int(t[3]) <= 0 or picture == null:
		_quad_col(sc, a, b, c, d, col * shade)
		return
	var key := "%d,%d,%d,%d" % [int(t[0]), int(t[1]), int(t[2]), int(t[3])]
	if not _tsurf.has(key):
		var st := SurfaceTool.new()
		st.begin(Mesh.PRIMITIVE_TRIANGLES)
		_tsurf[key] = [st, Rect2i(int(t[0]), int(t[1]), int(t[2]), int(t[3]))]
	var st2: SurfaceTool = _tsurf[key][0]
	var u := len_px / float(t[2])
	var v := tall_px / float(t[3])
	var shc := Color(shade, shade, shade)
	for q in [[a, Vector2(0, 0)], [b, Vector2(u, 0)], [c, Vector2(u, v)], [a, Vector2(0, 0)], [c, Vector2(u, v)], [d, Vector2(0, v)]]:
		st2.set_color(shc)
		st2.set_uv(q[1])
		st2.add_vertex(q[0])

func _quad_uv(st: SurfaceTool, a: Vector3, b: Vector3, c: Vector3, d: Vector3, ua: Vector2, ub: Vector2, uc: Vector2, ud: Vector2) -> void:
	for v in [[a, ua], [b, ub], [c, uc], [a, ua], [c, uc], [d, ud]]:
		st.set_uv(v[1])
		st.add_vertex(v[0])

func _quad_col(st: SurfaceTool, a: Vector3, b: Vector3, c: Vector3, d: Vector3, col: Color) -> void:
	col.a = 1.0
	for v in [a, b, c, a, c, d]:
		st.set_color(col)
		st.add_vertex(v)

# ------------------------------------------------------------------ the Texture tool on standing faces (3D)

## The box a shape takes up (local coordinates), and what its faces are. Empty for shapes without standing faces.
func _box_of(s: Dictionary) -> Dictionary:
	var x0 := float(s["x"])
	var y0 := float(s["y"])
	var x1 := x0 + float(s["w"])
	var y1 := y0 + float(s["h"])
	match s["type"]:
		"stand":
			var tall := y1 - y0
			var lift := float(s.get("lift", 0))
			var dd := float(s["depth"]) if int(s.get("depth", 0)) > 0 else minf(WALL_DEPTH, tall)
			return {"lo": at(x0, y1 - dd) + Vector3(0, lift * px * height_scale, 0), "hi": at(x1, y1, tall + lift)}
		"raise", "upper":
			return {"lo": at(x0, y0), "hi": at(x1, y1, float(s.get("height", 14)))}
		"lower":
			return {"lo": at(x0, y0, -float(s.get("height", 14))), "hi": at(x1, y1), "inside": true}
		"figure":
			return {"lo": at(x0, y1 - 0.6), "hi": at(x1, y1, y1 - y0)}
	return {}

## The nearest shape face the ray (local) meets: {shape, face: "front" / "top" / "side", t}; {} for none.
func pick(o: Vector3, d: Vector3, shapes: Array) -> Dictionary:
	var best := {}
	var bt := INF
	for s in shapes:
		var b := _box_of(s)
		if b.is_empty():
			continue
		var lo: Vector3 = b["lo"]
		var hi: Vector3 = b["hi"]
		var tmin := -INF
		var tmax := INF
		var axis := -1
		var ok := true
		for a in range(3):
			if absf(d[a]) < 1e-9:
				if o[a] < minf(lo[a], hi[a]) or o[a] > maxf(lo[a], hi[a]):
					ok = false
					break
				continue
			var t1 := (minf(lo[a], hi[a]) - o[a]) / d[a]
			var t2 := (maxf(lo[a], hi[a]) - o[a]) / d[a]
			if t1 > t2:
				var tt := t1
				t1 = t2
				t2 = tt
			if t1 > tmin:
				tmin = t1
				axis = a
			tmax = minf(tmax, t2)
		if not ok or tmax < tmin or tmax <= 0.0:
			continue
		if b.get("inside", false):   # a Lower: you look into it - what you see is where the ray leaves the hole
			var ex := -1
			var tx := INF
			for a2 in range(3):
				if absf(d[a2]) < 1e-9:
					continue
				var t2b := (maxf(lo[a2], hi[a2]) - o[a2]) / d[a2] if d[a2] > 0 else (minf(lo[a2], hi[a2]) - o[a2]) / d[a2]
				if t2b < tx:
					tx = t2b
					ex = a2
			if tx >= bt or tx <= 0.0:
				continue
			bt = tx
			best = {"shape": s, "face": "bottom" if ex == 1 else "side", "t": tx}
			continue
		if tmin >= bt:
			continue
		var face := "side"
		if axis == 2 and d.z < 0 and s["type"] in ["stand", "figure"]:
			face = "front"
		elif axis == 1 and d.y < 0 and s["type"] in ["raise", "upper"]:
			face = "top"
		elif s["type"] == "figure":
			continue
		bt = tmin
		best = {"shape": s, "face": face, "t": tmin}
	return best

## Where on a front / top face the ray (local) lands, as a pixel of the room's picture (moved shapes: their own).
func face_pixel(hit: Dictionary, o: Vector3, d: Vector3) -> Variant:
	var s: Dictionary = hit["shape"]
	var b := _box_of(s)
	var x0 := float(s["x"])
	var y0 := float(s["y"])
	var sx := float(s.get("sx", s["x"]))
	var sy := float(s.get("sy", s["y"]))
	var p: Vector3
	if hit["face"] == "front":
		var zf: float = (b["hi"] as Vector3).z
		if absf(d.z) < 1e-9:
			return null
		p = o + d * ((zf - o.z) / d.z)
	elif hit["face"] == "top" or hit["face"] == "bottom":
		var yt: float = (b["lo"] as Vector3).y if hit["face"] == "bottom" else (b["hi"] as Vector3).y
		if absf(d.y) < 1e-9:
			return null
		p = o + d * ((yt - o.y) / d.y)
	else:
		return null
	var col := p.x / px + room_size.x * 0.5
	var row := 0.0
	if hit["face"] == "top" or hit["face"] == "bottom":
		row = p.z / px + room_size.y * 0.5 - y0
	else:
		var hpx := p.y / (px * height_scale) - float(s.get("lift", 0)) if s["type"] != "figure" else p.y / (px * height_scale)
		row = float(s["h"]) - hpx
	return Vector2i(floori(sx + col - x0), floori(sy + row))
