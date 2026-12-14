class_name HandRig
extends Node3D
## Quest hand tracking, in the tracking space of the headset (so add this node as a child of
## the XROrigin3D). It
##   - reads both hands (palm, wrist, thumb and index tip),
##   - detects a PINCH (thumb tip touching index tip),
##   - detects hands that are deliberately APART (far from each other),
##   - works out where a held controller model should sit between the hands,
##   - draws simple glowing hands (joints + bones). They are drawn only when you ask for it.

const LEFT_PATH := &"/user/hand_tracker/left"
const RIGHT_PATH := &"/user/hand_tracker/right"

const PINCH_ON := 0.022   # metres between thumb tip and index tip: pinch starts
const PINCH_OFF := 0.045  # ... and ends (a bit larger, so it doesn't flicker)
const APART_ON := 0.40    # palms further apart than this = hands are "far apart" (build 1.7: was 0.55)
const APART_OFF := 0.30   # ... and closer than this = back together (was 0.42)
const LOST_GRACE := 0.5   # seconds a lost hand is tolerated before it counts as "not apart"
# the held pad is tilted up/down by how your hands are tilted. If it sits too far forward or
# back in your hands, change this (degrees, positive = top edge up).
const PAD_PITCH_OFFSET := 0.0

# finger bones, as pairs of joint numbers (OpenXR hand joints)
const BONES := [
	[1, 2], [2, 3], [3, 4], [4, 5],                 # wrist - thumb
	[1, 6], [6, 7], [7, 8], [8, 9], [9, 10],        # wrist - index
	[1, 11], [11, 12], [12, 13], [13, 14], [14, 15], # middle
	[1, 16], [16, 17], [17, 18], [18, 19], [19, 20], # ring
	[1, 21], [21, 22], [22, 23], [23, 24], [24, 25], # little
	[6, 11], [11, 16], [16, 21],                    # across the knuckles
]

class Hand:
	var joint_mi: MultiMeshInstance3D
	var bone_mi: MultiMeshInstance3D
	var path: StringName
	var tracked := false
	var palm := Vector3.ZERO
	var wrist := Vector3.ZERO
	var thumb_tip := Vector3.ZERO
	var index_tip := Vector3.ZERO
	var pinch_pos := Vector3.ZERO
	var pinching := false
	var joints := PackedVector3Array()
	var radii := PackedFloat32Array()
	var node: Node3D
	var joint_mm: MultiMesh
	var bone_mm: MultiMesh
	var marker: MeshInstance3D
	var marker_mat: StandardMaterial3D

var left := Hand.new()
var right := Hand.new()
var apart := false        # both hands tracked and far from each other
var shown := true         # draw the hands?
var cutout := false       # build 1.7: draw them as passthrough cutouts (your real hands show) instead of glowing models
var _cut_mat: ShaderMaterial
var _model_mats: Array = []

var _lost := 0.0
# Godot hands us hand joints in the raw headset tracking space, but it places the headset and the
# controllers after applying the "re-centre" offset (this app re-centres at start and on every
# recentre). The same offset has to be applied to the hand joints, or hands and pad end up shifted
# and turned compared to your head. (frame_override is only for tests.)
var frame_override := false
var frame := Transform3D.IDENTITY
var _pad_xf := Transform3D.IDENTITY
var _pad_valid := false

func build() -> void:
	left.path = LEFT_PATH
	right.path = RIGHT_PATH
	for h in [left, right]:
		_build_hand(h)

## The game's text boxes and menus are drawn on top of everything (so voxel figures never cut through them). The hands
## are drawn AFTER them (see-through pass, higher priority), still hidden behind solid things - so the menus never
## cover your hands (AR build 1.4).
const OVER_MENUS_PRIORITY := 40
static func _over_menus(m: BaseMaterial3D) -> void:
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.depth_draw_mode = BaseMaterial3D.DEPTH_DRAW_ALWAYS
	m.render_priority = OVER_MENUS_PRIORITY

