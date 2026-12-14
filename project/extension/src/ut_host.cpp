#include "ut_host.h"
#include <algorithm>
#include <cmath>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <chrono>
#include <cstring>
#include <cmath>

extern "C" {
#include "ut_core.h"
}

using namespace godot;

// ut_core keeps ONE game in global state: every call into it goes through this lock.
static std::mutex core_mtx;
static const int KEYMAP[11] = { UT_VK_UP, UT_VK_DOWN, UT_VK_LEFT, UT_VK_RIGHT, 'Z', 'X', 'C', UT_VK_ENTER, UT_VK_SHIFT, UT_VK_CONTROL, UT_VK_ESCAPE };

UndertaleHost::UndertaleHost() {
	nojoin = OS::get_singleton()->has_environment("UT_NOJOIN");   // 15.5: tests compare with the old way
	frame_rgba.assign(PIX, 0);
	planes_rgba.assign((size_t)PIX * PLANES, 0);
	win_full.assign(PIX2, 0);
}

UndertaleHost::~UndertaleHost() {
	stop();
	if (loader.joinable()) loader.join();
	if (lstate == 2) {
		std::lock_guard<std::mutex> g(core_mtx);
		ut_shutdown();
	}
}

void UndertaleHost::init(const String &game_dir, const String &save_dir) {
	if (lstate != 0) return;
	lstate = 1;
	std::string gd = game_dir.utf8().get_data(), sd = save_dir.utf8().get_data();
	loader = std::thread([this, gd, sd]() {
		std::lock_guard<std::mutex> g(core_mtx);
		int r = ut_init(gd.c_str(), sd.c_str());
		if (r != 0) { load_error = ut_halt_message(); lstate = -1; return; }
		ut_preload();          // all texture pages now, so nothing is unpacked mid-game
		lstate = 2;
	});
}

String UndertaleHost::get_load_error() { return String::utf8(load_error.c_str()); }

void UndertaleHost::set_layers(bool on) {
	layers_on = on;
	if (lstate != 2) return;
	std::lock_guard<std::mutex> g(core_mtx);
	ut_set_layers(on ? 1 : 0);
}

void UndertaleHost::run_pending_command() {
	std::string line;
	{
		std::lock_guard<std::mutex> g(cmd_mtx);
		if (!cmd_pending) return;
		line = cmd_line;
	}
	std::vector<char> out(262144, 0);       // the snapshot report is long
	ut_console(line.c_str(), out.data(), (int)out.size());
	{
		std::lock_guard<std::mutex> g(cmd_mtx);
		cmd_reply = out.data();
		cmd_pending = false;
		cmd_done = true;
	}
	cmd_cv.notify_all();
}

// 640x480 core picture -> 320x240 game pixels (the game draws 2x2 pixels per game pixel)
static void down2(const uint32_t *src, uint8_t *dst, Rect2i *bbox) {
	int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1;
	for (int y = 0; y < UndertaleHost::H; y++) {
		const uint32_t *row = src + (size_t)(y * 2) * UT_W;
		uint8_t *o = dst + (size_t)y * UndertaleHost::W * 4;
		for (int x = 0; x < UndertaleHost::W; x++) {
			uint32_t p = row[x * 2];
			// Build 13.3: a 1-pixel detail on an odd row / column (Muffet's web lines) was dropped. When the kept pixel is
			// empty or black, another pixel of the 2x2 that has colour wins; normal (2x) pixel art is the same as before.
			if (!(p >> 24) || (p & 0xF0F0F0) == 0) {
				const uint32_t c3[3] = { row[x * 2 + 1], row[x * 2 + UT_W], row[x * 2 + UT_W + 1] };
				for (int k = 0; k < 3; k++) if ((c3[k] >> 24) && (c3[k] & 0xF0F0F0)) { p = c3[k]; break; }
			}
			o[x * 4] = (p >> 16) & 255; o[x * 4 + 1] = (p >> 8) & 255; o[x * 4 + 2] = p & 255; o[x * 4 + 3] = p >> 24;
			if (bbox && (p >> 24)) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
		}
	}
	if (bbox) *bbox = x1 >= 0 ? Rect2i(x0, y0, x1 - x0 + 1, y1 - y0 + 1) : Rect2i();
}

static void build_figures(std::vector<UtVoxel> &v, const float fd[4], bool standing, double depth_px, int max_blocks, double tilt_deg,
		bool nojoin, std::vector<float> &out);

