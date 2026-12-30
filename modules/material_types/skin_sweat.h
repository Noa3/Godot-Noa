/**************************************************************************/
/*  skin_sweat.h                                                          */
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

#include "core/math/random_pcg.h"
#include "core/math/vector3i.h"
#include "core/object/worker_thread_pool.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/image_texture.h"

class MeshInstance3D;
class SkinMaterial;

// Godot-Noa: sweat on skin. Beads grow at sweat glands, touching beads join, drops run down with gravity and stick on wrinkles
// and hair, and leave a thin wet film that dries. The simulation runs in the UV2 layout of the mesh (which must not overlap) and
// writes one RGBA8 map that the SkinMaterial shader (sweat_enabled) reads. Design and numbers: docs/godot-noa/SKIN_SWEAT.md.
class SkinSweat : public Node {
	GDCLASS(SkinSweat, Node);

public:
	enum MapSize {
		MAP_SIZE_1024 = 1024,
		MAP_SIZE_2048 = 2048,
		MAP_SIZE_4096 = 4096,
	};

private:
	struct Bead {
		Vector2 pos; // texels
		float mass = 0.0; // mm^3, footprint radius = cbrt(mass) mm
		bool gland = false;
	};
	struct Drop {
		Vector2 pos;
		Vector2 dir = Vector2(0, 1);
		float mass = 0.0;
		float phase = 0.0;
		float seed = 0.0;
		float vel = 0.0;
	};

	// settings
	NodePath target_path;
	int surface = 0;
	Ref<Texture2D> rate_texture;
	Ref<Texture2D> friction_texture;
	int map_size = MAP_SIZE_2048;
	float amount = 0.6;
	int seed_value = 3;
	bool running = true;
	float drop_radius_mm = 1.0;
	float density = 1.0;
	float update_interval = 0.05;
	float dry_time = 25.0;

	// layout (millimeters, object space)
	LocalVector<Vector3> P;
	LocalVector<Vector2> UV;
	LocalVector<int> IDX;
	LocalVector<Vector3> tu, tv, tn;
	// Where two islands of the UV2 layout meet on the skin (same place in 3D, different place in UV): the triangle and edge on the other side.
	LocalVector<int> seam_tri, seam_edge, weld;
	int seam_crossings = 0;
	LocalVector<uint8_t> bad;
	LocalVector<LocalVector<int>> grid;
	int G = 128;
	int size = 0;
	float mm_per_texel = 0.15;
	float mm_scale = 1000.0;
	float area_mm2 = 2300.0;

	// state
	LocalVector<uint8_t> rate_map, friction_map, trail;
	LocalVector<Bead> beads;
	LocalVector<Drop> drops;
	LocalVector<float> hsum, hfade, hsx, hsy, hh;
	LocalVector<uint8_t> hmark;
	LocalVector<int> touched;
	// grid of the beads (merging, swallowing) and incremental output
	static const int CELL = 12;
	int cell_cols = 0;
	LocalVector<int> cell_head, bead_next;
	LocalVector<uint8_t> bead_dead;
	Vector<uint8_t> out_buf;
	bool out_ready = false;
	LocalVector<int> trail_dirty, water_prev;
	LocalVector<Bead> snap_beads;
	LocalVector<Drop> snap_drops;
	int snap_tb = 0;
	double snap_time = 0.0;
	bool compose_pending = false;
	WorkerThreadPool::TaskID compose_task = WorkerThreadPool::INVALID_TASK_ID;
	uint64_t t_step_us = 0, t_compose_us = 0, t_upload_us = 0;
	int n_step = 0, n_compose = 0, n_upload = 0;
	double sim_time = 0.0;
	double time_origin = 0.0;
	double since_update = 0.0;
	const double time_window = 600.0;
	RandomPCG rng;
	bool started = false;
	ObjectID target_id;

	Ref<Image> image;
	Ref<ImageTexture> texture;

	_FORCE_INLINE_ float _rand() { return rng.randf(); }
	int _find_tri(const Vector2 &p_uv) const;
	Vector3 _downhill(int p_tri, const Vector3 &p_down) const;
	float _lookup(const LocalVector<uint8_t> &p_map, const Vector2 &p) const;
	Vector2 _local_scale(const Vector2 &p) const;
	float _hash(int x, int y) const;
	float _vnoise(float x, float y) const;
	void _stamp_trail(const Vector2 &p, float r_px);
	void _merge_beads();
	void _build_bead_grid();
	void _remove_dead_beads();
	bool _spot_ok(const Vector2 &p) const;
	void _add_glands();
	void _add_beads(int p_count);
	void _cap(const Vector2 &p, float r_px, const Vector2 &dir0, float tail, float seed, float k);
	void _compose();
	void _compose_prepare();
	Vector2 _uv_per_mm(int p_tri, const Vector3 &p_v) const;
	bool _cross_seam(int p_tri, const Vector2 &p_from, const Vector2 &p_to, const Vector2 &p_duv, float p_mm, Vector2 &r_exit, Vector2 &r_pos, Vector2 &r_target, Vector2 &r_dir);
	void _compose_work();
	void _wait_compose();
	static void _compose_task_static(void *p_self);
	void _upload();
	void _update_texture_async();
	void _step(double dt, const Vector3 &p_down_obj);
	void _rebase();
	void _load_mask(const Ref<Texture2D> &p_tex, LocalVector<uint8_t> &r_map, uint8_t p_default);

	MeshInstance3D *_get_target() const;
	bool _setup();
	void _update_texture();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_target(const NodePath &p_path);
	NodePath get_target() const;
	void set_surface(int p_surface);
	int get_surface() const;
	void set_rate_texture(const Ref<Texture2D> &p_tex);
	Ref<Texture2D> get_rate_texture() const;
	void set_friction_texture(const Ref<Texture2D> &p_tex);
	Ref<Texture2D> get_friction_texture() const;
	void set_map_size(MapSize p_size);
	MapSize get_map_size() const;
	void set_amount(float p_amount);
	float get_amount() const;
	void set_random_seed(int p_seed);
	int get_random_seed() const;
	void set_running(bool p_running);
	bool is_running() const;
	void set_drop_radius_mm(float p_mm);
	float get_drop_radius_mm() const;
	void set_density(float p_density);
	float get_density() const;
	void set_dry_time(float p_seconds);
	float get_dry_time() const;

	void reset();
	// Advances the simulation by a given time without waiting for the physics process (for tests and for starting with wet skin).
	void simulate(float p_seconds);
	Ref<Texture2D> get_sweat_texture() const;
	Dictionary get_statistics() const;

	SkinSweat();
	~SkinSweat();
};

VARIANT_ENUM_CAST(SkinSweat::MapSize);
