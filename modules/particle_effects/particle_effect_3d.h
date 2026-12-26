/**************************************************************************/
/*  particle_effect_3d.h                                                  */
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

#include "particle_effect.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/local_vector.h"
#include "scene/3d/node_3d.h"

class GPUParticles3D;
class ShaderMaterial;

// Plays a ParticleEffect: makes one GPUParticles3D per emitter (as internal children that are not saved), keeps
// them up to date when the effect changes, and passes "parameters" to the shaders of the emitters by name.
class ParticleEffect3D : public Node3D {
	GDCLASS(ParticleEffect3D, Node3D);

	struct EmitterInstance {
		GPUParticles3D *particles = nullptr;
		Ref<ParticleEffectEmitter> emitter;
		Ref<ShaderMaterial> own_material; // Copy of the process material, made when a parameter is set.
	};

	Ref<ParticleEffect> effect;
	bool autoplay = true;
	bool playing = false;
	Dictionary parameters;
	LocalVector<EmitterInstance> instances;
	bool rebuild_queued = false;
	int running_count = 0;

	void _effect_changed();
	void _queue_rebuild();
	void _rebuild();
	void _clear_instances();
	void _apply_parameters();
	void _apply_parameter(const StringName &p_name, const Variant &p_value);
	void _emitter_finished();

	Ref<ShaderMaterial> _get_shader_material(EmitterInstance &r_instance) const;
	void _collect_parameters(List<PropertyInfo> *r_list, HashSet<StringName> &r_seen) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;
	bool _property_can_revert(const StringName &p_name) const;
	bool _property_get_revert(const StringName &p_name, Variant &r_property) const;

public:
	void set_effect(const Ref<ParticleEffect> &p_effect);
	Ref<ParticleEffect> get_effect() const { return effect; }
	void set_autoplay(bool p_enabled);
	bool is_autoplay() const { return autoplay; }

	void set_parameters(const Dictionary &p_parameters);
	Dictionary get_parameters() const { return parameters; }
	void set_parameter(const StringName &p_name, const Variant &p_value);
	Variant get_parameter(const StringName &p_name) const;
	bool has_parameter(const StringName &p_name) const;

	void play();
	void stop();
	void restart();
	bool is_playing() const { return playing; }
	int get_emitter_count() const { return instances.size(); }
	GPUParticles3D *get_emitter_particles(int p_index) const;

	ParticleEffect3D();
};