void UndertaleHost::copy_outputs(int st) {
	// Build 15.2: everything is built into this thread's own buffers first; the lock is held only to swap them in.
	// (It used to be held during all of the conversion below - 1-3 ms on a PC, several times that on the Quest - and the
	// headset's frame waited for it at get_seq() on every game frame.) The data handed out is exactly the same.
	static thread_local std::vector<UtVoxel> vox;
	static thread_local std::vector<UtVoice> vc;
	static thread_local std::vector<UtVoxel> wal, wvx;
	static thread_local std::vector<uint8_t> b_vox, b_wal, b_wvx, b_frame, b_planes, b_win;
	static thread_local std::vector<int> b_wboxes;
	static thread_local std::vector<float> b_voices;
	Rect2i b_bboxes[PLANES];
	float b_fade[4];
	int nv = 0, wb[64], nwb = 0, nwall = 0, nwv = 0;
	if (layers_on) {
		if (voxels_on) { vox.resize(80000); nv = ut_voxels(vox.data(), (int)vox.size()); }
		nwb = ut_window_boxes(wb, 16);
		wal.resize(60000); nwall = walls_on ? ut_walls(wal.data(), (int)wal.size()) : 0;
		wvx.resize(60000); nwv = ut_win_voxels(0, 0, UT_W, UT_H, wvx.data(), (int)wvx.size());
	}
	vc.resize(128);
	int nvc = ut_voices(vc.data(), 128);
	b_vox.assign((const uint8_t *)vox.data(), (const uint8_t *)vox.data() + (size_t)nv * sizeof(UtVoxel));
	b_wal.assign((const uint8_t *)wal.data(), (const uint8_t *)wal.data() + (size_t)nwall * sizeof(UtVoxel));
	b_wvx.assign((const uint8_t *)wvx.data(), (const uint8_t *)wvx.data() + (size_t)nwv * sizeof(UtVoxel));
	b_wboxes.clear();
	for (int i = 0; i < nwb * 4; i++) b_wboxes.push_back(wb[i] / 2);       // in game pixels
	b_voices.clear();
	for (int i = 0; i < nvc; i++) {
		const UtVoice &v = vc[i];
		float f[7] = { (float)v.id, (float)v.sound, v.gain, v.pitch, v.pos, (float)v.loop, (float)v.paused };
		b_voices.insert(b_voices.end(), f, f + 7);
	}
	b_frame.resize(PIX);
	down2(ut_frame_argb(), b_frame.data(), nullptr);
	ut_fade(b_fade);
	const bool planes_new = layers_on;
	if (layers_on) {
		b_planes.resize((size_t)PIX * PLANES);
		b_win.resize(PIX2);
		for (int p = 0; p < PLANES; p++) down2(ut_layer_argb(p), b_planes.data() + (size_t)p * PIX, &b_bboxes[p]);
		// the windows layer also at full resolution: the game draws some text at half size (one screen pixel thin);
		// taking every 2nd pixel lost it (build U-4: "no text")
		static thread_local std::vector<uint32_t> cut;
		const uint32_t *wsrc = ut_layer_argb(WIN_PLANE);
		if (text_blocks_on && voxels_on) { cut.resize((size_t)W2 * H2); ut_win_layer_cut(cut.data()); wsrc = cut.data(); }
		uint8_t *wo = b_win.data();
		for (int i = 0; i < W2 * H2; i++) { uint32_t px = wsrc[i]; wo[i * 4] = (px >> 16) & 255; wo[i * 4 + 1] = (px >> 8) & 255; wo[i * 4 + 2] = px & 255; wo[i * 4 + 3] = px >> 24; }
		if (b_fade[3] > 0.0f) {   // the game fades its picture to black / white: the whole hologram fades the same way
			const float a = b_fade[3] > 1.0f ? 1.0f : b_fade[3];
			const float fr = b_fade[0] * 255.0f * a, fg = b_fade[1] * 255.0f * a, fb = b_fade[2] * 255.0f * a;
			uint8_t *q = b_planes.data();
			for (size_t i = 0; i < (size_t)PIX * PLANES; i += 4) {
				if (!q[i + 3]) continue;
				q[i] = (uint8_t)(q[i] * (1.0f - a) + fr); q[i + 1] = (uint8_t)(q[i + 1] * (1.0f - a) + fg); q[i + 2] = (uint8_t)(q[i + 2] * (1.0f - a) + fb);
			}
			q = b_win.data();
			for (size_t i = 0; i < (size_t)PIX2; i += 4) {
				if (!q[i + 3]) continue;
				q[i] = (uint8_t)(q[i] * (1.0f - a) + fr); q[i + 1] = (uint8_t)(q[i + 1] * (1.0f - a) + fg); q[i + 2] = (uint8_t)(q[i + 2] * (1.0f - a) + fb);
			}
		}
	}
	const int b_lift = ut_panel_lift(), b_gframe = ut_frame_count();
	// 15.5: the figures' blocks for the main thread, with the settings of its last get_voxels
	bool p_set, p_standing; double p_depth, p_tilt; int p_max;
	{
		std::lock_guard<std::mutex> g(out_mtx);
		p_set = vp_set; p_standing = vp_standing; p_depth = vp_depth; p_tilt = vp_tilt; p_max = vp_max;
	}
	static thread_local std::vector<float> b_figv;
	PackedFloat32Array b_fig;
	if (p_set) {
		static thread_local std::vector<UtVoxel> fv;
		fv.assign(vox.begin(), vox.begin() + nv);
		build_figures(fv, b_fade, p_standing, p_depth, p_max, p_tilt, nojoin, b_figv);
		b_fig.resize((int64_t)b_figv.size());
		if (!b_figv.empty()) memcpy(b_fig.ptrw(), b_figv.data(), b_figv.size() * sizeof(float));
	}
	std::lock_guard<std::mutex> g(out_mtx);
	if (p_set) {
		fig_pre = b_fig;
		fig_pre_seq = seq + 1;   // the frame being handed over below
		fig_pre_standing = p_standing; fig_pre_depth = p_depth; fig_pre_tilt = p_tilt; fig_pre_max = p_max;
	}
	voxel_count = nv; voxel_snap.swap(b_vox);
	wall_count = nwall; wall_snap.swap(b_wal);
	winvox_count = nwv; winvox_snap.swap(b_wvx);
	wboxes.swap(b_wboxes);
	voices.swap(b_voices);
	frame_rgba.swap(b_frame);
	memcpy(fade, b_fade, sizeof fade);
	if (planes_new) {
		planes_rgba.swap(b_planes);
		win_full.swap(b_win);
		for (int p = 0; p < PLANES; p++) bboxes[p] = b_bboxes[p];
	}
	status_bits = st;
	panel_lift = b_lift;
	game_frame = b_gframe;
	seq++;
}

