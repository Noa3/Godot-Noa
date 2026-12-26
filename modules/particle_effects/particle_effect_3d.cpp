/**************************************************************************/
/*  particle_effect_3d.cpp                                                */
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

#include "particle_effect_3d.h"

#include "scene/3d/gpu_particles_3d.h"
#include "scene/resources/material.h"
#include "scene/resources/particle_process_material.h"
#include "servers/rendering/rendering_server.h"

void ParticleEffect3D::_effect_changed() {
	_queue_rebuild();
}

void ParticleEffect3D::_queue_rebuild() {
	if (rebuild_queued) {
		return;
	}
	rebuild_queued = true;
	callable_mp(this, &ParticleEffect3D::_rebuild).call_deferred();
}

void ParticleEffect3D::_clear_instances() {
	for (EmitterInstance &instance : instances) {
		if (instance.particles) {
			remove_child(instance.particles);
			memdelete(instance.particles);
		}
	}
	instances.clear();
	running_count = 0;
}

void ParticleEffect3D::_rebuild() {
	rebuild_queued = false;
	_clear_instances();
	if (effect.is_null()) {
		return;
	}

	TypedArray<ParticleEffectEmitter> emitters = effect->get_emitters();
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		if (emitter.is_null()) {
			continue;
		}
		GPUParticles3D *particles = memnew(GPUParticles3D);
		particles->set_name(emitter->get_emitter_name());
		particles->set_amount(emitter->get_amount());
		particles->set_lifetime(emitter->get_lifetime());
		particles->set_one_shot(emitter->get_one_shot());
		particles->set_explosiveness_ratio(emitter->get_explosiveness());
		particles->set_pre_process_time(emitter->get_pre_process_time());
		particles->set_use_local_coordinates(emitter->get_local_coords());
		particles->set_draw_order((GPUParticles3D::DrawOrder)emitter->get_draw_order());
		particles->set_position(emitter->get_position());
		particles->set_visibility_aabb(emitter->get_visibility_aabb());
		particles->set_process_material(emitter->get_process_material());
		particles->set_draw_pass_mesh(0, emitter->get_draw_mesh());
		particles->set_emitting(false);
		particles->connect(SceneStringName(finished), callable_mp(this, &ParticleEffect3D::_emitter_finished));
		add_child(particles, false, INTERNAL_MODE_BACK);

		EmitterInstance instance;
		instance.particles = particles;
		instance.emitter = emitter;
		instances.push_back(instance);
	}

	_apply_parameters();
	if (playing) {
		playing = false;
		play();
	}
}

Ref<ShaderMaterial> ParticleEffect3D::_get_shader_material(EmitterInstance &r_instance) const {
	Ref<ShaderMaterial> material = r_instance.emitter->get_process_material();
	return material;
}

void ParticleEffect3D::_apply_parameter(const StringName &p_name, const Variant &p_value) {
	for (EmitterInstance &instance : instances) {
		Ref<ShaderMaterial> material = _get_shader_material(instance);
		if (material.is_null() || material->get_shader().is_null()) {
			continue;
		}
		bool found = false;
		List<PropertyInfo> uniforms;
		material->get_shader()->get_shader_uniform_list(&uniforms);
		for (const PropertyInfo &info : uniforms) {
			if (info.name == p_name) {
				found = true;
				break;
			}
		}
		if (!found) {
			continue;
		}
		if (instance.own_material.is_null()) {
			// Several effects can share one asset: each node gets its own copy so a parameter stays on this node.
			instance.own_material = material->duplicate();
			instance.particles->set_process_material(instance.own_material);
		}
		instance.own_material->set_shader_parameter(p_name, p_value);
	}
}

void ParticleEffect3D::_apply_parameters() {
	for (const KeyValue<Variant, Variant> &kv : parameters) {
		_apply_parameter(kv.key, kv.value);
	}
}

void ParticleEffect3D::_emitter_finished() {
	if (running_count > 0) {
		running_count--;
		if (running_count == 0) {
			playing = false;
			emit_signal(SceneStringName(finished));
		}
	}
}

