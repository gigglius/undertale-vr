## Build 15.1: "Quest limits" mode for the PC test version (start with: UndertaleAR_PC_Test.exe -- --quest).
## Makes the PC do about the work the Quest 3 does, to see where the headset runs out of room:
##  - draws the scene two more times, at the Quest 3 eye size (2064 x 2208 each), like the headset's two eyes;
##  - stretches the app's own work per frame (main thread) by CPU_FACTOR, like a slower phone CPU;
##  - shows the frame time against the Quest's 72 fps budget (13.9 ms), red when over.
## The PC's graphics card is still stronger than the Quest's: red here = surely too heavy for the headset;
## green here does not promise the headset is fine.
extends Node
class_name QuestSim

const EYE := Vector2i(2064, 2208)    # Quest 3 per-eye render size
const BUDGET_MS := 1000.0 / 72.0     # the headset's frame budget at 72 Hz

var cpu_factor := 4.0                # Quest 3 CPU vs a desktop CPU, roughly (--quest-cpu=N to change)
var main_cam: Camera3D
var _eyes: Array[SubViewport] = []
var _eye_cams: Array[Camera3D] = []
var _label: Label
var _t0 := 0
var _work_ms := 0.0
var _work_max := 0.0
var _gpu_ms := 0.0
var _over := 0
var _frames := 0
var _worst_where := ""
var _tail: Node

class Tail extends Node:   # runs after everything else in the frame: stretches the frame's work
	var sim: QuestSim
	func _process(_d: float) -> void:
		sim._frame_end()

func setup(cam: Camera3D, factor: float) -> void:
	main_cam = cam
	cpu_factor = maxf(factor, 1.0)
	process_priority = -10000
	for i in 2:
		var vp := SubViewport.new()
		vp.size = EYE
		vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
		var c := Camera3D.new()
		vp.add_child(c)
		add_child(vp)
		_eyes.append(vp)
		_eye_cams.append(c)
		RenderingServer.viewport_set_measure_render_time(vp.get_viewport_rid(), true)
	_tail = Tail.new()
	_tail.sim = self
	_tail.process_priority = 10000
	add_child(_tail)
	var layer := CanvasLayer.new()
	layer.layer = 100
	add_child(layer)
	_label = Label.new()
	_label.position = Vector2(12, 8)
	_label.add_theme_font_size_override("font_size", 20)
	_label.add_theme_color_override("font_outline_color", Color.BLACK)
	_label.add_theme_constant_override("outline_size", 6)
	layer.add_child(_label)

func _process(_d: float) -> void:
	_t0 = Time.get_ticks_usec()
	if main_cam:
		for i in 2:   # the eyes: the main camera, 3.2 cm to each side
			var c := _eye_cams[i]
			c.global_transform = main_cam.global_transform.translated_local(Vector3(-0.032 if i == 0 else 0.032, 0, 0))
			c.fov = main_cam.fov
			c.near = main_cam.near
			c.far = main_cam.far

func _frame_end() -> void:
	var work := float(Time.get_ticks_usec() - _t0) / 1000.0
	if cpu_factor > 1.0:
		OS.delay_usec(int(work * (cpu_factor - 1.0) * 1000.0))   # the slower CPU
	var quest_cpu := work * cpu_factor
	_work_ms = lerpf(_work_ms, quest_cpu, 0.1)
	_work_max = maxf(_work_max * 0.995, quest_cpu)
	var g := 0.0
	for vp in _eyes:
		g += RenderingServer.viewport_get_measured_render_time_gpu(vp.get_viewport_rid())
	_gpu_ms = lerpf(_gpu_ms, g, 0.1)
	_frames += 1
	if quest_cpu > BUDGET_MS:
		_over += 1
	var main := get_parent()
	var where := ""
	if main and main.get("game") and main.game.is_playing():
		where = str(main.game.console("where")).get_slice(",", 0)
	if quest_cpu >= _work_max - 0.01 and where != "":
		_worst_where = where
	var bad := _work_ms > BUDGET_MS or _gpu_ms > BUDGET_MS
	_label.add_theme_color_override("font_color", Color(1, 0.35, 0.3) if bad else Color(0.5, 1, 0.6))
	_label.text = ("QUEST LIMITS  (CPU x%.0f, two %dx%d eyes)\n" % [cpu_factor, EYE.x, EYE.y]
		+ "app work per frame: %.1f ms  (worst lately %.1f ms)   budget %.1f ms\n" % [_work_ms, _work_max, BUDGET_MS]
		+ "eyes drawn on this PC's GPU: %.1f ms  |  display %d fps\n" % [_gpu_ms, Engine.get_frames_per_second()]
		+ "frames over budget: %d of %d   %s\n" % [_over, _frames, ("" if _worst_where == "" else "| worst in " + _worst_where)]
		+ ("TOO HEAVY FOR THE QUEST HERE" if bad else "ok"))