void UndertaleHost::run_one() {
	auto t0 = std::chrono::steady_clock::now();
	ut_set_layers(layers_on ? 1 : 0);
	ut_set_voxels(voxels_on ? 1 : 0);
	ut_set_walls(walls_on ? 1 : 0);
	run_pending_command();
	int k = keys.load();
	for (int i = 0; i < 11; i++) ut_set_key(KEYMAP[i], (k >> i) & 1);
	ut_run_frame();
	double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	ms_avg = ms_avg == 0.0 ? ms : ms_avg * 0.95 + ms * 0.05;
	ms_max = ms_max * 0.995 > ms ? ms_max * 0.995 : ms;
	copy_outputs(ut_status());
}

void UndertaleHost::loop() {
	using clock = std::chrono::steady_clock;
	const auto frame_len = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0 / 30.0));
	auto next = clock::now();
	while (!quit) {
		if (paused) {
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
			next = clock::now();
			continue;
		}
		{
			std::lock_guard<std::mutex> g(core_mtx);
			run_one();
			if (ut_status() & (UT_ST_ENDED | UT_ST_HALTED)) break;   // the game closed itself: the app shows the idle projector
		}
		next += frame_len;
		auto now = clock::now();
		if (now - next > std::chrono::milliseconds(100)) next = now;  // far behind: no burst to catch up
		std::this_thread::sleep_until(next);
	}
}

int UndertaleHost::start_game() {
	if (lstate != 2) return -1;
	stop();
	{
		std::lock_guard<std::mutex> g(core_mtx);
		if (ever_started) ut_restart();       // every start after the first is a fresh boot (like starting UNDERTALE.exe)
		ever_started = true;
		copy_outputs(ut_status());
	}
	quit = false;
	running = true;
	worker = std::thread([this]() { loop(); });
	return 0;
}

void UndertaleHost::end_game() {
	if (lstate != 2) return;
	{
		std::lock_guard<std::mutex> g(core_mtx);
		ut_end_game();
		copy_outputs(ut_status());
	}
	stop();
}

void UndertaleHost::stop() {
	quit = true;
	if (worker.joinable()) worker.join();
	running = false;
}

void UndertaleHost::step(int frames) {
	if (running || lstate != 2) return;
	std::lock_guard<std::mutex> g(core_mtx);
	for (int i = 0; i < frames; i++) {
		if (ut_status() & (UT_ST_ENDED | UT_ST_HALTED)) break;
		run_one();
	}
}

int64_t UndertaleHost::get_seq() { std::lock_guard<std::mutex> g(out_mtx); return (int64_t)seq; }
PackedByteArray UndertaleHost::get_frame() {
	PackedByteArray a; a.resize(PIX);
	std::lock_guard<std::mutex> g(out_mtx);
	memcpy(a.ptrw(), frame_rgba.data(), PIX);
	return a;
}
PackedByteArray UndertaleHost::get_layer(int plane) {
	PackedByteArray a;
	if (plane < 0 || plane >= PLANES) return a;
	a.resize(PIX);
	std::lock_guard<std::mutex> g(out_mtx);
	memcpy(a.ptrw(), planes_rgba.data() + (size_t)plane * PIX, PIX);
	return a;
}
PackedByteArray UndertaleHost::get_windows_full() {
	PackedByteArray a;
	a.resize(PIX2);
	std::lock_guard<std::mutex> g(out_mtx);
	memcpy(a.ptrw(), win_full.data(), PIX2);
	return a;
}
Rect2i UndertaleHost::get_layer_bbox(int plane) {
	if (plane < 0 || plane >= PLANES) return Rect2i();
	std::lock_guard<std::mutex> g(out_mtx);
	return bboxes[plane];
}
int UndertaleHost::get_status() { std::lock_guard<std::mutex> g(out_mtx); return status_bits; }
int UndertaleHost::get_panel_lift() { std::lock_guard<std::mutex> g(out_mtx); return panel_lift; }
int UndertaleHost::get_frame_count() { std::lock_guard<std::mutex> g(out_mtx); return game_frame; }
double UndertaleHost::get_frame_ms() { std::lock_guard<std::mutex> g(out_mtx); return ms_avg; }
double UndertaleHost::get_frame_ms_max() { std::lock_guard<std::mutex> g(out_mtx); return ms_max; }

PackedInt32Array UndertaleHost::get_window_boxes() {
	PackedInt32Array a;
	std::lock_guard<std::mutex> g(out_mtx);
	a.resize((int64_t)wboxes.size());
	for (size_t i = 0; i < wboxes.size(); i++) a.set((int64_t)i, wboxes[i]);
	return a;
}

PackedFloat32Array UndertaleHost::get_voices() {
	PackedFloat32Array a;
	std::lock_guard<std::mutex> g(out_mtx);
	a.resize((int64_t)voices.size());
	if (!voices.empty()) memcpy(a.ptrw(), voices.data(), voices.size() * sizeof(float));
	return a;
}

int UndertaleHost::sound_count() {
	if (lstate != 2) return 0;
	return ut_sound_count();      // fixed after loading: no lock needed
}

