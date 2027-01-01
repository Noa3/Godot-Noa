/**************************************************************************/
/*  surface_state_map.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/texture_rd.h"
#include "servers/rendering/rendering_device.h"

class Node3D;

// Godot-Noa: one map of what happened to the ground (prints, wetness, standing water, mud, trampled plants) that
// materials, terrain, weather and decals share. Events (stamp, wet, rain) change it; materials only read it.
//
// Two windows follow the target: a coarse one (default 1024 x 1024 cells of 4 cm) and a fine one (default 512 x 512 cells
// of 1 cm) for the details of boots and tyres. Each holds two RGBA16F textures:
//   A: displacement (m), moisture, standing water (m), snow (m)
//   B: compaction, mud, plant stand, lean direction (radians)
// The state is defined by a list of operations (stamp, wet, clear, step), run by compute shaders where the renderer has
// them (Forward+, Mobile) and by the same operations on the CPU elsewhere (Compatibility).
class SurfaceStateMap : public Node {
	GDCLASS(SurfaceStateMap, Node);

public:
	enum Pattern {
		PATTERN_ELLIPSE,
		PATTERN_RECT,
		PATTERN_BOOT,
	};

private:
	enum OpMode {
		OP_STAMP = 0,
		OP_WET = 1,
		OP_CLEAR = 2,
		OP_STEP = 3,
	};

	struct Op {
		int level = 0;
		int mode = OP_STAMP;
		Vector2i rect_min;
		Vector2i rect_size;
		float p[17] = {};
	};

	struct Level {
		int size = 0;
		float cell = 0.0f;
		bool in_use = false;
		bool placed = false;
		Vector2i centre_cell; // Centre of the window in cells (snapped).
		// GPU.
		RID rd_a[2];
		RID rd_b;
		RID set_event[2];
		RID set_step[2];
		int cur = 0; // Index of the texture of A that holds the current state (render thread).
		int published = -1; // What the materials were given (main thread).
		Ref<Texture2DRD> tex_a[2];
		Ref<Texture2DRD> tex_b;
		// CPU.
		Vector<float> cpu_a;
		Vector<float> cpu_b;
		Ref<Image> image_a;
		Ref<Image> image_b;
		Ref<ImageTexture> cpu_tex_a;
		Ref<ImageTexture> cpu_tex_b;
		bool cpu_dirty = false;
	};

	enum GPUState {
		GPU_NONE,
		GPU_PENDING,
		GPU_READY,
		GPU_FAILED,
	};

	static constexpr int LEVELS = 2;
	static constexpr int SNAP_CELLS = 16;

	bool enabled = true;
	NodePath target = NodePath("..");
	int coarse_size = 1024;
	float coarse_cell = 0.04f;
	int fine_size = 512;
	float fine_cell = 0.01f;
	bool prefer_gpu = true;
	bool auto_advance = true;
	bool record_events = false;
	float step_rate = 4.0f;
	float rain = 0.0f;
	float rain_depth_rate = 0.0008f;
	float dry_rate = 0.01f;
	float evaporation = 0.00004f;
	float infiltration = 0.0004f;
	float flow = 0.2f;
	float recover = 0.02f;
	float regrow = 0.02f;
	float snowfall = 0.0f;
	float snow_rate = 0.00005f;
	float temperature = 0.0f;
	float melt_rate = 0.000003f;
	float event_lifetime = 1800.0f;
	int max_events = 20000;
	int catch_up_steps = 64;
	double map_time = 0.0;
	uint32_t step_counter = 0;

	Level levels[LEVELS];
	LocalVector<Op> ops; // Waiting for the next flush (main thread).
	Mutex render_mutex;
	LocalVector<Op> render_ops; // Handed to the render thread.
	GPUState gpu_state = GPU_NONE;
	bool active = false;
	float step_accumulator = 0.0f;
	int64_t event_seq = 0;
	Array recorded;
	bool replaying = false;
	float idle_time = 0.0f;

	// GPU objects (render thread).
	RID shader_event;
	RID shader_step;
	RID pipeline_event;
	RID pipeline_step;

	void _build_levels();
	void _free_levels();
	void _gpu_init();
	void _gpu_init_done(bool p_ok);
	void _gpu_free();
	void _gpu_execute();
	void _publish();
	void _cpu_init();
	void _cpu_execute(const Op &p_op);
	void _cpu_upload();

	void _queue(const Op &p_op);
	void _flush();
	void _flush_slice(int p_max_steps);
	void _flush_all();
	void _try_begin_snapshot();
	bool _level_rect(int p_level, const Vector2 &p_centre, float p_extent, Vector2i &r_min, Vector2i &r_size) const;
	void _update_target();
	void _place_level(int p_level, const Vector2i &p_centre);
	void _clear_cells(int p_level, const Vector2i &p_min, const Vector2i &p_size);
	void _step(float p_dt);
	void _record(const Dictionary &p_event);
	void _compact_events();
	void _merge_events(Array &r_events) const;

	// Saving the state: the textures are read back asynchronously (GPU) and packed on a worker thread.
	struct SnapshotHeader {
		bool in_use[LEVELS] = {};
		int size[LEVELS] = {};
		float cell[LEVELS] = {};
		Vector2i centre[LEVELS];
		float rain = 0.0f;
		float snowfall = 0.0f;
		float temperature = 0.0f;
		double map_time = 0.0;
	};
	Mutex snapshot_mutex;
	bool snapshot_pending = false;
	bool snapshot_deferred = false;
	int snapshot_expected = 0;
	int snapshot_got = 0;
	bool snapshot_failed = false;
	SnapshotHeader snapshot_header;
	Vector<uint8_t> snapshot_data[LEVELS][2]; // Raw RGBA16F, as read back.
	WorkerThreadPool::TaskID snapshot_task = WorkerThreadPool::INVALID_TASK_ID;
	Vector<uint8_t> upload_data[LEVELS][2]; // Raw RGBA16F, waiting for the render thread.
	// Point samples (request_samples).
	static constexpr int MAX_SAMPLES = 1024;
	bool samples_pending = false;
	PackedVector3Array sample_points;
	RID sample_staging; // Render thread: MAX_SAMPLES x 1 RGBA16F, filled by copies of single cells.
	void _gpu_sample(const Vector<int32_t> &p_cells);
	void _samples_part_covered(const Vector<uint8_t> &p_data, const PackedInt32Array &p_covered);
	void _samples_finish(const PackedFloat32Array &p_data);
	void _gpu_snapshot();
	void _snapshot_part(const Vector<uint8_t> &p_data, int p_level, int p_layer);
	void _snapshot_finish();
	void _snapshot_compress();
	void _snapshot_emit(const PackedByteArray &p_bytes);
	void _gpu_upload();
	void _wait_snapshot();
	void since_event_reset() { idle_time = 0.0f; }
	Node3D *_get_target() const;
	Ref<Image> _read_back(int p_level, int p_layer);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void register_globals();
	static String get_shader_include_code();
	static Error save_shader_include(const String &p_path);

	void set_enabled(bool p_enabled);
	bool is_enabled() const;
	void set_target(const NodePath &p_target);
	NodePath get_target() const;
	void set_coarse_size(int p_size);
	int get_coarse_size() const;
	void set_coarse_cell(float p_cell);
	float get_coarse_cell() const;
	void set_fine_size(int p_size);
	int get_fine_size() const;
	void set_fine_cell(float p_cell);
	float get_fine_cell() const;
	void set_prefer_gpu(bool p_prefer);
	bool get_prefer_gpu() const;
	void set_auto_advance(bool p_auto);
	bool is_auto_advance() const;
	void set_record_events(bool p_record);
	bool is_recording_events() const;
	void set_step_rate(float p_rate);
	float get_step_rate() const;
	void set_rain(float p_rain);
	float get_rain() const;
	void set_rain_depth_rate(float p_rate);
	float get_rain_depth_rate() const;
	void set_dry_rate(float p_rate);
	float get_dry_rate() const;
	void set_evaporation(float p_rate);
	float get_evaporation() const;
	void set_infiltration(float p_rate);
	float get_infiltration() const;
	void set_flow(float p_flow);
	float get_flow() const;
	void set_recover(float p_rate);
	float get_recover() const;
	void set_regrow(float p_rate);
	float get_regrow() const;
	void set_snowfall(float p_snowfall);
	float get_snowfall() const;
	void set_snow_rate(float p_rate);
	float get_snow_rate() const;
	void set_temperature(float p_temperature);
	float get_temperature() const;
	void set_melt_rate(float p_rate);
	float get_melt_rate() const;
	void set_event_lifetime(float p_seconds);
	float get_event_lifetime() const;
	void set_catch_up_steps(int p_steps);
	int get_catch_up_steps() const;
	void set_max_events(int p_count);
	int get_max_events() const;

	String get_backend() const;
	bool is_ready() const;

	void stamp(const Vector3 &p_position, float p_yaw, float p_half_length, float p_half_width, float p_depth, Pattern p_pattern = PATTERN_ELLIPSE, const Dictionary &p_options = Dictionary());
	void stamp_line(const Vector3 &p_from, const Vector3 &p_to, float p_width, float p_depth, const Dictionary &p_options = Dictionary());
	void wet(const Vector3 &p_position, float p_radius, float p_amount);
	void advance(float p_dt);
	void flush();
	int get_pending_steps() const;

	void apply_event(const Dictionary &p_event);
	Array get_recorded_events() const;
	void clear_recorded_events();
	void compact_recorded_events();

	bool request_samples(const PackedVector3Array &p_points);
	void request_state_bytes();
	Error restore_state_bytes(const PackedByteArray &p_bytes);

	Ref<Image> get_state_image(int p_level, int p_layer);
	int get_level_size(int p_level) const;
	float get_level_cell(int p_level) const;
	Vector2 get_level_centre(int p_level) const;

	SurfaceStateMap();
	~SurfaceStateMap();
};

VARIANT_ENUM_CAST(SurfaceStateMap::Pattern);
