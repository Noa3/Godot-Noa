/**************************************************************************/
/*  test_particle_effects.h                                               */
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

#include "../particle_effect.h"
#include "../particle_effect_3d.h"

#include "scene/3d/gpu_particles_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/material.h"
#include "tests/test_macros.h"

#include "modules/modules_enabled.gen.h" // For visual_shader.

#ifdef MODULE_VISUAL_SHADER_ENABLED
#include "modules/visual_shader/visual_shader.h"
#endif

namespace TestParticleEffects {

#ifdef MODULE_VISUAL_SHADER_ENABLED

TEST_CASE("[SceneTree][ParticleEffects] Templates make shaders that compile") {
	const ParticleEffect::Template templates[] = { ParticleEffect::TEMPLATE_FIRE, ParticleEffect::TEMPLATE_SMOKE, ParticleEffect::TEMPLATE_SPARKS };
	for (ParticleEffect::Template t : templates) {
		Ref<ParticleEffect> effect = ParticleEffect::create_from_template(t);
		REQUIRE(effect->get_emitters().size() == 1);
		Ref<ParticleEffectEmitter> emitter = effect->get_emitters()[0];
		REQUIRE(emitter.is_valid());
		Ref<ShaderMaterial> material = emitter->get_process_material();
		REQUIRE(material.is_valid());
		Ref<VisualShader> shader = material->get_shader();
		REQUIRE(shader.is_valid());
		CHECK(shader->get_mode() == Shader::MODE_PARTICLES);
		const String code = shader->get_code();
		CHECK(code.contains("shader_type particles"));
		CHECK(code.contains("uniform float speed"));
		CHECK(code.contains("uniform vec4 start_color"));
		CHECK(code.contains("ACTIVE ="));
		CHECK(emitter->get_draw_mesh().is_valid());
	}
}

TEST_CASE("[SceneTree][ParticleEffects] Campfire bundles three emitters") {
	Ref<ParticleEffect> effect = ParticleEffect::create_from_template(ParticleEffect::TEMPLATE_CAMPFIRE);
	CHECK(effect->get_emitters().size() == 3);
	Ref<ParticleEffectEmitter> flames = effect->get_emitters()[0];
	Ref<ParticleEffectEmitter> smoke = effect->get_emitters()[1];
	CHECK(flames->get_emitter_name() == "Flames");
	CHECK(smoke->get_draw_order() == ParticleEffectEmitter::DRAW_ORDER_VIEW_DEPTH);
}

TEST_CASE("[SceneTree][ParticleEffects] Node makes one emitter per emitter of the effect and passes parameters") {
	Ref<ParticleEffect> effect = ParticleEffect::create_from_template(ParticleEffect::TEMPLATE_CAMPFIRE);
	ParticleEffect3D *node = memnew(ParticleEffect3D);
	node->set_effect(effect);
	SceneTree::get_singleton()->get_root()->add_child(node);

	CHECK(node->get_emitter_count() == 3);
	CHECK(node->is_playing());
	GPUParticles3D *flames = node->get_emitter_particles(0);
	REQUIRE(flames != nullptr);
	CHECK(flames->is_emitting());
	CHECK(flames->get_amount() == 80);

	// The parameter goes to the shaders that have it, on a copy that belongs to this node.
	Ref<ShaderMaterial> original = effect->get_emitters().size() > 0 ? Ref<ShaderMaterial>(Ref<ParticleEffectEmitter>(effect->get_emitters()[0])->get_process_material()) : Ref<ShaderMaterial>();
	node->set_parameter("speed", 3.0);
	Ref<ShaderMaterial> used = flames->get_process_material();
	REQUIRE(used.is_valid());
	CHECK(used != original);
	CHECK(double(used->get_shader_parameter("speed")) == doctest::Approx(3.0));
	CHECK(original->get_shader_parameter("speed").get_type() == Variant::NIL);

	node->stop();
	CHECK_FALSE(node->is_playing());
	CHECK_FALSE(flames->is_emitting());

	// Changing the effect rebuilds the emitters.
	effect->set_emitters(TypedArray<ParticleEffectEmitter>());
	SceneTree::get_singleton()->process(0.0);
	CHECK(node->get_emitter_count() == 0);

	memdelete(node);
}

#endif // MODULE_VISUAL_SHADER_ENABLED

TEST_CASE("[SceneTree][ParticleEffects] Emitter limits") {
	Ref<ParticleEffectEmitter> emitter;
	emitter.instantiate();
	ERR_PRINT_OFF;
	emitter->set_amount(0);
	emitter->set_lifetime(0.0);
	ERR_PRINT_ON;
	CHECK(emitter->get_amount() >= 1);
	CHECK(emitter->get_lifetime() > 0.0);
	emitter->set_explosiveness(3.0);
	CHECK(emitter->get_explosiveness() == doctest::Approx(1.0));
}

} // namespace TestParticleEffects