Dictionary UndertaleHost::sound_info(int sound) {
	Dictionary d;
	if (lstate != 2) return d;
	const uint8_t *data = nullptr; int len = 0; const char *file = nullptr; double length = 0;
	int kind = ut_sound_data(sound, &data, &len, &file, &length);   // the sound table never changes after loading
	d["kind"] = kind;              // 1 WAV bytes, 2 OGG bytes, 3 file next to data.win
	d["length"] = length;
	d["name"] = String::utf8(ut_sound_name(sound));
	if ((kind == 1 || kind == 2) && data && len > 0) {
		PackedByteArray b; b.resize(len); memcpy(b.ptrw(), data, len); d["data"] = b;
	}
	if (kind == 3 && file) d["file"] = String::utf8(file);
	return d;
}

// Voxel figures (one block per game pixel of the figures plane), ready for a MultiMesh: 16 floats per block (3x4
// transform + colour), units = game pixels. standing (on the board): each figure stands at its feet row; x = px - 160,
// y = height above the board, z = feet row - 120 (tilted with the map). Not standing: in place on the screen.
// The figures' blocks -> 16 floats each (transform + colour). Build 15.5: a plain function, so the game thread can build
// them right after a frame (with the settings of the main thread's last call) and the headset's frame only copies them.
static void build_figures(std::vector<UtVoxel> &v, const float fd[4], bool standing, double depth_px, int max_blocks, double tilt_deg,
		bool nojoin, std::vector<float> &out) {
	constexpr int W = UndertaleHost::W, H = UndertaleHost::H;
	const double a = tilt_deg * 3.14159265358979 / 180.0;
	const float sa = (float)sin(a), ca = (float)cos(a);
	const float fa = fd[3] > 1.0f ? 1.0f : fd[3];
	int count = (int)v.size() < max_blocks ? (int)v.size() : max_blocks;
	// Build 15.4 (speed, same picture): standing on the board, same-colour blocks of one figure (same foot) next to each
	// other become one block: first along the row (the figures come row by row), then strips of the same width right under
	// each other. The block shader shades by face direction only, so a rectangle looks like the blocks it replaces.
	// 15.4b: the flat screen's figures too (Omega Flowey's black body was 35000 blocks there), not the half-size ones.
	std::vector<int> run(count, 1), runw(count, 1);
	int outn = count;
	if (!nojoin) {   // UT_NOJOIN: tests compare with the old way
		outn = 0;
		int head = -1;
		for (int k = 0; k < count; k++) {   // strips along the row
			const UtVoxel &e = v[k];
			if (head >= 0 && !(e.group & UT_VOX_FINE)) {   // 15.4: the half-size blocks (the heart) stay single
				const UtVoxel &hv = v[head];
				if (hv.y == e.y && hv.x + runw[head] == e.x && hv.foot == e.foot && hv.group == e.group && hv.r == e.r && hv.g == e.g && hv.b == e.b) {
					runw[head]++; run[k] = 0; continue;
				}
			}
			head = k;
		}
		static thread_local std::vector<int> col;
		col.assign(4096, -1);
		for (int k = 0; k < count; k++) {   // strips under strips
			if (!run[k]) continue;
			const UtVoxel &e = v[k];
			const int cx = e.x + 1024;
			if (cx >= 0 && cx < 4096 && !(e.group & UT_VOX_FINE)) {
				const int h = col[cx];
				if (h >= 0) {
					const UtVoxel &hv = v[h];
					if (hv.y + run[h] == e.y && runw[h] == runw[k] && hv.foot == e.foot && hv.group == e.group && hv.r == e.r && hv.g == e.g && hv.b == e.b) {
						run[h]++; run[k] = 0; continue;
					}
				}
				col[cx] = k;
			}
			outn++;
		}
	}
	out.resize((size_t)outn * 16);
	float *w = out.data();
	float d = (float)depth_px;
	int o = 0;
	for (int k = 0; k < count; k++) {
		if (!run[k]) continue;
		const UtVoxel &e = v[k];
		const float rn = (float)run[k], rw = (float)runw[k];
		float ox = e.x - W / 2 + rw * 0.5f, oy, oz;   // 15.4: rw blocks wide
		if (standing) {
			float zrel = ((float)e.foot + 0.5f) - (float)H;
			oy = -zrel * sa + (float)(e.foot - e.y) + 1.0f - rn * 0.5f;   // 15.4: rn blocks down from row y
			oz = H / 2.0f + zrel * ca;
		} else {
			oy = H / 2.0f - e.y - rn * 0.5f;   // 15.4: rn blocks down from row y
			oz = d * 0.5f + (float)e.foot * 0.002f;   // in front of the screen: the figures pop out of it
			if (e.group & UT_VOX_PROJ) oz += d * 1.5f + 0.5f;   // 6.3: projectiles in front of every other figure
		}
		float sz = 1.0f;
		if ((e.group & UT_VOX_FINE) && !standing) {   // 7.1: a full-size pixel, half a block (exact small sprites: the heart)
			sz = 0.5f; ox = e.x * 0.5f - W / 2 + 0.25f; oy = H / 2.0f - e.y * 0.5f - 0.25f;
		}
		float *m = w + (size_t)(o++) * 16;
		m[0] = sz * rw; m[1] = 0; m[2] = 0; m[3] = ox;
		m[4] = 0; m[5] = sz * rn; m[6] = 0; m[7] = oy;
		m[8] = 0; m[9] = 0; m[10] = d; m[11] = oz;
		m[12] = e.r / 255.0f * (1.0f - fa) + fd[0] * fa; m[13] = e.g / 255.0f * (1.0f - fa) + fd[1] * fa; m[14] = e.b / 255.0f * (1.0f - fa) + fd[2] * fa; m[15] = 1.0f;
	}
}

