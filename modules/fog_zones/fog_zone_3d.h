/**************************************************************************/
/*  fog_zone_3d.h                                                         */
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

#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

// Godot-Noa: a box or ellipsoid of fog that can be placed anywhere, in every renderer. The fog is ray-marched in
// a shader and blended over the scene; it ends at the scene depth, so floors, walls and objects stay in front of or
// inside it as they should. It does not need the volumetric fog of the Environment.
class FogZone3D : public Node3D {
	GDCLASS(FogZone3D, Node3D);

public:
	enum Shape {
		SHAPE_BOX,
		SHAPE_ELLIPSOID,
	};

	enum Preset {
		PRESET_CUSTOM,
		PRESET_MORNING_MIST,
		PRESET_DUSTY_ROOM,
		PRESET_FOREST_HAZE,
		PRESET_SWAMP,
		PRESET_MAX
	};

private:
	Shape shape = SHAPE_BOX;
	Preset preset = PRESET_CUSTOM;
	Vector3 size = Vector3(10, 4, 10);
	float density = 0.08f;
	Color color = Color(0.8f, 0.85f, 0.9f);
	float height_falloff = 0.0f;
	float edge_softness = 0.5f;
	float noise_amount = 0.4f;
	float noise_scale = 0.3f;
	float noise_speed = 0.05f;
	Vector3 wind = Vector3(1, 0, 0);
	Vector3 noise_origin; // Godot-Noa: total shift of the world by a FloatingOrigin (wrapped).
	float ambient = 0.6f;
	float sun_glow = 1.0f;
	float anisotropy = 0.5f;
	float max_opacity = 0.95f;
	int steps = 24;
	bool receive_light = true;
	bool receive_shadows = true;
	bool use_shadow_maps = true;
	float light_glow = 1.0f;
	int max_lamps = 3;
	int shadow_steps = 12;
	float shadow_distance = 30.0f;
	float shadow_thickness = 3.0f;

	struct State {
		bool visible = false;
		Shape shape = SHAPE_BOX;
		Vector3 size;
		Vector3 sun_direction; // Towards the sun, world space.
		Color sun_color; // Colour times energy; black without a sun.
		int lamp_count = 0;
		PackedVector4Array lamp_pos; // xyz position, w 1 / range.
		PackedVector4Array lamp_color;
		PackedVector4Array lamp_dir;
		PackedVector4Array lamp_extra;
		bool operator==(const State &p_other) const {
			return visible == p_other.visible && shape == p_other.shape && size == p_other.size && sun_direction == p_other.sun_direction && sun_color == p_other.sun_color && lamp_count == p_other.lamp_count && lamp_pos == p_other.lamp_pos && lamp_color == p_other.lamp_color && lamp_dir == p_other.lamp_dir && lamp_extra == p_other.lamp_extra;
		}
	};
	State applied;
	bool dirty = true;

	MeshInstance3D *mesh_instance = nullptr;
	Ref<ShaderMaterial> material;
	ObjectID sun_id;
	uint64_t sun_scan_frame = 0;
	Vector<ObjectID> lamp_ids;
	uint64_t lamp_scan_frame = 0;

	static Ref<Shader> box_shader;
	static Ref<Shader> sphere_shader;
	static Ref<Mesh> box_mesh;
	static Ref<Mesh> sphere_mesh;

	void _ensure_instance();
	void _push_parameters();
	DirectionalLight3D *_find_sun();
	void _find_lamps();
	State _compute_state();
	void _update(bool p_force);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup();

	void set_shape(Shape p_shape);
	Shape get_shape() const;
	// Sets the look of the zone to one of the ready-made ones. Preset 0 (custom) changes nothing.
	void set_preset(Preset p_preset);
	Preset get_preset() const;
	void set_size(const Vector3 &p_size);
	Vector3 get_size() const;
	void set_density(float p_density);
	float get_density() const;
	void set_color(const Color &p_color);
	Color get_color() const;
	void set_height_falloff(float p_falloff);
	float get_height_falloff() const;
	void set_edge_softness(float p_softness);
	float get_edge_softness() const;
	void set_noise_amount(float p_amount);
	float get_noise_amount() const;
	void set_noise_scale(float p_scale);
	float get_noise_scale() const;
	void set_noise_speed(float p_speed);
	float get_noise_speed() const;
	void apply_world_shift(const Vector3 &p_offset);

	void set_wind(const Vector3 &p_wind);
	Vector3 get_wind() const;
	void set_ambient(float p_ambient);
	float get_ambient() const;
	void set_sun_glow(float p_glow);
	float get_sun_glow() const;
	void set_anisotropy(float p_anisotropy);
	float get_anisotropy() const;
	void set_max_opacity(float p_opacity);
	float get_max_opacity() const;
	void set_steps(int p_steps);
	int get_steps() const;
	void set_receive_light(bool p_receive);
	bool get_receive_light() const;
	void set_receive_shadows(bool p_receive);
	bool get_receive_shadows() const;
	void set_use_shadow_maps(bool p_use);
	bool get_use_shadow_maps() const;
	void set_light_glow(float p_glow);
	float get_light_glow() const;
	void set_max_lamps(int p_max);
	int get_max_lamps() const;
	void set_shadow_steps(int p_steps);
	int get_shadow_steps() const;
	void set_shadow_distance(float p_distance);
	float get_shadow_distance() const;
	void set_shadow_thickness(float p_thickness);
	float get_shadow_thickness() const;

	FogZone3D();
};

VARIANT_ENUM_CAST(FogZone3D::Shape);
VARIANT_ENUM_CAST(FogZone3D::Preset);