func _build_hand(h: Hand) -> void:
	var count := XRHandTracker.HAND_JOINT_MAX
	h.joints.resize(count)
	h.radii.resize(count)
	h.node = Node3D.new()
	add_child(h.node)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = Color(0.55, 0.92, 1.0)
	_over_menus(mat)
	var big := AABB(Vector3(-4, -2, -4), Vector3(8, 5, 8)) # never culled

	var sm := SphereMesh.new()
	sm.radius = 1.0
	sm.height = 2.0
	sm.radial_segments = 8
	sm.rings = 4
	h.joint_mm = MultiMesh.new()
	h.joint_mm.transform_format = MultiMesh.TRANSFORM_3D
	h.joint_mm.mesh = sm
	h.joint_mm.instance_count = count
	_model_mats.append(mat)
	var jm := MultiMeshInstance3D.new()
	jm.multimesh = h.joint_mm
	jm.material_override = mat
	jm.custom_aabb = big
	h.node.add_child(jm)
	h.joint_mi = jm

	var cm := CylinderMesh.new()
	cm.top_radius = 1.0
	cm.bottom_radius = 1.0
	cm.height = 1.0
	cm.radial_segments = 6
	cm.rings = 0
	h.bone_mm = MultiMesh.new()
	h.bone_mm.transform_format = MultiMesh.TRANSFORM_3D
	h.bone_mm.mesh = cm
	h.bone_mm.instance_count = BONES.size()
	var bm := MultiMeshInstance3D.new()
	bm.multimesh = h.bone_mm
	bm.material_override = mat
	bm.custom_aabb = big
	h.node.add_child(bm)
	h.bone_mi = bm

	# a dot where thumb and index meet: pale when open, orange while pinching
	h.marker = MeshInstance3D.new()
	var dot := SphereMesh.new()
	dot.radius = 0.011
	dot.height = 0.022
	dot.radial_segments = 10
	dot.rings = 5
	h.marker.mesh = dot
	h.marker_mat = StandardMaterial3D.new()
	h.marker_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_over_menus(h.marker_mat)
	h.marker.material_override = h.marker_mat
	h.node.add_child(h.marker)
	h.node.visible = false

## Call every frame. Reads both hands (drawing is done by set_shown()).
func update(delta: float) -> void:
	# All 26 joints are only needed to DRAW the hands. While the held pad is shown (the normal
	# state while playing) four joints per hand are enough, which saves ~100 engine calls a frame.
	_read(left, shown)
	_read(right, shown)
	if left.tracked and right.tracked:
		_lost = 0.0
		var d := left.palm.distance_to(right.palm)
		apart = d > (APART_OFF if apart else APART_ON)
	else:
		_lost += delta
		if _lost > LOST_GRACE:
			apart = false

const _KEY_JOINTS := [
	XRHandTracker.HAND_JOINT_PALM, XRHandTracker.HAND_JOINT_WRIST,
	XRHandTracker.HAND_JOINT_THUMB_TIP, XRHandTracker.HAND_JOINT_INDEX_FINGER_TIP,
]

func _read(h: Hand, full: bool = true) -> void:
	var ref := frame if frame_override else XRServer.get_reference_frame()
	var ws := XRServer.world_scale
	var tracker := XRServer.get_tracker(h.path) as XRHandTracker
	var ok := tracker != null and tracker.has_tracking_data \
		and tracker.hand_tracking_source != XRHandTracker.HAND_TRACKING_SOURCE_CONTROLLER
	if ok:
		var flags := tracker.get_hand_joint_flags(XRHandTracker.HAND_JOINT_PALM)
		ok = (flags & XRHandTracker.HAND_JOINT_FLAG_POSITION_VALID) != 0
	h.tracked = ok
	if not ok:
		h.pinching = false
		return
	if full:
		for j in range(XRHandTracker.HAND_JOINT_MAX):
			h.joints[j] = ref * (tracker.get_hand_joint_transform(j).origin * ws)
			h.radii[j] = tracker.get_hand_joint_radius(j) * ws
	else:
		for j in _KEY_JOINTS:
			h.joints[j] = ref * (tracker.get_hand_joint_transform(j).origin * ws)
	h.palm = h.joints[XRHandTracker.HAND_JOINT_PALM]
	h.wrist = h.joints[XRHandTracker.HAND_JOINT_WRIST]
	h.thumb_tip = h.joints[XRHandTracker.HAND_JOINT_THUMB_TIP]
	h.index_tip = h.joints[XRHandTracker.HAND_JOINT_INDEX_FINGER_TIP]
	h.pinch_pos = (h.thumb_tip + h.index_tip) * 0.5
	var d := h.thumb_tip.distance_to(h.index_tip)
	h.pinching = d < (PINCH_OFF if h.pinching else PINCH_ON)

## Passthrough cutout mode: the same joints and bones, a bit fatter, drawn with the cutout shader (holes in the picture
## where your real hand is in front of the hologram); no pinch marker.
func set_cutout(on: bool) -> void:
	cutout = on
	if _cut_mat == null:
		_cut_mat = ShaderMaterial.new()
		_cut_mat.shader = load("res://shaders/cutout.gdshader")
		_cut_mat.render_priority = 50
	for h in [left, right]:
		if h.joint_mi == null:
			continue
		h.joint_mi.material_override = _cut_mat if on else _model_mats[0]
		h.bone_mi.material_override = _cut_mat if on else _model_mats[0]
		h.marker.visible = not on

