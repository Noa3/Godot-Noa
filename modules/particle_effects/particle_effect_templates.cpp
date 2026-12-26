/**************************************************************************/
/*  particle_effect_templates.cpp                                         */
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

#include "particle_effect_templates.h"

#include "modules/modules_enabled.gen.h" // For visual_shader.

#ifdef MODULE_VISUAL_SHADER_ENABLED

#include "core/io/image.h"
#include "core/math/math_funcs.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/particle_process_material.h"

#include "modules/visual_shader/visual_shader.h"
#include "modules/visual_shader/vs_nodes/visual_shader_nodes.h"
#include "modules/visual_shader/vs_nodes/visual_shader_particle_force_nodes.h"
#include "modules/visual_shader/vs_nodes/visual_shader_particle_nodes.h"

namespace ParticleEffectTemplates {

// Sprites

static float _hash2(int p_x, int p_y, int p_seed) {
	uint32_t h = uint32_t(p_x) * 374761393u + uint32_t(p_y) * 668265263u + uint32_t(p_seed) * 2147483647u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return float(h & 0xFFFFFF) / float(0xFFFFFF);
}

static float _value_noise(float p_x, float p_y, int p_seed) {
	int xi = Math::floor(p_x);
	int yi = Math::floor(p_y);
	float fx = p_x - xi;
	float fy = p_y - yi;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	float a = Math::lerp(_hash2(xi, yi, p_seed), _hash2(xi + 1, yi, p_seed), fx);
	float b = Math::lerp(_hash2(xi, yi + 1, p_seed), _hash2(xi + 1, yi + 1, p_seed), fx);
	return Math::lerp(a, b, fy);
}

static float _fbm(float p_x, float p_y, int p_seed) {
	float sum = 0.0f;
	float amplitude = 0.5f;
	float frequency = 1.0f;
	for (int i = 0; i < 4; i++) {
		sum += _value_noise(p_x * frequency, p_y * frequency, p_seed + i) * amplitude;
		amplitude *= 0.5f;
		frequency *= 2.0f;
	}
	return sum;
}

enum SpriteKind {
	SPRITE_FLAME,
	SPRITE_SMOKE,
	SPRITE_SPARK,
};

// White sprite with the shape in the alpha channel; the particle colour tints it.
static Ref<ImageTexture> _make_sprite(SpriteKind p_kind, int p_size) {
	Ref<Image> image = Image::create_empty(p_size, p_size, false, Image::FORMAT_RGBA8);
	for (int y = 0; y < p_size; y++) {
		for (int x = 0; x < p_size; x++) {
			float u = (x + 0.5f) / p_size;
			float v = (y + 0.5f) / p_size;
			float r = Vector2(u - 0.5f, v - 0.5f).length() * 2.0f; // 0 in the middle, 1 at the edge.
			float alpha = 0.0f;
			switch (p_kind) {
				case SPRITE_FLAME: {
					float n = _fbm(u * 6.0f, v * 6.0f, 11);
					alpha = Math::pow(CLAMP(1.0f - r * (0.75f + 0.6f * n), 0.0f, 1.0f), 1.5f);
				} break;
				case SPRITE_SMOKE: {
					float n = _fbm(u * 4.0f, v * 4.0f, 23);
					float cloud = CLAMP((1.0f - r) * 1.7f + (n - 0.5f) * 1.0f, 0.0f, 1.0f);
					alpha = Math::smoothstep(0.0f, 1.0f, cloud) * CLAMP((1.0f - r) * 4.0f, 0.0f, 1.0f);
				} break;
				case SPRITE_SPARK: {
					alpha = Math::pow(CLAMP(1.0f - r, 0.0f, 1.0f), 2.5f);
				} break;
			}
			image->set_pixel(x, y, Color(1, 1, 1, alpha));
		}
	}
	return ImageTexture::create_from_image(image);
}

static Ref<QuadMesh> _make_quad(const Ref<Texture2D> &p_texture, bool p_additive) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	material->set_blend_mode(p_additive ? BaseMaterial3D::BLEND_MODE_ADD : BaseMaterial3D::BLEND_MODE_MIX);
	material->set_billboard_mode(BaseMaterial3D::BILLBOARD_PARTICLES);
	material->set_flag(BaseMaterial3D::FLAG_BILLBOARD_KEEP_SCALE, true); // The size comes from the particle shader.
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, p_texture);

	Ref<QuadMesh> mesh;
	mesh.instantiate();
	mesh->set_size(Size2(1, 1));
	mesh->set_material(material);
	return mesh;
}

