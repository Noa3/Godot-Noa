/**************************************************************************/
/*  surface_layer_material.h                                              */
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

#include "core/os/mutex.h"
#include "core/templates/hash_map.h"
#include "scene/resources/material.h"
#include "scene/resources/texture.h"

// Godot-Noa: a layer (moss, dirt, snow, rust, ...) that is blended over a surface by direction, height and noise.
// It is meant for GeometryInstance3D.material_overlay, so the material of the mesh below stays as it is.
class SurfaceLayerMaterial : public Material {
	GDCLASS(SurfaceLayerMaterial, Material);

public:
	enum HeightMode {
		HEIGHT_OFF,
		HEIGHT_BELOW,
		HEIGHT_ABOVE,
	};

private:
	static Mutex shader_mutex;
	static RID shader_cache;
	static HashMap<StringName, RID> origin_shaders;
	static void _update_shader();
	static RID _shader_for(const StringName &p_origin_parameter);

	Color albedo = Color(1, 1, 1);
	Ref<Texture2D> albedo_texture;
	Ref<Texture2D> normal_texture;
	float normal_strength = 1.0f;
	Ref<Texture2D> orm_texture;
	float roughness = 1.0f;
	float metallic = 0.0f;
	float ao_strength = 1.0f;
	float uv_scale = 0.5f;
	bool world_space = false;
	StringName world_origin_parameter;
	float triplanar_sharpness = 4.0f;
	Vector3 direction = Vector3(0, 1, 0);
	float coverage = 0.5f;
	float sharpness = 4.0f;
	float noise_scale = 0.6f;
	float noise_strength = 0.6f;
	float height_blend = 0.3f;
	int height_mode = 0;
	float height_base = 0.0f;
	float height_range = 1.0f;
	bool use_vertex_color = false;
	float opacity = 1.0f;

	mutable bool shader_set = false;

	void _push_uniforms();
	void _set_param(const StringName &p_name, const Variant &p_value);
	void _texture_changed();
	void _set_texture(Ref<Texture2D> &r_slot, const Ref<Texture2D> &p_texture);

protected:
	static void _bind_methods();

public:
	// Name of the global shader parameter (vec3) that holds the zero point of a FloatingOrigin (its shader_parameter).
	// Empty: world positions in the shader are used as they are. The parameter must exist in the project's shader globals.
	void set_world_origin_parameter(const StringName &p_name);
	StringName get_world_origin_parameter() const { return world_origin_parameter; }
	void set_albedo(const Color &p_value);
	Color get_albedo() const { return albedo; }
	void set_albedo_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_albedo_texture() const { return albedo_texture; }
	void set_normal_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_normal_texture() const { return normal_texture; }
	void set_normal_strength(float p_value);
	float get_normal_strength() const { return normal_strength; }
	void set_orm_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_orm_texture() const { return orm_texture; }
	void set_roughness(float p_value);
	float get_roughness() const { return roughness; }
	void set_metallic(float p_value);
	float get_metallic() const { return metallic; }
	void set_ao_strength(float p_value);
	float get_ao_strength() const { return ao_strength; }
	void set_uv_scale(float p_value);
	float get_uv_scale() const { return uv_scale; }
	void set_world_space(bool p_value);
	bool get_world_space() const { return world_space; }
	void set_triplanar_sharpness(float p_value);
	float get_triplanar_sharpness() const { return triplanar_sharpness; }
	void set_direction(const Vector3 &p_value);
	Vector3 get_direction() const { return direction; }
	void set_coverage(float p_value);
	float get_coverage() const { return coverage; }
	void set_sharpness(float p_value);
	float get_sharpness() const { return sharpness; }
	void set_noise_scale(float p_value);
	float get_noise_scale() const { return noise_scale; }
	void set_noise_strength(float p_value);
	float get_noise_strength() const { return noise_strength; }
	void set_height_blend(float p_value);
	float get_height_blend() const { return height_blend; }
	void set_height_mode(int p_value);
	int get_height_mode() const { return height_mode; }
	void set_height_base(float p_value);
	float get_height_base() const { return height_base; }
	void set_height_range(float p_value);
	float get_height_range() const { return height_range; }
	void set_use_vertex_color(bool p_value);
	bool get_use_vertex_color() const { return use_vertex_color; }
	void set_opacity(float p_value);
	float get_opacity() const { return opacity; }

	virtual Shader::Mode get_shader_mode() const override;
	virtual RID get_shader_rid() const override;
	virtual RID get_rid() const override;

	static void cleanup_shader();

	SurfaceLayerMaterial();
	~SurfaceLayerMaterial();
};

VARIANT_ENUM_CAST(SurfaceLayerMaterial::HeightMode);