func _draw(h: Hand) -> void:
	h.node.visible = shown and h.tracked
	if not h.node.visible:
		return
	for j in range(h.joints.size()):
		var r := clampf(h.radii[j] * 1.35, 0.006, 0.018) if cutout else clampf(h.radii[j], 0.004, 0.011)
		h.joint_mm.set_instance_transform(j, Transform3D(Basis.from_scale(Vector3.ONE * r), h.joints[j]))
	for i in range(BONES.size()):
		var a: Vector3 = h.joints[BONES[i][0]]
		var b: Vector3 = h.joints[BONES[i][1]]
		var dir := b - a
		var blen := dir.length()
		if blen < 0.0005:
			h.bone_mm.set_instance_transform(i, Transform3D(Basis.from_scale(Vector3.ZERO), a))
			continue
		var y := dir / blen
		var helper := Vector3.UP if absf(y.y) < 0.9 else Vector3.RIGHT
		var x := y.cross(helper).normalized()
		var z := x.cross(y)
		var th := 0.009 if cutout else 0.0035
		h.bone_mm.set_instance_transform(i, Transform3D(Basis(x * th, dir, z * th), (a + b) * 0.5))
	h.marker.position = h.pinch_pos
	h.marker_mat.albedo_color = Color(1.0, 0.55, 0.1) if h.pinching else Color(0.9, 0.95, 1.0, 1.0)
	h.marker.scale = Vector3.ONE * (1.25 if h.pinching else 0.8)

## Call every frame after update(): draw the hands (true) or hide them (false).
func set_shown(v: bool) -> void:
	if v and not shown:
		# the hands are about to be drawn again: read every joint now, so no stale joint is drawn
		_read(left, true)
		_read(right, true)
	shown = v
	_draw(left)
	_draw(right)

## Where a held controller sits: between the palms, long side along the line from the left
## hand to the right hand, button face turned towards the head. `head` / `head_basis` are the
## headset pose in the same (tracking) space. Smoothed, because tracked hands wobble a little.
## If a hand is lost (a real gamepad often hides your fingers from the cameras) the pad stays
## where it was; if the hands were never seen it floats in front of you, about belly height.
func pad_pose(head: Vector3, head_basis: Basis, delta: float) -> Transform3D:
	var target: Transform3D
	if left.tracked and right.tracked and left.palm.distance_to(right.palm) > 0.02:
		# the way your hands point (wrist -> palm) says which way the top edge of the pad points
		var fwd := (left.palm - left.wrist).normalized() + (right.palm - right.wrist).normalized()
		target = _pose_between(left.palm, right.palm, head, fwd)
	elif _pad_valid:
		return _pad_xf
	else:
		var fwd := -head_basis.z
		fwd.y = 0.0
		fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3(0, 0, -1)
		var side := fwd.cross(Vector3.UP)
		var c := head + fwd * 0.32 + Vector3(0.0, -0.38, 0.0)
		target = _pose_between(c - side * 0.09, c + side * 0.09, head, Vector3.ZERO)
	if not _pad_valid:
		_pad_xf = target
		_pad_valid = true
	else:
		var k := 1.0 - exp(-delta * 16.0)
		_pad_xf = Transform3D(_pad_xf.basis.slerp(target.basis, k), _pad_xf.origin.lerp(target.origin, k))
	return _pad_xf

## Pad between two points. Long side along the line pl -> pr. With a `fwd` hint (the direction
## the hands point) the top edge follows it, so tilting your hands tilts the pad. Without a hint
## (or if it makes no sense) the button face simply turns towards the head.
func _pose_between(pl: Vector3, pr: Vector3, head: Vector3, fwd: Vector3) -> Transform3D:
	var center := (pl + pr) * 0.5
	var x := (pr - pl).normalized()
	var to_head := head - center
	var n_head := to_head - x * x.dot(to_head)
	if n_head.length() < 0.05:
		n_head = Vector3.UP
	n_head = n_head.normalized()
	var n := n_head
	var top := fwd - x * x.dot(fwd)
	if top.length() > 0.3:
		top = top.normalized()
		var n_hands := x.cross(top)
		# the button face must look at you; if the hands say otherwise, don't trust them
		if n_hands.dot(n_head) > -0.2:
			n = n_hands
	var b := Basis(x, n, x.cross(n)).orthonormalized()
	if PAD_PITCH_OFFSET != 0.0:
		b = Basis(x, deg_to_rad(PAD_PITCH_OFFSET)) * b
	return Transform3D(b, center)

func reset_pad_pose() -> void:
	_pad_valid = false