// Graph

struct GraphBuilder {
	Ref<VisualShader> shader;

	template <typename T>
	int add(VisualShader::Type p_type, const Ref<T> &p_node, const Vector2 &p_position) {
		int id = shader->get_valid_node_id(p_type);
		shader->add_node(p_type, p_node, p_position, id);
		return id;
	}

	void link(VisualShader::Type p_type, int p_from, int p_from_port, int p_to, int p_to_port) {
		Error err = shader->connect_nodes(p_type, p_from, p_from_port, p_to, p_to_port);
		ERR_FAIL_COND_MSG(err != OK, vformat("Particle template: could not connect node %d port %d to node %d port %d (%d).", p_from, p_from_port, p_to, p_to_port, err));
	}

	int float_parameter(VisualShader::Type p_type, const String &p_name, float p_default, float p_min, float p_max, const Vector2 &p_position) {
		Ref<VisualShaderNodeFloatParameter> node;
		node.instantiate();
		node->set_parameter_name(p_name);
		node->set_hint(VisualShaderNodeFloatParameter::HINT_RANGE);
		node->set_min(p_min);
		node->set_max(p_max);
		node->set_default_value_enabled(true);
		node->set_default_value(p_default);
		return add(p_type, node, p_position);
	}

	int color_parameter(VisualShader::Type p_type, const String &p_name, const Color &p_default, const Vector2 &p_position) {
		Ref<VisualShaderNodeColorParameter> node;
		node.instantiate();
		node->set_parameter_name(p_name);
		node->set_default_value_enabled(true);
		node->set_default_value(p_default);
		return add(p_type, node, p_position);
	}

	int vec3_parameter(VisualShader::Type p_type, const String &p_name, const Vector3 &p_default, const Vector2 &p_position) {
		Ref<VisualShaderNodeVec3Parameter> node;
		node.instantiate();
		node->set_parameter_name(p_name);
		node->set_default_value_enabled(true);
		node->set_default_value(p_default);
		return add(p_type, node, p_position);
	}

	int input(VisualShader::Type p_type, const String &p_name, const Vector2 &p_position) {
		Ref<VisualShaderNodeInput> node;
		node.instantiate();
		node->set_input_name(p_name);
		return add(p_type, node, p_position);
	}

	int vector_op(VisualShader::Type p_type, VisualShaderNodeVectorOp::Operator p_op, const Vector2 &p_position) {
		Ref<VisualShaderNodeVectorOp> node;
		node.instantiate();
		node->set_operator(p_op);
		return add(p_type, node, p_position);
	}
};

// What differs between the effects. Names of the exposed parameters are the same for all of them.
struct Spec {
	// Start function.
	float radius = 0.2f;
	Vector3 flatten = Vector3(1, 1, 1); // Scales the emitter shape.
	float spread = 15.0f; // Degrees.
	float speed_min = 1.0f;
	float speed_max = 1.0f;
	// Process function.
	float turbulence = 1.0f;
	float turbulence_scale = 1.0f;
	float turbulence_speed = 0.5f;
	float drag = 0.5f;
	Vector3 force;
	Color start_color = Color(1, 1, 1);
	Color end_color = Color(1, 1, 1);
	float start_size = 1.0f;
	float end_size = 1.0f;
	float fade_in = 0.1f;
	float fade_out = 0.5f;
	float opacity = 1.0f;
};

