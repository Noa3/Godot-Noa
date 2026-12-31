/**************************************************************************/
/*  bb_terrain_foliage.h                                                  */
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

#include "bb_terrain.h"

#include "core/templates/hash_map.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"
#include "scene/resources/texture.h"

// Godot-Noa: grass, bushes and trees on a BBTerrain. The instances are created in chunks around the camera from the
// height map and the painted texture layers, drawn as MultiMeshes, and thrown away again when they are far away.
// Nothing is stored in the scene: the same settings always give the same plants (the seed decides).
class BBTerrainFoliage : public Node3D {
	GDCLASS(BBTerrainFoliage, Node3D);

public:
	enum ShadowMode {
		SHADOWS_OFF,
		SHADOWS_ON,
	};

private:
	struct Chunk {
		RID multimesh;
		RID instance;
		int level = -1; // 0 near mesh, 1 far mesh.
		int count = 0;
		bool dirty = false;
		bool used = false; // Marked in each update to find the chunks that are no longer needed.
	};

	NodePath terrain_path;
	Ref<Mesh> mesh;
	Ref<Mesh> far_mesh;
	Ref<Material> material_override;
	float density = 0.5f; // Plants per square meter.
	float far_density_factor = 0.3f;
	int layer = -1;
	float min_layer_weight = 0.3f;
	float min_height = -100000.0f;
	float max_height = 100000.0f;
	float max_slope = 35.0f;
	float scale_min = 0.8f;
	float scale_max = 1.2f;
	bool random_yaw = true;
	float align_to_normal = 0.0f;
	float chunk_size = 32.0f;
	float near_distance = 60.0f;
	float draw_distance = 200.0f;
	float fade_margin = 10.0f;
	int seed = 0;
	int shadow_mode = SHADOWS_OFF;
	int max_chunks_per_frame = 2;

	bool wind_enabled = false;
	float wind_strength = 0.25f;
	float wind_speed = 1.5f;
	float wind_scale = 0.15f;
	float wind_height = 1.0f;
	Ref<Texture2D> albedo_texture;
	Color albedo_color = Color(1, 1, 1, 1);
	float alpha_scissor = 0.5f;

	// Runtime state.
	HashMap<Vector2i, Chunk> chunks;
	Ref<BBTerrainData> tracked_data;
	Ref<ShaderMaterial> wind_material;
	bool all_dirty = true;
	float change_timer = 0.0f;
	float update_timer = 0.0f;
	Vector3 terrain_origin;
	bool in_world = false;

	static Ref<Shader> wind_shader;
	static Ref<Shader> wind_shader_state;
	bool use_surface_state = true;
	ObjectID state_map_id;

	Ref<Shader> _get_wind_shader();
	void _update_state_map();
	void _node_added(Node *p_node);
	void _node_removed(Node *p_node);
	BBTerrain *_get_terrain() const;
	Ref<Material> _get_material() const;
	void _free_chunk(Chunk &r_chunk);
	void _free_chunks();
	void _data_changed();
	void _mark_all_dirty();
	void _build_chunk(BBTerrain *p_terrain, const Vector2i &p_cell, Chunk &r_chunk, int p_level);
	void _update_chunks();
	void _push_wind_parameters();
	void _apply_material();
	void _apply_geometry_settings();
	void _settings_changed();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup_static();

	void set_terrain_path(const NodePath &p_path);
	NodePath get_terrain_path() const { return terrain_path; }
	void set_mesh(const Ref<Mesh> &p_mesh);
	Ref<Mesh> get_mesh() const { return mesh; }
	void set_far_mesh(const Ref<Mesh> &p_mesh);
	Ref<Mesh> get_far_mesh() const { return far_mesh; }
	void set_material_override(const Ref<Material> &p_material);
	Ref<Material> get_material_override() const { return material_override; }
	void set_density(float p_density);
	float get_density() const { return density; }
	void set_far_density_factor(float p_factor);
	float get_far_density_factor() const { return far_density_factor; }
	void set_layer(int p_layer);
	int get_layer() const { return layer; }
	void set_min_layer_weight(float p_weight);
	float get_min_layer_weight() const { return min_layer_weight; }
	void set_min_height(float p_height);
	float get_min_height() const { return min_height; }
	void set_max_height(float p_height);
	float get_max_height() const { return max_height; }
	void set_max_slope(float p_degrees);
	float get_max_slope() const { return max_slope; }
	void set_scale_min(float p_scale);
	float get_scale_min() const { return scale_min; }
	void set_scale_max(float p_scale);
	float get_scale_max() const { return scale_max; }
	void set_random_yaw(bool p_enabled);
	bool is_random_yaw() const { return random_yaw; }
	void set_align_to_normal(float p_amount);
	float get_align_to_normal() const { return align_to_normal; }
	void set_chunk_size(float p_size);
	float get_chunk_size() const { return chunk_size; }
	void set_near_distance(float p_distance);
	float get_near_distance() const { return near_distance; }
	void set_draw_distance(float p_distance);
	float get_draw_distance() const { return draw_distance; }
	void set_fade_margin(float p_margin);
	float get_fade_margin() const { return fade_margin; }
	void set_seed(int p_seed);
	int get_seed() const { return seed; }
	void set_shadow_mode(int p_mode);
	int get_shadow_mode() const { return shadow_mode; }
	void set_max_chunks_per_frame(int p_count);
	int get_max_chunks_per_frame() const { return max_chunks_per_frame; }

	void set_use_surface_state(bool p_use);
	bool is_using_surface_state() const { return use_surface_state; }
	void set_wind_enabled(bool p_enabled);
	bool is_wind_enabled() const { return wind_enabled; }
	void set_wind_strength(float p_strength);
	float get_wind_strength() const { return wind_strength; }
	void set_wind_speed(float p_speed);
	float get_wind_speed() const { return wind_speed; }
	void set_wind_scale(float p_scale);
	float get_wind_scale() const { return wind_scale; }
	void set_wind_height(float p_height);
	float get_wind_height() const { return wind_height; }
	void set_albedo_texture(const Ref<Texture2D> &p_texture);
	Ref<Texture2D> get_albedo_texture() const { return albedo_texture; }
	void set_albedo_color(const Color &p_color);
	Color get_albedo_color() const { return albedo_color; }
	void set_alpha_scissor(float p_threshold);
	float get_alpha_scissor() const { return alpha_scissor; }

	int get_instance_count() const;
	int get_chunk_count() const { return chunks.size(); }
	void refresh();

	PackedStringArray get_configuration_warnings() const override;

	BBTerrainFoliage();
	~BBTerrainFoliage();
};

VARIANT_ENUM_CAST(BBTerrainFoliage::ShadowMode);