PackedFloat32Array UndertaleHost::get_voxels(bool standing, double depth_px, int max_blocks, double tilt_deg) {
	std::vector<UtVoxel> v;
	float fd[4];
	PackedFloat32Array res;
	{
		std::lock_guard<std::mutex> g(out_mtx);
		vp_standing = standing; vp_depth = depth_px; vp_max = max_blocks; vp_tilt = tilt_deg; vp_set = true;   // for the game thread
		if (fig_pre_seq == seq && fig_pre_standing == standing && fig_pre_depth == depth_px && fig_pre_max == max_blocks && fig_pre_tilt == tilt_deg) {
			return fig_pre;   // 15.5: built already by the game thread with these settings (shared, no copy)
		}
		v.resize(voxel_count);
		if (voxel_count) memcpy(v.data(), voxel_snap.data(), (size_t)voxel_count * sizeof(UtVoxel));
		memcpy(fd, fade, sizeof fd);
	}
	std::vector<float> out;
	build_figures(v, fd, standing, depth_px, max_blocks, tilt_deg, nojoin, out);
	res.resize((int64_t)out.size());
	if (!out.empty()) memcpy(res.ptrw(), out.data(), out.size() * sizeof(float));
	return res;
}

// Walls stand at their edge row like the figures, height scaled (blocks stretched up), the board's tilt applied.

void UndertaleHost::forget_walls() { last_wall_hash = 0; }
void UndertaleHost::set_nojoin(bool on) { nojoin = on; last_wall_hash = 0; std::lock_guard<std::mutex> g(out_mtx); fig_pre_seq = (uint64_t)-1; }   // tests