static Ref<VisualShader> _make_shader(const Spec &p_spec) {
	GraphBuilder g;
	g.shader.instantiate();
	g.shader->set_mode(Shader::MODE_PARTICLES);

	// Start: where particles are born and how fast they go.
	{
		const VisualShader::Type T = VisualShader::TYPE_START;
		Ref<VisualShaderNodeParticleSphereEmitter> emitter;
		emitter.instantiate();
		emitter->set_input_port_default_value(0, p_spec.radius);
		emitter->set_input_port_default_value(1, 0.0f);
		int emitter_id = g.add(T, emitter, Vector2(-900, -200));

		int shape = g.vector_op(T, VisualShaderNodeVectorOp::OP_MUL, Vector2(-620, -200));
		Ref<VisualShaderNodeVectorOp> shape_node = g.shader->get_node(T, shape);
		shape_node->set_input_port_default_value(1, p_spec.flatten);
		g.link(T, emitter_id, 0, shape, 0);
		g.link(T, shape, 0, 0, 4); // position

		Ref<VisualShaderNodeParticleConeVelocity> cone;
		cone.instantiate();
		cone->set_input_port_default_value(0, Vector3(0, 1, 0));
		cone->set_input_port_default_value(1, p_spec.spread);
		int cone_id = g.add(T, cone, Vector2(-900, 0));

		Ref<VisualShaderNodeParticleRandomness> random;
		random.instantiate();
		random->set_input_port_default_value(1, p_spec.speed_min);
		random->set_input_port_default_value(2, p_spec.speed_max);
		int random_id = g.add(T, random, Vector2(-900, 220));

		int speed = g.float_parameter(T, "speed", 1.0f, 0.0f, 20.0f, Vector2(-900, 420));

		int mul1 = g.vector_op(T, VisualShaderNodeVectorOp::OP_MUL, Vector2(-600, 40));
		int mul2 = g.vector_op(T, VisualShaderNodeVectorOp::OP_MUL, Vector2(-340, 120));
		g.link(T, cone_id, 0, mul1, 0);
		g.link(T, random_id, 0, mul1, 1);
		g.link(T, mul1, 0, mul2, 0);
		g.link(T, speed, 0, mul2, 1);
		g.link(T, mul2, 0, 0, 1); // velocity
	}

	// Process: age, forces, and colour, opacity and size over life.
	{
		const VisualShader::Type T = VisualShader::TYPE_PROCESS;
		int velocity = g.input(T, "velocity", Vector2(-1000, 300));
		int delta = g.input(T, "delta", Vector2(-1000, 400));

		Ref<VisualShaderNodeParticleAge> age;
		age.instantiate();
		int age_id = g.add(T, age, Vector2(-1000, -300));

		Ref<VisualShaderNodeParticleOverLife> over;
		over.instantiate();
		over->set_input_port_default_value(3, p_spec.start_size);
		over->set_input_port_default_value(4, p_spec.end_size);
		over->set_input_port_default_value(5, p_spec.fade_in);
		over->set_input_port_default_value(6, p_spec.fade_out);
		int over_id = g.add(T, over, Vector2(-620, -300));
		int start_color = g.color_parameter(T, "start_color", p_spec.start_color, Vector2(-1000, -200));
		int end_color = g.color_parameter(T, "end_color", p_spec.end_color, Vector2(-1000, -80));
		int opacity = g.float_parameter(T, "opacity", p_spec.opacity, 0.0f, 1.0f, Vector2(-1000, 40));
		g.link(T, age_id, 0, over_id, 0);
		g.link(T, start_color, 0, over_id, 1);
		g.link(T, end_color, 0, over_id, 2);
		g.link(T, opacity, 0, over_id, 7);

		Ref<VisualShaderNodeParticleTurbulence> turbulence;
		turbulence.instantiate();
		turbulence->set_input_port_default_value(1, p_spec.turbulence_scale);
		turbulence->set_input_port_default_value(2, p_spec.turbulence_speed);
		int turbulence_id = g.add(T, turbulence, Vector2(-700, 220));
		int turbulence_param = g.float_parameter(T, "turbulence", p_spec.turbulence, 0.0f, 10.0f, Vector2(-1000, 520));
		g.link(T, turbulence_param, 0, turbulence_id, 0);

		Ref<VisualShaderNodeParticleDrag> drag;
		drag.instantiate();
		drag->set_input_port_default_value(0, p_spec.drag);
		int drag_id = g.add(T, drag, Vector2(-700, 420));
		int force = g.vec3_parameter(T, "force", p_spec.force, Vector2(-700, 540));

		int sum1 = g.vector_op(T, VisualShaderNodeVectorOp::OP_ADD, Vector2(-420, 280));
		int sum2 = g.vector_op(T, VisualShaderNodeVectorOp::OP_ADD, Vector2(-240, 360));
		int scaled = g.vector_op(T, VisualShaderNodeVectorOp::OP_MUL, Vector2(-60, 360));
		int new_velocity = g.vector_op(T, VisualShaderNodeVectorOp::OP_ADD, Vector2(120, 300));
		g.link(T, turbulence_id, 0, sum1, 0);
		g.link(T, drag_id, 0, sum1, 1);
		g.link(T, sum1, 0, sum2, 0);
		g.link(T, force, 0, sum2, 1);
		g.link(T, sum2, 0, scaled, 0);
		g.link(T, delta, 0, scaled, 1);
		g.link(T, velocity, 0, new_velocity, 0);
		g.link(T, scaled, 0, new_velocity, 1);

		g.link(T, age_id, 1, 0, 0); // active: the particle ends with its life
		g.link(T, new_velocity, 0, 0, 1); // velocity
		g.link(T, over_id, 0, 0, 2); // color
		g.link(T, over_id, 1, 0, 3); // alpha
		g.link(T, over_id, 2, 0, 4); // scale
	}

	return g.shader;
}

