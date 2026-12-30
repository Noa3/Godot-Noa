/**************************************************************************/
/*  light_beam_3d.h                                                       */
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

#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

// Godot-Noa: a visible beam of light for a SpotLight3D (cone) or an OmniLight3D (glow ball). The beam is a
// volume that is ray-marched in the shader, so it looks right from the inside, from the side and from the
// front, and it is cut off where the scene is in the way. It does not know the shadow map of the light.
class LightBeam3D : public Node3D {
	GDCLASS(LightBeam3D, Node3D);

public:
	enum Shape {
		SHAPE_AUTO,
		SHAPE_CONE,
		SHAPE_SPHERE,
	};

private:
	Shape shape = SHAPE_AUTO;
	bool follow_light = true;
	Color color = Color(1, 1, 1);
	float strength = 1.0f;
	float range = 0.0f;
	float angle = 0.0f;
	float edge_softness = 0.6f;
	float falloff = 1.5f;
	float core_size = 0.3f;
	float dust = 0.3f;
	float dust_scale = 1.5f;
	float dust_speed = 0.1f;
	float anisotropy = 0.3f;
	float near_fade = 1.0f;
	int steps = 20;
	bool receive_shadows = true;

	// What the beam looks like right now. Compared every frame so the material only changes when something did.
	struct State {
		bool visible = false;
		bool cone = true;
		float length = 1.0f; // Cone length or sphere radius, in meters.
		float half_angle = 0.5f; // Cone half angle in radians.
		Color color;
		bool operator==(const State &p_other) const {
			return visible == p_other.visible && cone == p_other.cone && length == p_other.length && half_angle == p_other.half_angle && color == p_other.color;
		}
	};
	State applied;
	bool dirty = true;

	MeshInstance3D *mesh_instance = nullptr;
	Ref<ShaderMaterial> material;

	static Ref<Shader> cone_shader;
	static Ref<Shader> sphere_shader;
	static Ref<ArrayMesh> cone_mesh;
	static Ref<Mesh> sphere_mesh;

	void _ensure_instance();
	void _push_parameters();
	State _compute_state() const;
	void _update(bool p_force);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup();

	void set_shape(Shape p_shape);
	Shape get_shape() const;
	void set_follow_light(bool p_follow);
	bool get_follow_light() const;
	void set_color(const Color &p_color);
	Color get_color() const;
	void set_strength(float p_strength);
	float get_strength() const;
	void set_range(float p_range);
	float get_range() const;
	void set_angle(float p_angle);
	float get_angle() const;
	void set_edge_softness(float p_softness);
	float get_edge_softness() const;
	void set_falloff(float p_falloff);
	float get_falloff() const;
	void set_core_size(float p_size);
	float get_core_size() const;
	void set_dust(float p_dust);
	float get_dust() const;
	void set_dust_scale(float p_scale);
	float get_dust_scale() const;
	void set_dust_speed(float p_speed);
	float get_dust_speed() const;
	void set_anisotropy(float p_anisotropy);
	float get_anisotropy() const;
	void set_near_fade(float p_distance);
	float get_near_fade() const;
	void set_receive_shadows(bool p_receive);
	bool get_receive_shadows() const;
	void set_steps(int p_steps);
	int get_steps() const;

	LightBeam3D();
};

VARIANT_ENUM_CAST(LightBeam3D::Shape);