PackedFloat32Array UndertaleHost::get_walls(double height_scale, int max_blocks, double tilt_deg) {
	const double a = tilt_deg * 3.14159265358979 / 180.0;
	const float sa = (float)sin(a), ca = (float)cos(a), hs = (float)height_scale;
	std::vector<UtVoxel> v; float fd[4];
	{
		std::lock_guard<std::mutex> g(out_mtx);
		v.resize(wall_count);
		if (wall_count) memcpy(v.data(), wall_snap.data(), (size_t)wall_count * sizeof(UtVoxel));
		memcpy(fd, fade, sizeof fd);
	}
	const float fa = fd[3] > 1.0f ? 1.0f : fd[3];
	int count = (int)v.size() < max_blocks ? (int)v.size() : max_blocks;
	// Build 15.2 (speed, same picture): the same walls as last time (standing still, a text box) - nothing to rebuild or
	// send to the GPU. One float -1 tells hologram.gd to keep what it has.
	{
		uint64_t h = 1469598103934665603ull;
		const uint32_t *q = (const uint32_t *)v.data();
		const size_t nq = (size_t)count * sizeof(UtVoxel) / 4;   // 12 bytes each: whole 32-bit words
		for (size_t i = 0; i < nq; i++) { h ^= q[i]; h *= 1099511628211ull; h ^= h >> 29; }
		const double prm[7] = { height_scale, tilt_deg, (double)fd[0], (double)fd[1], (double)fd[2], (double)fd[3], (double)count };
		for (int i = 0; i < 7; i++) { uint64_t b; memcpy(&b, &prm[i], 8); h ^= b; h *= 1099511628211ull; }
		if (h == last_wall_hash) { PackedFloat32Array same; same.push_back(-1.0f); return same; }
		last_wall_hash = h;
	}
	// Build 15.2 (speed, same picture): blocks that sit on top of each other with the same colour become one block -
	// a face pixel and the one right under it (same column and foot), a box side's level and the level above it (same
	// spot). The block shader shades by face direction only, so one tall block = the stack it replaces. Joined only
	// when they follow each other in the list (the order the game builds them in).
	std::vector<int> run(count, 1);
	int outn = 0;
	if (nojoin) outn = count;
	else {
		int head = -1, hkind = 0;
		for (int k = 0; k < count; k++) {
			UtVoxel &e = v[k];
			const int kind = (e.group == -6) ? 2 : ((e.group >= -1 || e.group < -7) ? 1 : (e.group == -4 ? 3 : 0));
			if (head >= 0 && kind == hkind && kind != 0) {
				UtVoxel &h = v[head];
				if (kind == 1 && h.x == e.x && h.foot == e.foot && h.y + run[head] == e.y && h.r == e.r && h.g == e.g && h.b == e.b) {
					run[head]++; run[k] = 0; continue;
				}
				if (kind == 3 && h.y == e.y && h.foot == e.foot && h.x + (h.a ? h.a : 1) == e.x && h.r == e.r && h.g == e.g && h.b == e.b) {
					// 15.6: a raised shape's top (skin) pixel next to the one before it in the row, same height and colour:
					// one longer strip (the skin is a run of a pixels already)
					const int hn = h.a ? h.a : 1, en = e.a ? e.a : 1;
					if (hn + en <= 255) { h.a = (uint8_t)(hn + en); run[k] = 0; continue; }
				}
				if (kind == 2 && h.x == e.x && h.y == e.y && h.r == e.r && h.g == e.g && h.b == e.b) {
					const int hn = h.a ? h.a : 1, en = e.a ? e.a : 1;
					if (e.foot == h.foot + hn && hn + en <= 255) { h.a = (uint8_t)(hn + en); run[k] = 0; continue; }
				}
			}
			head = k; hkind = kind;
			outn++;
		}
	}
	if (OS::get_singleton()->has_environment("UT_WSTAT")) {
		int hist[10] = {0}; for (int k = 0; k < count; k++) { int gi = v[k].group <= -2 && v[k].group >= -7 ? -v[k].group : (v[k].group == -1 ? 1 : 0); hist[gi]++; }
		UtilityFunctions::print("WSTAT walls ", count, " -> blocks ", outn, "  face>=0 ", hist[0], " face-1 ", hist[1], " -2 ", hist[2], " -3 ", hist[3], " -4 ", hist[4], " -5 ", hist[5], " -6 ", hist[6], " -7 ", hist[7]);
	}
	PackedFloat32Array out;
	out.resize((int64_t)outn * 16);
	float *w = out.ptrw();
	int o = 0;
	for (int k = 0; k < count; k++) {
		if (!run[k]) continue;
		const UtVoxel &e = v[k];
		float *m = w + (size_t)(o++) * 16;
		m[1] = m[2] = m[4] = m[6] = m[8] = m[9] = 0;
		if (e.group == -4) {            // skin: the picture on top of a raised run, 1 px thick, top at foot
			const float zr = (float)e.y + 0.5f - (float)H, len = (float)e.a, top = (float)e.foot * hs;
			m[0] = len; m[3] = e.x + len * 0.5f - W / 2;
			m[5] = hs; m[7] = -zr * sa + top - hs * 0.5f;
			m[10] = 1; m[11] = H / 2.0f + zr * ca;
		} else if (e.group == -2) {     // raised body: a run of a.. pixels in row y, foot = height
			const float zr = (float)e.y + 0.5f - (float)H, len = (float)e.a, ht = (float)e.foot * hs;
			m[0] = len; m[3] = e.x + len * 0.5f - W / 2;
			m[5] = ht; m[7] = -zr * sa + ht * 0.5f;
			m[10] = 1; m[11] = H / 2.0f + zr * ca;
		} else if (e.group == -3) {     // body behind a face column: from the edge row back a.. rows, as tall as the face
			const float zrel = (float)e.foot - (float)H, ht = (float)(e.foot - e.y) * hs, dp = (float)e.a;
			m[0] = 1; m[3] = e.x - W / 2 + 0.5f;
			m[5] = ht; m[7] = -zrel * sa + ht * 0.5f;
			m[10] = dp; m[11] = H / 2.0f + zrel * ca - 1.0f - dp * 0.5f;
		} else if (e.group == -6) {     // a box's side: a stack of a.. pixels from height level foot
			const float zr = (float)e.y + 0.5f - (float)H, n = (float)(e.a ? e.a : 1);
			m[0] = 1; m[3] = e.x - W / 2 + 0.5f;
			m[5] = n * hs; m[7] = -zr * sa + ((float)e.foot + n * 0.5f) * hs;
			m[10] = 1; m[11] = H / 2.0f + zr * ca;
		} else if (e.group == -7) {     // water bank: from foot (under the floor) up to the floor
			const float zr = (float)e.y + 0.5f - (float)H, d = (float)(-e.foot) * hs;
			m[0] = 1; m[3] = e.x - W / 2 + 0.5f;
			m[5] = d; m[7] = -zr * sa - d * 0.5f;
			m[10] = 1; m[11] = H / 2.0f + zr * ca;
		} else if (e.group == -5) {     // a gateway voxel: like a face pixel, 6 px thick (front on the floor edge)
			const float zrel = (float)e.foot - (float)H, T = 6.0f;
			m[0] = 1; m[3] = e.x - W / 2 + 0.5f;
			m[5] = hs; m[7] = -zrel * sa + (float)(e.foot - e.y - 0.5f) * hs;
			m[10] = T; m[11] = H / 2.0f + zrel * ca - T * 0.5f;
		} else {                        // a face pixel standing up (15.2: run[k] pixels down from row y)
			const float zrel = (float)e.foot - (float)H, n = (float)run[k];
			m[0] = 1; m[3] = e.x - W / 2 + 0.5f;
			m[5] = hs * n; m[7] = -zrel * sa + ((float)(e.foot - e.y) - n * 0.5f) * hs;
			m[10] = 1; m[11] = H / 2.0f + zrel * ca - 0.5f;
		}
		m[12] = e.r / 255.0f * (1.0f - fa) + fd[0] * fa; m[13] = e.g / 255.0f * (1.0f - fa) + fd[1] * fa; m[14] = e.b / 255.0f * (1.0f - fa) + fd[2] * fa; m[15] = 1.0f;
	}
	return out;
}

