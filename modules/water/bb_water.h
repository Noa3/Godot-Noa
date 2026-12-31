/**************************************************************************/
/*  bb_water.h                                                            */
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

#include "core/math/vector2.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/material.h"
#include "scene/resources/shader.h"

// Godot-Noa: a body of water. A grid mesh moved by Gerstner waves in the vertex shader, shaded with depth based color,
// refraction, shore and crest foam and sky reflections, plus a fog effect when the camera is under the surface.
// The same wave numbers are used on the CPU, so get_height_at() matches what is drawn (boats, floating objects).
class BBWater : public Node3D {
	GDCLASS(BBWater, Node3D);

public:
	static constexpr int WAVE_COUNT = 4;

private:
	Vector2 size = Vector2(200, 200);
	int subdivisions = 128;
	bool follow_camera = false;

	Color shallow_color = Color(0.1f, 0.5f, 0.55f);
	Color deep_color = Color(0.0f, 0.12f, 0.22f);
	float depth_fade = 4.0f;
	float clarity = 2.5f;
	float refraction_strength = 0.06f;
	float roughness = 0.04f;

	float wave_amplitude = 0.35f;
	float wave_length = 14.0f;
	float wave_speed = 1.0f;
	float wave_steepness = 0.6f;
	float wave_direction = 0.0f;
	int wave_count = 4;
	float wave_spread = 1.0f;
	float detail_strength = 0.15f;
	float detail_scale = 2.0f;

	Color foam_color = Color(0.95f, 0.97f, 1.0f);
	float foam_distance = 0.6f;
	float foam_crest = 0.35f;

	bool underwater_effect = true;
	float underwater_density = 0.12f;

	// Wave numbers shared by the shader and get_height_at().
	Vector4 waves[WAVE_COUNT]; // Direction x, direction z, wave number k, amplitude.
	Vector2 wave_extra[WAVE_COUNT]; // Angular speed, steepness factor.
	float wave_time = 0.0f;

	RID instance;
	RID overlay_instance;
	Ref<PlaneMesh> plane;
	Ref<QuadMesh> overlay_quad;
	Ref<ShaderMaterial> material;
	Ref<ShaderMaterial> overlay_material;
	Vector2 last_center;
	bool mesh_dirty = true;
	bool underwater_now = false;

	static Ref<Shader> shader;
	static Ref<Shader> overlay_shader;

	void _create_instances();
	void _free_instances();
	void _update_waves();
	void _push_parameters();
	void _update_mesh();
	void _update_transform(const Vector3 &p_focus);
	Vector3 _get_focus_position() const;
	void _update_visibility();
	Vector3 _displacement(const Vector2 &p_world_xz) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup_static();

	void set_size(const Vector2 &p_size);
	Vector2 get_size() const { return size; }
	void set_subdivisions(int p_subdivisions);
	int get_subdivisions() const { return subdivisions; }
	void set_follow_camera(bool p_enabled);
	bool is_following_camera() const { return follow_camera; }
	void set_shallow_color(const Color &p_color);
	Color get_shallow_color() const { return shallow_color; }
	void set_deep_color(const Color &p_color);
	Color get_deep_color() const { return deep_color; }
	void set_depth_fade(float p_depth);
	float get_depth_fade() const { return depth_fade; }
	void set_clarity(float p_clarity);
	float get_clarity() const { return clarity; }
	void set_refraction_strength(float p_strength);
	float get_refraction_strength() const { return refraction_strength; }
	void set_roughness(float p_roughness);
	float get_roughness() const { return roughness; }
	void set_wave_amplitude(float p_amplitude);
	float get_wave_amplitude() const { return wave_amplitude; }
	void set_wave_length(float p_length);
	float get_wave_length() const { return wave_length; }
	void set_wave_speed(float p_speed);
	float get_wave_speed() const { return wave_speed; }
	void set_wave_steepness(float p_steepness);
	float get_wave_steepness() const { return wave_steepness; }
	void set_wave_direction(float p_degrees);
	float get_wave_direction() const { return wave_direction; }
	void set_wave_count(int p_count);
	int get_wave_count() const { return wave_count; }
	void set_wave_spread(float p_spread);
	float get_wave_spread() const { return wave_spread; }
	void set_detail_strength(float p_strength);
	float get_detail_strength() const { return detail_strength; }
	void set_detail_scale(float p_scale);
	float get_detail_scale() const { return detail_scale; }
	void set_foam_color(const Color &p_color);
	Color get_foam_color() const { return foam_color; }
	void set_foam_distance(float p_distance);
	float get_foam_distance() const { return foam_distance; }
	void set_foam_crest(float p_amount);
	float get_foam_crest() const { return foam_crest; }
	void set_underwater_effect(bool p_enabled);
	bool has_underwater_effect() const { return underwater_effect; }
	void set_underwater_density(float p_density);
	float get_underwater_density() const { return underwater_density; }

	void set_wave_time(float p_time);
	float get_wave_time() const { return wave_time; }

	// World y of the surface above the given position, NAN outside of the water.
	float get_height_at(const Vector3 &p_world_position) const;
	bool is_point_underwater(const Vector3 &p_world_position) const;
	bool is_camera_underwater() const { return underwater_now; }

	PackedStringArray get_configuration_warnings() const override;

	BBWater();
	~BBWater();
};