static Ref<ParticleEffectEmitter> _make_emitter(const String &p_name, const Spec &p_spec, const Ref<Mesh> &p_mesh) {
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(_make_shader(p_spec));

	Ref<ParticleEffectEmitter> emitter;
	emitter.instantiate();
	emitter->set_emitter_name(p_name);
	emitter->set_process_material(material);
	emitter->set_draw_mesh(p_mesh);
	return emitter;
}

static Ref<ParticleEffectEmitter> _make_flames() {
	Spec spec;
	spec.radius = 0.18f;
	spec.flatten = Vector3(1, 0.3f, 1);
	spec.spread = 12.0f;
	spec.speed_min = 1.4f;
	spec.speed_max = 2.2f;
	spec.turbulence = 0.45f;
	spec.turbulence_scale = 2.0f;
	spec.turbulence_speed = 0.8f;
	spec.drag = 0.6f;
	spec.force = Vector3(0, 2.5f, 0);
	spec.start_color = Color(1.0f, 0.7f, 0.2f);
	spec.end_color = Color(0.9f, 0.15f, 0.02f);
	spec.start_size = 0.8f;
	spec.end_size = 0.3f;
	spec.fade_in = 0.08f;
	spec.fade_out = 0.45f;
	spec.opacity = 0.9f;

	Ref<ParticleEffectEmitter> emitter = _make_emitter("Flames", spec, _make_quad(_make_sprite(SPRITE_FLAME, 64), true));
	emitter->set_amount(80);
	emitter->set_lifetime(1.2);
	emitter->set_position(Vector3(0, 0.05f, 0));
	emitter->set_visibility_aabb(AABB(Vector3(-3, -1, -3), Vector3(6, 8, 6)));
	return emitter;
}

