#pragma once
// UndertaleHost: our own Undertale runner (core/src, ut_core.h) as a Godot object.
// Loading (data.win + all texture pages) runs on a loader thread at app start, so the game opens instantly later.
// The game runs on its own thread at 30 frames per second (Undertale's speed), independent of the headset's 72/90 Hz.
// After every game frame the thread copies the outputs (picture + 5 planes at 320x240 game pixels, window boxes, voxels,
// status, the list of playing sounds) into buffers that Godot reads whenever it wants.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/string.hpp>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <cstdint>

namespace godot {

class UndertaleHost : public RefCounted {
	// Build 15.5: figures built by the game thread for the main thread's last settings
	bool vp_set = false, vp_standing = false; double vp_depth = 0, vp_tilt = 0; int vp_max = 0;
	PackedFloat32Array fig_pre; uint64_t fig_pre_seq = (uint64_t)-1;
	bool fig_pre_standing = false; double fig_pre_depth = 0, fig_pre_tilt = 0; int fig_pre_max = 0;
	bool nojoin = false;   // UT_NOJOIN (tests)

	uint64_t last_wall_hash = 0;   // Build 15.2: walls unchanged since the last get_walls


	GDCLASS(UndertaleHost, RefCounted)

public:
	static constexpr int W = 320, H = 240, PLANES = 5, PIX = W * H * 4;
	static constexpr int WIN_PLANE = 3, W2 = 640, H2 = 480, PIX2 = W2 * H2 * 4;   // the windows layer at full resolution

private:
	std::thread loader, worker;
	std::atomic<int> lstate{0};            // 0 = not started, 1 = loading, 2 = ready, -1 = failed
	std::string load_error;
	std::atomic<bool> running{false}, paused{false}, quit{false}, ever_started{false};
	std::atomic<int> keys{0};
	std::atomic<bool> layers_on{true}, voxels_on{true}, walls_on{true}, text_blocks_on{true};
	std::mutex cmd_mtx;
	std::condition_variable cmd_cv;
	std::string cmd_line, cmd_reply;
	bool cmd_pending = false, cmd_done = false;

	std::mutex out_mtx;                        // guards everything below
	std::vector<uint8_t> frame_rgba, planes_rgba, win_full;   // win_full: windows layer at 640x480 (text drawn at half size)
	Rect2i bboxes[PLANES];
	std::vector<int> wboxes;
	std::vector<uint8_t> voxel_snap, wall_snap, winvox_snap;
	int voxel_count = 0, wall_count = 0, winvox_count = 0;
	float fade[4] = {0, 0, 0, 0};              // the game's whole-screen fade (applied to every plane and voxel)
	std::vector<float> voices;                 // 7 floats per playing sound
	int status_bits = 0;
	int panel_lift = 0;
	uint64_t seq = 0;
	int game_frame = 0;
	double ms_avg = 0.0, ms_max = 0.0;

	void run_one();                            // one game frame + copy outputs (caller holds the core lock)
	void run_pending_command();
	void loop();
	void copy_outputs(int st);

protected:
	static void _bind_methods();

public:
	UndertaleHost();
	~UndertaleHost();

	void init(const String &game_dir, const String &save_dir);   // starts loading in the background
	int get_load_state() const { return lstate; }
	String get_load_error();
	int start_game();                          // 0 = started (a fresh boot of the game each time after it ended)
	void end_game();                           // like the game's own game_end (Options held 5 s)
	void stop();                               // stop the game thread (the game stays as it is)
	void set_paused(bool p) { paused = p; }
	bool is_running() const { return running; }
	void step(int frames);                     // tests: run frames on the calling thread (game thread must be stopped)

	void set_keys(int bits) { keys = bits; }   // bit 0 up 1 down 2 left 3 right 4 Z 5 X 6 C 7 Enter 8 Shift 9 Ctrl 10 Esc
	void set_layers(bool on);
	void set_voxels(bool on) { voxels_on = on; }

	int64_t get_seq();
	PackedByteArray get_frame();
	PackedByteArray get_layer(int plane);
	PackedByteArray get_windows_full();        // the windows layer at 640x480
	Rect2i get_layer_bbox(int plane);
	int get_status();
	int get_panel_lift();
	int get_frame_count();
	double get_frame_ms();
	double get_frame_ms_max();
	PackedInt32Array get_window_boxes();
	PackedFloat32Array get_voxels(bool standing, double depth_px, int max_blocks, double tilt_deg = 0.0);
	PackedFloat32Array get_voices();
	// Build 5: 3D north walls (map), and the letters / small sprites of a window rectangle as blocks
	void set_walls(bool on) { walls_on = on; }
	void set_text_blocks(bool on) { text_blocks_on = on; }   // letters pop out: the flat windows layer leaves them out
	void set_nojoin(bool on);
	void forget_walls();
	PackedFloat32Array get_walls(double height_scale, int max_blocks, double tilt_deg);
	PackedFloat32Array get_win_voxels(const Rect2i &rect640, double depth_px, int max_blocks);
	int sound_count();
	Dictionary sound_info(int sound);

	int save_state(const String &path, const String &label);
	int load_state(const String &path);
	String state_error(int code);
	Dictionary peek_state(const String &path);
	String console(const String &line);
	String messages();
};

} // namespace godot