// Letters / small sprites of the windows layer inside rect (640x480 pixels) as blocks: units = 640-pixels, centred on
// the rect, y up, blocks pushed out by half their depth (toward the viewer).
PackedFloat32Array UndertaleHost::get_win_voxels(const Rect2i &r, double depth_px, int max_blocks) {
	std::vector<UtVoxel> v; float fd[4];
	{
		std::lock_guard<std::mutex> g(out_mtx);
		v.resize(winvox_count);
		if (winvox_count) memcpy(v.data(), winvox_snap.data(), (size_t)winvox_count * sizeof(UtVoxel));
		memcpy(fd, fade, sizeof fd);
	}
	const float fa = fd[3] > 1.0f ? 1.0f : fd[3], d = (float)depth_px;
	const float cx = r.position.x + r.size.x * 0.5f, cy = r.position.y + r.size.y * 0.5f;
	PackedFloat32Array out;
	std::vector<float> tmp; tmp.reserve(16 * 1024);
	/* the letters draw over everything (walls included) without a depth test, so they are drawn in painter's order:
	   from the outside of the box toward its middle (the player looks at a text box from about its middle, so a block
	   nearer the middle is the one in front where two blocks overlap) */
	std::vector<const UtVoxel *> ord; ord.reserve(v.size());
	for (const UtVoxel &e : v) if (!(e.x < r.position.x || e.y < r.position.y || e.x >= r.position.x + r.size.x || e.y >= r.position.y + r.size.y)) ord.push_back(&e);
	std::stable_sort(ord.begin(), ord.end(), [cx, cy](const UtVoxel *a, const UtVoxel *b) {
		return fabsf(a->x + 0.5f - cx) + fabsf(a->y + 0.5f - cy) > fabsf(b->x + 0.5f - cx) + fabsf(b->y + 0.5f - cy); });
	/* Build 13: Undertale's letters are drawn with each font pixel doubled (a 2x2 square of one colour), so such a square
	   is ONE block twice as big - the same look with a quarter of the blocks. A full item box needed more than the limit;
	   the blocks nearest the box's middle were cut and left a diamond-shaped hole in the item names. */
	const int rw = r.size.x, rh = r.size.y;
	std::vector<int> at((size_t)rw * rh, -1);   // index into ord, per pixel of the rect
	for (size_t k = 0; k < ord.size(); k++) at[(size_t)(ord[k]->y - r.position.y) * rw + (ord[k]->x - r.position.x)] = (int)k;
	auto rgb = [](const UtVoxel *q) { return (uint32_t)q->r << 16 | (uint32_t)q->g << 8 | q->b; };
	auto quad = [&](int px, int py) -> bool {   // a whole same-colour 2x2 with its top-left at (px, py), rect pixels
		if (px < 0 || py < 0 || px + 1 >= rw || py + 1 >= rh) return false;
		int a0 = at[(size_t)py * rw + px], a1 = at[(size_t)py * rw + px + 1], a2 = at[(size_t)(py + 1) * rw + px], a3 = at[(size_t)(py + 1) * rw + px + 1];
		if (a0 < 0 || a1 < 0 || a2 < 0 || a3 < 0) return false;
		uint32_t c = rgb(ord[a0]); return rgb(ord[a1]) == c && rgb(ord[a2]) == c && rgb(ord[a3]) == c; };
	int best_par = 0, best_cnt = -1;   // which 2x2 grid the letters sit on (x / y parity)
	for (int par = 0; par < 4; par++) { int cnt = 0;
		for (int py = par >> 1; py + 1 < rh; py += 2) for (int px = par & 1; px + 1 < rw; px += 2) if (quad(px, py)) cnt++;
		if (cnt > best_cnt) { best_cnt = cnt; best_par = par; } }
	std::vector<uint8_t> done(ord.size(), 0);
	std::vector<int> big(ord.size(), 0);   // 1 = this voxel is the top-left of a 2x2 block
	for (int py = best_par >> 1; py + 1 < rh; py += 2) for (int px = best_par & 1; px + 1 < rw; px += 2) if (quad(px, py)) {
		big[at[(size_t)py * rw + px]] = 1;
		done[at[(size_t)py * rw + px + 1]] = done[at[(size_t)(py + 1) * rw + px]] = done[at[(size_t)(py + 1) * rw + px + 1]] = 1; }
	int n = 0;
	for (size_t k = 0; k < ord.size(); k++) {
		if (done[k]) continue;
		const UtVoxel &e = *ord[k];
		if (n >= max_blocks) break;
		const float sz = big[k] ? 2.0f : 1.0f;
		float m[16] = { sz, 0, 0, e.x - cx + sz * 0.5f, 0, sz, 0, cy - e.y - sz * 0.5f, 0, 0, d, d * 0.5f,
			e.r / 255.0f * (1.0f - fa) + fd[0] * fa, e.g / 255.0f * (1.0f - fa) + fd[1] * fa, e.b / 255.0f * (1.0f - fa) + fd[2] * fa, 1.0f };
		tmp.insert(tmp.end(), m, m + 16);
		n++;
	}
	out.resize((int64_t)tmp.size());
	if (!tmp.empty()) memcpy(out.ptrw(), tmp.data(), tmp.size() * sizeof(float));
	return out;
}

int UndertaleHost::save_state(const String &path, const String &label) {
	if (lstate != 2) return -1;
	std::lock_guard<std::mutex> g(core_mtx);
	return ut_save_state(path.utf8().get_data(), label.utf8().get_data());
}
int UndertaleHost::load_state(const String &path) {
	if (lstate != 2) return -1;
	std::lock_guard<std::mutex> g(core_mtx);
	int r = ut_load_state(path.utf8().get_data());
	copy_outputs(ut_status());
	return r;
}
String UndertaleHost::state_error(int code) { return String(ut_state_error(code)); }
Dictionary UndertaleHost::peek_state(const String &path) {
	Dictionary d;
	if (lstate != 2) { d["ok"] = false; return d; }
	int64_t t = 0; char label[64] = {0}; int fr = 0;
	int r;
	{
		std::lock_guard<std::mutex> g(core_mtx);
		r = ut_peek_state(path.utf8().get_data(), &t, label, sizeof label, &fr);
	}
	d["ok"] = (r == 0); d["time"] = t; d["label"] = String(label); d["frame"] = fr;
	return d;
}

