/**************************************************************************/
/*  bb_terrain.h                                                          */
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

#include "bb_terrain_data.h"

#include "core/templates/vector.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

class HeightMapShape3D;

// Godot-Noa: a heightmap terrain. It draws the height map as a geometry clipmap: rings of triangles around the
// camera, each ring with half the detail of the one inside it, so the whole terrain costs a fixed number of triangles.
// The heights are read in the vertex shader, so changing the data does not rebuild any mesh.
class BBTerrain : public Node3D {
	GDCLASS(BBTerrain, Node3D);

public:
	static constexpr int LAYER_COUNT = 4;

private:
	struct Layer {
		Ref<Texture2D> albedo;
		Ref<Texture2D> normal;
		float tile_size = 4.0f;
		float roughness = 0.9f;
	};

	Ref<BBTerrainData> data;
	NodePath target;
	int lod_grid = 64;
	int lod_levels = 8;
	Layer layers[LAYER_COUNT];
	int slope_layer = -1;
	float slope_start = 35.0f;
	float slope_end = 50.0f;
	float macro_variation = 0.3f;
	float normal_strength = 1.0f;
	int shadow_mode = 1; // 0 off, 1 on, 2 double sided, 3 shadows only.
	bool use_surface_state = true;
	ObjectID state_map_id;
	bool collision_enabled = true;
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;

	// Runtime state.
	Ref<ArrayMesh> ring_mesh; // Levels 1 and up: a square ring.
	Ref<ArrayMesh> center_mesh; // Level 0: a full square.
	Ref<ShaderMaterial> material;
	Ref<ImageTexture> height_tex;
	Ref<ImageTexture> normal_tex;
	Ref<ImageTexture> splat_tex;
	int tex_resolution = 0;
	Vector<RID> instances;
	Vector2 last_snap;
	bool snap_valid = false;
	bool data_dirty = true;
	bool collision_dirty = false;
	float collision_timer = 0.0f;
	bool in_world = false;

#ifndef PHYSICS_3D_DISABLED
	RID body;
	Ref<HeightMapShape3D> shape;
#endif

	static Ref<Shader> shader;
	static Ref<Shader> shader_state;

	Ref<ArrayMesh> _build_mesh(bool p_with_hole);
	void _build_meshes();
	void _create_instances();
	void _free_instances();
	void _apply_instance_settings();
	void _ensure_material();
	Ref<Shader> _get_shader();
	void _update_state_map();
	void _node_added(Node *p_node);
	void _node_removed(Node *p_node);
	void _push_layer_parameters();
	void _update_textures();
	void _update_mesh_bounds();
	void _update_clipmap(bool p_force);
	void _update_visibility();
	Vector3 _get_focus_position() const;
	void _data_changed();
	void _update_collision(bool p_rebuild_body);
	void _free_collision();
	void _rebuild();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup_static();

	void set_data(const Ref<BBTerrainData> &p_data);
	Ref<BBTerrainData> get_data() const { return data; }
	void set_target(const NodePath &p_target);
	NodePath get_target() const { return target; }
	void set_lod_grid(int p_grid);
	int get_lod_grid() const { return lod_grid; }
	void set_lod_levels(int p_levels);
	int get_lod_levels() const { return lod_levels; }

	void set_layer_albedo(int p_layer, const Ref<Texture2D> &p_texture);
	Ref<Texture2D> get_layer_albedo(int p_layer) const;
	void set_layer_normal(int p_layer, const Ref<Texture2D> &p_texture);
	Ref<Texture2D> get_layer_normal(int p_layer) const;
	void set_layer_tile_size(int p_layer, float p_size);
	float get_layer_tile_size(int p_layer) const;
	void set_layer_roughness(int p_layer, float p_roughness);
	float get_layer_roughness(int p_layer) const;

	void set_slope_layer(int p_layer);
	int get_slope_layer() const { return slope_layer; }
	void set_slope_start(float p_degrees);
	float get_slope_start() const { return slope_start; }
	void set_slope_end(float p_degrees);
	float get_slope_end() const { return slope_end; }
	void set_macro_variation(float p_amount);
	float get_macro_variation() const { return macro_variation; }
	void set_use_surface_state(bool p_use);
	bool is_using_surface_state() const { return use_surface_state; }
	void set_normal_strength(float p_strength);
	float get_normal_strength() const { return normal_strength; }
	void set_shadow_mode(int p_mode);
	int get_shadow_mode() const { return shadow_mode; }

	void set_collision_enabled(bool p_enabled);
	bool is_collision_enabled() const { return collision_enabled; }
	void set_collision_layer(uint32_t p_layer);
	uint32_t get_collision_layer() const { return collision_layer; }
	void set_collision_mask(uint32_t p_mask);
	uint32_t get_collision_mask() const { return collision_mask; }

	Vector3 get_focus_position() const { return _get_focus_position(); }
	float get_height_at(const Vector3 &p_world_position) const;
	Vector3 get_normal_at(const Vector3 &p_world_position) const;
	Vector3 intersect_ray(const Vector3 &p_origin, const Vector3 &p_direction, float p_max_distance = 100000.0f) const;
	void refresh();

	PackedStringArray get_configuration_warnings() const override;

	BBTerrain();
	~BBTerrain();
};
