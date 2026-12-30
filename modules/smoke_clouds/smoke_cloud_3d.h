/**************************************************************************/
/*  smoke_cloud_3d.h                                                      */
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

#include "core/object/callable_mp.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

class PhysicsDirectSpaceState3D;

// Godot-Noa: a cloud of smoke that spreads from a point (a smoke grenade). Its density lives in a coarse 3D grid on the CPU:
// the smoke fills the space around the source, nearest cells first, measured around walls and not through them, until its volume is
// used up. The grid is uploaded as a 3D texture and ray-marched in a shader that lights it with the lamps, flashes and the sun,
// in the cloud's own colour.
class SmokeCloud3D : public Node3D {
	GDCLASS(SmokeCloud3D, Node3D);

private:
	// Settings.
	Vector3 size = Vector3(14, 8, 14);
	float cell_size = 0.4f;
	float volume = 150.0f;
	float emit_time = 2.0f;
	float refill_time = 3.0f;
	uint32_t collision_mask = 1;
	bool auto_start = true;
	float lifetime = 20.0f;
	float fade_time = 4.0f;
	Color color = Color(0.72f, 0.74f, 0.78f);
	float density = 2.5f;
	float erosion = 0.6f;
	float billows = 0.45f;
	float edge_roughness = 0.6f;
	float base_spread = 0.5f;
	float surface_shadow = 0.8f;
	Color shade_color = Color(0.9f, 0.95f, 1.0f);
	float noise_scale = 0.8f;
	float noise_speed = 0.15f;
	Vector3 wind = Vector3(0, 0.3f, 0);
	float ambient = 1.0f;
	float sun_glow = 1.0f;
	float light_glow = 1.0f;
	int max_lamps = 3;
	float anisotropy = 0.6f;
	int steps = 48;
	bool receive_shadows = true;
	bool use_shadow_maps = true;
	int self_shadow_steps = 3;
	float self_shadow_strength = 0.85f;
	float self_shadow_length = 6.0f;

	// The grid.
	Vector3i dims;
	float voxel = 0.5f;
	Vector3 grid_origin; // Corner of the grid with the smallest coordinates, world space.
	Vector3 grid_center;
	Vector3 noise_origin; // Godot-Noa: total shift of the world by a FloatingOrigin (wrapped).
	Vector3 grid_extent; // Size of the grid in meters.
	Vector<float> cells; // Density now, 0 to 1.
	Vector<float> target; // Density the cell moves toward.
	Vector<float> hole; // 1 where smoke was just taken out, going back to 0.
	Vector<float> dist; // Distance from the source around the walls (valid where stamp matches).
	Vector<uint32_t> stamp;
	uint32_t stamp_generation = 0;
	Vector<int> fill_order; // Cells nearest to the source first.
	bool has_holes = false;
	Vector<uint8_t> voxel_state; // 0 unknown, 1 free, 2 inside a body.
	Vector<uint8_t> face_state[3]; // 0 unknown, 1 open, 2 closed; the face between a cell and its +x/+y/+z neighbor.
	int source_index = -1;
	float total_cells = 0.0f; // Volume of the cloud in cells.
	double age = 0.0;
	double cache_age = 0.0;
	float opacity = 1.0f;
	bool running = false;
	bool emitting = false;
	bool fading = false;
	bool texture_dirty = false;
	int upload_counter = 0;
	Ref<ImageTexture3D> grid_texture;

	// Drawing.
	MeshInstance3D *mesh_instance = nullptr;
	Ref<ShaderMaterial> material;
	ObjectID sun_id;
	uint64_t sun_scan_frame = 0;
	Vector<ObjectID> lamp_candidates;
	uint64_t lamp_scan_frame = 0;
	bool lamp_rescan = true;
	bool tree_connected = false;

	static Ref<Shader> shader;
	static Ref<Mesh> box_mesh;

	void _ensure_instance();
	void _push_parameters();
	void _push_frame_state();
	DirectionalLight3D *_find_sun();
	void _scan_lamps();
	void _node_added(Node *p_node);

	_FORCE_INLINE_ int _index(int p_x, int p_y, int p_z) const { return p_x + dims.x * (p_y + dims.y * p_z); }
	PhysicsDirectSpaceState3D *_space();
	Vector3 _cell_center(int p_x, int p_y, int p_z) const;
	bool _cell_solid(PhysicsDirectSpaceState3D *p_space, int p_x, int p_y, int p_z);
	bool _face_open(PhysicsDirectSpaceState3D *p_space, int p_axis, int p_x, int p_y, int p_z);
	void _simulate(double p_delta);
	void _compute_fill_order(PhysicsDirectSpaceState3D *p_space);
	void _update_cells(float p_delta);
	void _upload();
	void _finish();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup();

	// Starts (or restarts) the cloud at the position of the node: the grid is set up around it and the smoke begins to flow.
	void start();
	void apply_world_shift(const Vector3 &p_offset);
	// Lets the smoke thin out and ends the cloud.
	void fade_out();
	// Removes all smoke at once.
	void clear();
	// Takes the smoke out of a sphere (a shot, an explosion). Smoke flows back into it from the sides.
	void add_hole(const Vector3 &p_position, float p_radius);
	float get_density_at(const Vector3 &p_position) const;
	bool is_active() const;

	void set_size(const Vector3 &p_size);
	Vector3 get_size() const;
	void set_cell_size(float p_size);
	float get_cell_size() const;
	void set_volume(float p_volume);
	float get_volume() const;
	void set_emit_time(float p_time);
	float get_emit_time() const;
	void set_refill_time(float p_time);
	float get_refill_time() const;
	void set_collision_mask(uint32_t p_mask);
	uint32_t get_collision_mask() const;
	void set_auto_start(bool p_start);
	bool get_auto_start() const;
	void set_lifetime(float p_lifetime);
	float get_lifetime() const;
	void set_fade_time(float p_time);
	float get_fade_time() const;
	void set_color(const Color &p_color);
	Color get_color() const;
	void set_density(float p_density);
	float get_density() const;
	void set_erosion(float p_erosion);
	float get_erosion() const;
	void set_billows(float p_billows);
	float get_billows() const;
	void set_edge_roughness(float p_roughness);
	float get_edge_roughness() const;
	void set_base_spread(float p_spread);
	float get_base_spread() const;
	void set_surface_shadow(float p_shadow);
	float get_surface_shadow() const;
	void set_shade_color(const Color &p_color);
	Color get_shade_color() const;
	void set_noise_scale(float p_scale);
	float get_noise_scale() const;
	void set_noise_speed(float p_speed);
	float get_noise_speed() const;
	void set_wind(const Vector3 &p_wind);
	Vector3 get_wind() const;
	void set_ambient(float p_ambient);
	float get_ambient() const;
	void set_sun_glow(float p_glow);
	float get_sun_glow() const;
	void set_light_glow(float p_glow);
	float get_light_glow() const;
	void set_max_lamps(int p_max);
	int get_max_lamps() const;
	void set_anisotropy(float p_anisotropy);
	float get_anisotropy() const;
	void set_steps(int p_steps);
	int get_steps() const;
	void set_receive_shadows(bool p_receive);
	bool get_receive_shadows() const;
	void set_use_shadow_maps(bool p_use);
	bool get_use_shadow_maps() const;
	void set_self_shadow_steps(int p_steps);
	int get_self_shadow_steps() const;
	void set_self_shadow_strength(float p_strength);
	float get_self_shadow_strength() const;
	void set_self_shadow_length(float p_length);
	float get_self_shadow_length() const;

	SmokeCloud3D();
};
