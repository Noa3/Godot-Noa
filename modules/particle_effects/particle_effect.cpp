/**************************************************************************/
/*  particle_effect.cpp                                                   */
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

#include "particle_effect.h"

#include "particle_effect_templates.h"

#include "modules/modules_enabled.gen.h" // For visual_shader.

// ParticleEffectEmitter

void ParticleEffectEmitter::set_emitter_name(const String &p_name) {
	emitter_name = p_name;
	emit_changed();
}

void ParticleEffectEmitter::set_process_material(const Ref<Material> &p_material) {
	process_material = p_material;
	emit_changed();
}

void ParticleEffectEmitter::set_draw_mesh(const Ref<Mesh> &p_mesh) {
	draw_mesh = p_mesh;
	emit_changed();
}

void ParticleEffectEmitter::set_amount(int p_amount) {
	ERR_FAIL_COND_MSG(p_amount < 1, "Amount of particles must be at least 1.");
	amount = p_amount;
	emit_changed();
}

void ParticleEffectEmitter::set_lifetime(double p_lifetime) {
	ERR_FAIL_COND_MSG(p_lifetime <= 0.0, "Lifetime must be greater than 0.");
	lifetime = p_lifetime;
	emit_changed();
}

void ParticleEffectEmitter::set_one_shot(bool p_one_shot) {
	one_shot = p_one_shot;
	emit_changed();
}

void ParticleEffectEmitter::set_explosiveness(double p_ratio) {
	explosiveness = CLAMP(p_ratio, 0.0, 1.0);
	emit_changed();
}

void ParticleEffectEmitter::set_pre_process_time(double p_time) {
	pre_process_time = MAX(p_time, 0.0);
	emit_changed();
}

void ParticleEffectEmitter::set_local_coords(bool p_enable) {
	local_coords = p_enable;
	emit_changed();
}

void ParticleEffectEmitter::set_draw_order(DrawOrder p_order) {
	draw_order = p_order;
	emit_changed();
}

void ParticleEffectEmitter::set_position(const Vector3 &p_position) {
	position = p_position;
	emit_changed();
}

void ParticleEffectEmitter::set_visibility_aabb(const AABB &p_aabb) {
	visibility_aabb = p_aabb;
	emit_changed();
}

void ParticleEffectEmitter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_emitter_name", "name"), &ParticleEffectEmitter::set_emitter_name);
	ClassDB::bind_method(D_METHOD("get_emitter_name"), &ParticleEffectEmitter::get_emitter_name);
	ClassDB::bind_method(D_METHOD("set_process_material", "material"), &ParticleEffectEmitter::set_process_material);
	ClassDB::bind_method(D_METHOD("get_process_material"), &ParticleEffectEmitter::get_process_material);
	ClassDB::bind_method(D_METHOD("set_draw_mesh", "mesh"), &ParticleEffectEmitter::set_draw_mesh);
	ClassDB::bind_method(D_METHOD("get_draw_mesh"), &ParticleEffectEmitter::get_draw_mesh);
	ClassDB::bind_method(D_METHOD("set_amount", "amount"), &ParticleEffectEmitter::set_amount);
	ClassDB::bind_method(D_METHOD("get_amount"), &ParticleEffectEmitter::get_amount);
	ClassDB::bind_method(D_METHOD("set_lifetime", "seconds"), &ParticleEffectEmitter::set_lifetime);
	ClassDB::bind_method(D_METHOD("get_lifetime"), &ParticleEffectEmitter::get_lifetime);
	ClassDB::bind_method(D_METHOD("set_one_shot", "enable"), &ParticleEffectEmitter::set_one_shot);
	ClassDB::bind_method(D_METHOD("get_one_shot"), &ParticleEffectEmitter::get_one_shot);
	ClassDB::bind_method(D_METHOD("set_explosiveness", "ratio"), &ParticleEffectEmitter::set_explosiveness);
	ClassDB::bind_method(D_METHOD("get_explosiveness"), &ParticleEffectEmitter::get_explosiveness);
	ClassDB::bind_method(D_METHOD("set_pre_process_time", "seconds"), &ParticleEffectEmitter::set_pre_process_time);
	ClassDB::bind_method(D_METHOD("get_pre_process_time"), &ParticleEffectEmitter::get_pre_process_time);
	ClassDB::bind_method(D_METHOD("set_local_coords", "enable"), &ParticleEffectEmitter::set_local_coords);
	ClassDB::bind_method(D_METHOD("get_local_coords"), &ParticleEffectEmitter::get_local_coords);
	ClassDB::bind_method(D_METHOD("set_draw_order", "order"), &ParticleEffectEmitter::set_draw_order);
	ClassDB::bind_method(D_METHOD("get_draw_order"), &ParticleEffectEmitter::get_draw_order);
	ClassDB::bind_method(D_METHOD("set_position", "position"), &ParticleEffectEmitter::set_position);
	ClassDB::bind_method(D_METHOD("get_position"), &ParticleEffectEmitter::get_position);
	ClassDB::bind_method(D_METHOD("set_visibility_aabb", "aabb"), &ParticleEffectEmitter::set_visibility_aabb);
	ClassDB::bind_method(D_METHOD("get_visibility_aabb"), &ParticleEffectEmitter::get_visibility_aabb);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "emitter_name"), "set_emitter_name", "get_emitter_name");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "position", PROPERTY_HINT_NONE, "suffix:m"), "set_position", "get_position");
	ADD_GROUP("Particles", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "process_material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial,ParticleProcessMaterial"), "set_process_material", "get_process_material");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "draw_mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), "set_draw_mesh", "get_draw_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "amount", PROPERTY_HINT_RANGE, "1,100000,1,exp"), "set_amount", "get_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime", PROPERTY_HINT_RANGE, "0.01,600,0.01,or_greater,exp,suffix:s"), "set_lifetime", "get_lifetime");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "one_shot"), "set_one_shot", "get_one_shot");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "explosiveness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_explosiveness", "get_explosiveness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pre_process_time", PROPERTY_HINT_RANGE, "0,600,0.01,or_greater,suffix:s"), "set_pre_process_time", "get_pre_process_time");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "local_coords"), "set_local_coords", "get_local_coords");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "draw_order", PROPERTY_HINT_ENUM, "Index,Lifetime,Reverse Lifetime,View Depth"), "set_draw_order", "get_draw_order");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "visibility_aabb", PROPERTY_HINT_NONE, "suffix:m"), "set_visibility_aabb", "get_visibility_aabb");

	BIND_ENUM_CONSTANT(DRAW_ORDER_INDEX);
	BIND_ENUM_CONSTANT(DRAW_ORDER_LIFETIME);
	BIND_ENUM_CONSTANT(DRAW_ORDER_REVERSE_LIFETIME);
	BIND_ENUM_CONSTANT(DRAW_ORDER_VIEW_DEPTH);
}