void ParticleEffect3D::_collect_parameters(List<PropertyInfo> *r_list, HashSet<StringName> &r_seen) const {
	if (effect.is_null()) {
		return;
	}
	TypedArray<ParticleEffectEmitter> emitters = effect->get_emitters();
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		if (emitter.is_null()) {
			continue;
		}
		Ref<ShaderMaterial> material = emitter->get_process_material();
		if (material.is_null() || material->get_shader().is_null()) {
			continue;
		}
		List<PropertyInfo> uniforms;
		material->get_shader()->get_shader_uniform_list(&uniforms, true);
		for (const PropertyInfo &info : uniforms) {
			if ((info.usage & PROPERTY_USAGE_GROUP) || (info.usage & PROPERTY_USAGE_SUBGROUP) || r_seen.has(info.name)) {
				continue;
			}
			r_seen.insert(info.name);
			PropertyInfo exposed = info;
			exposed.usage = PROPERTY_USAGE_EDITOR;
			r_list->push_back(exposed);
		}
	}
}

bool ParticleEffect3D::_set(const StringName &p_name, const Variant &p_value) {
	String name = p_name;
	if (name.begins_with("parameters/")) {
		set_parameter(name.substr(11), p_value);
		return true;
	}
	return false;
}

bool ParticleEffect3D::_get(const StringName &p_name, Variant &r_ret) const {
	String name = p_name;
	if (!name.begins_with("parameters/")) {
		return false;
	}
	r_ret = get_parameter(name.substr(11));
	return true;
}

void ParticleEffect3D::_get_property_list(List<PropertyInfo> *p_list) const {
	List<PropertyInfo> exposed;
	HashSet<StringName> seen;
	_collect_parameters(&exposed, seen);
	if (exposed.is_empty()) {
		return;
	}
	p_list->push_back(PropertyInfo(Variant::NIL, "Parameters", PROPERTY_HINT_NONE, "parameters/", PROPERTY_USAGE_GROUP));
	for (PropertyInfo &info : exposed) {
		info.name = "parameters/" + info.name;
		p_list->push_back(info);
	}
}

bool ParticleEffect3D::_property_can_revert(const StringName &p_name) const {
	return String(p_name).begins_with("parameters/") && parameters.has(String(p_name).substr(11));
}

bool ParticleEffect3D::_property_get_revert(const StringName &p_name, Variant &r_property) const {
	String name = String(p_name);
	if (!name.begins_with("parameters/") || effect.is_null()) {
		return false;
	}
	StringName uniform = name.substr(11);
	TypedArray<ParticleEffectEmitter> emitters = effect->get_emitters();
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		Ref<ShaderMaterial> material;
		if (emitter.is_valid()) {
			material = emitter->get_process_material();
		}
		if (material.is_null() || material->get_shader().is_null()) {
			continue;
		}
		List<PropertyInfo> uniforms;
		material->get_shader()->get_shader_uniform_list(&uniforms);
		for (const PropertyInfo &info : uniforms) {
			if (info.name == uniform) {
				r_property = RenderingServer::get_singleton()->shader_get_parameter_default(material->get_shader()->get_rid(), uniform);
				return true;
			}
		}
	}
	return false;
}

void ParticleEffect3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (instances.is_empty() && effect.is_valid()) {
				_rebuild();
			}
			if (autoplay) {
				play();
			}
		} break;
	}
}

void ParticleEffect3D::set_effect(const Ref<ParticleEffect> &p_effect) {
	if (effect == p_effect) {
		return;
	}
	if (effect.is_valid()) {
		effect->disconnect_changed(callable_mp(this, &ParticleEffect3D::_effect_changed));
	}
	effect = p_effect;
	if (effect.is_valid()) {
		effect->connect_changed(callable_mp(this, &ParticleEffect3D::_effect_changed));
	}
	if (is_inside_tree()) {
		_queue_rebuild();
	}
	notify_property_list_changed();
}

void ParticleEffect3D::set_autoplay(bool p_enabled) {
	autoplay = p_enabled;
}

void ParticleEffect3D::set_parameters(const Dictionary &p_parameters) {
	parameters = p_parameters;
	_apply_parameters();
}