String UndertaleHost::console(const String &line) {
	if (lstate != 2) return String("the game is not loaded");
	if (running && !paused) {
		std::unique_lock<std::mutex> lk(cmd_mtx);
		cmd_line = line.utf8().get_data();
		cmd_pending = true;
		cmd_done = false;
		if (!cmd_cv.wait_for(lk, std::chrono::seconds(3), [this] { return cmd_done; })) {
			cmd_pending = false;
			return String("the game did not answer");
		}
		return String::utf8(cmd_reply.c_str());
	}
	std::vector<char> out(262144, 0);
	std::lock_guard<std::mutex> g(core_mtx);
	ut_console(line.utf8().get_data(), out.data(), (int)out.size());
	copy_outputs(ut_status());      // e.g. "end": the app must see the game ended
	return String::utf8(out.data());
}

String UndertaleHost::messages() {
	if (lstate != 2) return String();
	return String::utf8(ut_messages());
}

void UndertaleHost::_bind_methods() {
	ClassDB::bind_method(D_METHOD("init", "game_dir", "save_dir"), &UndertaleHost::init);
	ClassDB::bind_method(D_METHOD("get_load_state"), &UndertaleHost::get_load_state);
	ClassDB::bind_method(D_METHOD("get_load_error"), &UndertaleHost::get_load_error);
	ClassDB::bind_method(D_METHOD("start_game"), &UndertaleHost::start_game);
	ClassDB::bind_method(D_METHOD("end_game"), &UndertaleHost::end_game);
	ClassDB::bind_method(D_METHOD("stop"), &UndertaleHost::stop);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &UndertaleHost::set_paused);
	ClassDB::bind_method(D_METHOD("is_running"), &UndertaleHost::is_running);
	ClassDB::bind_method(D_METHOD("step", "frames"), &UndertaleHost::step);
	ClassDB::bind_method(D_METHOD("set_keys", "bits"), &UndertaleHost::set_keys);
	ClassDB::bind_method(D_METHOD("set_layers", "on"), &UndertaleHost::set_layers);
	ClassDB::bind_method(D_METHOD("set_voxels", "on"), &UndertaleHost::set_voxels);
	ClassDB::bind_method(D_METHOD("get_seq"), &UndertaleHost::get_seq);
	ClassDB::bind_method(D_METHOD("get_frame"), &UndertaleHost::get_frame);
	ClassDB::bind_method(D_METHOD("get_layer", "plane"), &UndertaleHost::get_layer);
	ClassDB::bind_method(D_METHOD("get_layer_bbox", "plane"), &UndertaleHost::get_layer_bbox);
	ClassDB::bind_method(D_METHOD("get_windows_full"), &UndertaleHost::get_windows_full);
	ClassDB::bind_method(D_METHOD("get_status"), &UndertaleHost::get_status);
	ClassDB::bind_method(D_METHOD("get_panel_lift"), &UndertaleHost::get_panel_lift);
	ClassDB::bind_method(D_METHOD("get_frame_count"), &UndertaleHost::get_frame_count);
	ClassDB::bind_method(D_METHOD("get_frame_ms"), &UndertaleHost::get_frame_ms);
	ClassDB::bind_method(D_METHOD("get_frame_ms_max"), &UndertaleHost::get_frame_ms_max);
	ClassDB::bind_method(D_METHOD("get_window_boxes"), &UndertaleHost::get_window_boxes);
	ClassDB::bind_method(D_METHOD("get_voxels", "standing", "depth_px", "max_blocks", "tilt_deg"), &UndertaleHost::get_voxels, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("get_voices"), &UndertaleHost::get_voices);
	ClassDB::bind_method(D_METHOD("set_walls", "on"), &UndertaleHost::set_walls);
	ClassDB::bind_method(D_METHOD("set_text_blocks", "on"), &UndertaleHost::set_text_blocks);
	ClassDB::bind_method(D_METHOD("set_nojoin", "on"), &UndertaleHost::set_nojoin);
	ClassDB::bind_method(D_METHOD("forget_walls"), &UndertaleHost::forget_walls);
	ClassDB::bind_method(D_METHOD("get_walls", "height_scale", "max_blocks", "tilt_deg"), &UndertaleHost::get_walls);
	ClassDB::bind_method(D_METHOD("get_win_voxels", "rect640", "depth_px", "max_blocks"), &UndertaleHost::get_win_voxels);
	ClassDB::bind_method(D_METHOD("sound_count"), &UndertaleHost::sound_count);
	ClassDB::bind_method(D_METHOD("sound_info", "sound"), &UndertaleHost::sound_info);
	ClassDB::bind_method(D_METHOD("save_state", "path", "label"), &UndertaleHost::save_state);
	ClassDB::bind_method(D_METHOD("load_state", "path"), &UndertaleHost::load_state);
	ClassDB::bind_method(D_METHOD("state_error", "code"), &UndertaleHost::state_error);
	ClassDB::bind_method(D_METHOD("peek_state", "path"), &UndertaleHost::peek_state);
	ClassDB::bind_method(D_METHOD("console", "line"), &UndertaleHost::console);
	ClassDB::bind_method(D_METHOD("messages"), &UndertaleHost::messages);
}