// ParticleEffect

void ParticleEffect::_emitter_changed() {
	emit_changed();
}

void ParticleEffect::_connect_emitters() {
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		if (emitter.is_valid() && !emitter->is_connected(CoreStringName(changed), callable_mp(this, &ParticleEffect::_emitter_changed))) {
			emitter->connect_changed(callable_mp(this, &ParticleEffect::_emitter_changed));
		}
	}
}

void ParticleEffect::_disconnect_emitters() {
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		if (emitter.is_valid() && emitter->is_connected(CoreStringName(changed), callable_mp(this, &ParticleEffect::_emitter_changed))) {
			emitter->disconnect_changed(callable_mp(this, &ParticleEffect::_emitter_changed));
		}
	}
}

void ParticleEffect::set_emitters(const TypedArray<ParticleEffectEmitter> &p_emitters) {
	_disconnect_emitters();
	emitters = p_emitters;
	_connect_emitters();
	emit_changed();
}

void ParticleEffect::apply_template(Template p_template) {
	if (p_template == TEMPLATE_NONE) {
		return;
	}
	ERR_FAIL_INDEX(p_template, TEMPLATE_MAX);
	TypedArray<ParticleEffectEmitter> made = ParticleEffectTemplates::create_emitters(p_template);
	ERR_FAIL_COND_MSG(made.is_empty(), "Particle effect templates need the visual_shader module, which is not part of this build.");
	set_emitters(made);
}

Ref<ParticleEffect> ParticleEffect::create_from_template(Template p_template) {
	Ref<ParticleEffect> effect;
	effect.instantiate();
	effect->apply_template(p_template);
	return effect;
}

void ParticleEffect::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_emitters", "emitters"), &ParticleEffect::set_emitters);
	ClassDB::bind_method(D_METHOD("get_emitters"), &ParticleEffect::get_emitters);
	ClassDB::bind_method(D_METHOD("apply_template", "template"), &ParticleEffect::apply_template);
	ClassDB::bind_method(D_METHOD("set_load_template", "template"), &ParticleEffect::set_load_template);
	ClassDB::bind_method(D_METHOD("get_load_template"), &ParticleEffect::get_load_template);
	ClassDB::bind_static_method("ParticleEffect", D_METHOD("create_from_template", "template"), &ParticleEffect::create_from_template);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "emitters", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:ParticleEffectEmitter", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE)), "set_emitters", "get_emitters");
#ifdef MODULE_VISUAL_SHADER_ENABLED
	ADD_PROPERTY(PropertyInfo(Variant::INT, "load_template", PROPERTY_HINT_ENUM, "None,Fire,Smoke,Sparks,Campfire", PROPERTY_USAGE_EDITOR), "set_load_template", "get_load_template");
#endif

	BIND_ENUM_CONSTANT(TEMPLATE_NONE);
	BIND_ENUM_CONSTANT(TEMPLATE_FIRE);
	BIND_ENUM_CONSTANT(TEMPLATE_SMOKE);
	BIND_ENUM_CONSTANT(TEMPLATE_SPARKS);
	BIND_ENUM_CONSTANT(TEMPLATE_CAMPFIRE);
}

ParticleEffect::~ParticleEffect() {
	_disconnect_emitters();
}