void ParticleEffect3D::set_parameter(const StringName &p_name, const Variant &p_value) {
	parameters[p_name] = p_value;
	_apply_parameter(p_name, p_value);
}

Variant ParticleEffect3D::get_parameter(const StringName &p_name) const {
	if (parameters.has(p_name)) {
		return parameters[p_name];
	}
	if (effect.is_null()) {
		return Variant();
	}
	TypedArray<ParticleEffectEmitter> emitters = effect->get_emitters();
	for (int i = 0; i < emitters.size(); i++) {
		Ref<ParticleEffectEmitter> emitter = emitters[i];
		Ref<ShaderMaterial> material;
		if (emitter.is_valid()) {
			material = emitter->get_process_material();
		}
		if (material.is_null() || material->get_shader().is_null()) {
			continue;
		}
		List<PropertyInfo> uniforms;
		material->get_shader()->get_shader_uniform_list(&uniforms);
		for (const PropertyInfo &info : uniforms) {
			if (info.name == p_name) {
				Variant value = material->get_shader_parameter(p_name);
				if (value.get_type() == Variant::NIL) {
					value = RenderingServer::get_singleton()->shader_get_parameter_default(material->get_shader()->get_rid(), p_name);
				}
				return value;
			}
		}
	}
	return Variant();
}

bool ParticleEffect3D::has_parameter(const StringName &p_name) const {
	return parameters.has(p_name);
}

void ParticleEffect3D::play() {
	if (rebuild_queued || (instances.is_empty() && effect.is_valid() && is_inside_tree())) {
		_rebuild();
	}
	playing = true;
	running_count = 0;
	for (EmitterInstance &instance : instances) {
		instance.particles->restart();
		instance.particles->set_emitting(true);
		running_count++;
	}
	if (instances.is_empty()) {
		playing = false;
	}
}

void ParticleEffect3D::stop() {
	playing = false;
	running_count = 0;
	for (EmitterInstance &instance : instances) {
		instance.particles->set_emitting(false);
	}
}

void ParticleEffect3D::restart() {
	stop();
	play();
}

GPUParticles3D *ParticleEffect3D::get_emitter_particles(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, instances.size(), nullptr);
	return instances[p_index].particles;
}

void ParticleEffect3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_effect", "effect"), &ParticleEffect3D::set_effect);
	ClassDB::bind_method(D_METHOD("get_effect"), &ParticleEffect3D::get_effect);
	ClassDB::bind_method(D_METHOD("set_autoplay", "enabled"), &ParticleEffect3D::set_autoplay);
	ClassDB::bind_method(D_METHOD("is_autoplay"), &ParticleEffect3D::is_autoplay);
	ClassDB::bind_method(D_METHOD("set_parameters", "parameters"), &ParticleEffect3D::set_parameters);
	ClassDB::bind_method(D_METHOD("get_parameters"), &ParticleEffect3D::get_parameters);
	ClassDB::bind_method(D_METHOD("set_parameter", "name", "value"), &ParticleEffect3D::set_parameter);
	ClassDB::bind_method(D_METHOD("get_parameter", "name"), &ParticleEffect3D::get_parameter);
	ClassDB::bind_method(D_METHOD("has_parameter", "name"), &ParticleEffect3D::has_parameter);
	ClassDB::bind_method(D_METHOD("play"), &ParticleEffect3D::play);
	ClassDB::bind_method(D_METHOD("stop"), &ParticleEffect3D::stop);
	ClassDB::bind_method(D_METHOD("restart"), &ParticleEffect3D::restart);
	ClassDB::bind_method(D_METHOD("is_playing"), &ParticleEffect3D::is_playing);
	ClassDB::bind_method(D_METHOD("get_emitter_count"), &ParticleEffect3D::get_emitter_count);
	ClassDB::bind_method(D_METHOD("get_emitter_particles", "index"), &ParticleEffect3D::get_emitter_particles);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "effect", PROPERTY_HINT_RESOURCE_TYPE, "ParticleEffect"), "set_effect", "get_effect");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autoplay"), "set_autoplay", "is_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "parameters", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_parameters", "get_parameters");

	ADD_SIGNAL(MethodInfo("finished"));
}

ParticleEffect3D::ParticleEffect3D() {
}