static Ref<ParticleEffectEmitter> _make_smoke() {
	Spec spec;
	spec.radius = 0.2f;
	spec.flatten = Vector3(1, 0.2f, 1);
	spec.spread = 15.0f;
	spec.speed_min = 0.4f;
	spec.speed_max = 0.8f;
	spec.turbulence = 1.0f;
	spec.turbulence_scale = 0.8f;
	spec.turbulence_speed = 0.4f;
	spec.drag = 0.5f;
	spec.force = Vector3(0, 0.7f, 0);
	spec.start_color = Color(0.35f, 0.35f, 0.35f);
	spec.end_color = Color(0.6f, 0.6f, 0.62f);
	spec.start_size = 0.6f;
	spec.end_size = 1.8f;
	spec.fade_in = 0.2f;
	spec.fade_out = 0.7f;
	spec.opacity = 0.28f;

	Ref<ParticleEffectEmitter> emitter = _make_emitter("Smoke", spec, _make_quad(_make_sprite(SPRITE_SMOKE, 128), false));
	emitter->set_amount(40);
	emitter->set_lifetime(4.5);
	emitter->set_draw_order(ParticleEffectEmitter::DRAW_ORDER_VIEW_DEPTH);
	emitter->set_position(Vector3(0, 0.6f, 0));
	emitter->set_visibility_aabb(AABB(Vector3(-6, -1, -6), Vector3(12, 14, 12)));
	return emitter;
}

static Ref<ParticleEffectEmitter> _make_sparks(int p_amount) {
	Spec spec;
	spec.radius = 0.1f;
	spec.flatten = Vector3(1, 0.5f, 1);
	spec.spread = 55.0f;
	spec.speed_min = 2.5f;
	spec.speed_max = 6.0f;
	spec.turbulence = 0.6f;
	spec.turbulence_scale = 2.0f;
	spec.turbulence_speed = 1.0f;
	spec.drag = 0.25f;
	spec.force = Vector3(0, -9.8f, 0);
	spec.start_color = Color(1.0f, 0.8f, 0.35f);
	spec.end_color = Color(0.9f, 0.25f, 0.05f);
	spec.start_size = 0.16f;
	spec.end_size = 0.06f;
	spec.fade_in = 0.0f;
	spec.fade_out = 0.35f;
	spec.opacity = 1.0f;

	Ref<ParticleEffectEmitter> emitter = _make_emitter("Sparks", spec, _make_quad(_make_sprite(SPRITE_SPARK, 32), true));
	emitter->set_amount(p_amount);
	emitter->set_lifetime(1.1);
	emitter->set_position(Vector3(0, 0.1f, 0));
	emitter->set_visibility_aabb(AABB(Vector3(-5, -3, -5), Vector3(10, 10, 10)));
	return emitter;
}

TypedArray<ParticleEffectEmitter> create_emitters(ParticleEffect::Template p_template) {
	TypedArray<ParticleEffectEmitter> result;
	switch (p_template) {
		case ParticleEffect::TEMPLATE_FIRE: {
			result.push_back(_make_flames());
		} break;
		case ParticleEffect::TEMPLATE_SMOKE: {
			result.push_back(_make_smoke());
		} break;
		case ParticleEffect::TEMPLATE_SPARKS: {
			result.push_back(_make_sparks(60));
		} break;
		case ParticleEffect::TEMPLATE_CAMPFIRE: {
			result.push_back(_make_flames());
			result.push_back(_make_smoke());
			result.push_back(_make_sparks(24));
		} break;
		default: {
		} break;
	}
	return result;
}

} // namespace ParticleEffectTemplates

#else // MODULE_VISUAL_SHADER_ENABLED

namespace ParticleEffectTemplates {

TypedArray<ParticleEffectEmitter> create_emitters(ParticleEffect::Template p_template) {
	return TypedArray<ParticleEffectEmitter>();
}

} // namespace ParticleEffectTemplates

#endif // MODULE_VISUAL_SHADER_ENABLED
