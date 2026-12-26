/**************************************************************************/
/*  audio_mixer.cpp                                                       */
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

#include "audio_mixer.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"
#include "servers/audio/audio_server.h"

AudioMixer *AudioMixer::singleton = nullptr;

static bool _is_number(const Variant &p_value) {
	return p_value.get_type() == Variant::FLOAT || p_value.get_type() == Variant::INT;
}

static bool _is_flag(const Variant &p_value, bool &r_flag) {
	if (p_value.get_type() == Variant::BOOL || p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT) {
		r_flag = p_value.operator bool();
		return true;
	}
	return false;
}

String AudioMixer::volume_target(const StringName &p_bus) {
	return String(p_bus) + "/volume_db";
}

String AudioMixer::mute_target(const StringName &p_bus) {
	return String(p_bus) + "/mute";
}

String AudioMixer::bypass_target(const StringName &p_bus) {
	return String(p_bus) + "/bypass";
}

String AudioMixer::effect_enabled_target(const StringName &p_bus, int p_effect) {
	return vformat("%s/effect/%d/enabled", p_bus, p_effect);
}

String AudioMixer::effect_property_target(const StringName &p_bus, int p_effect, const StringName &p_property) {
	return vformat("%s/effect/%d/%s", p_bus, p_effect, p_property);
}

bool AudioMixer::parse_target(const String &p_target, Target &r_target) {
	r_target = Target();
	struct Suffix {
		const char *text;
		Target::Kind kind;
	};
	static const Suffix suffixes[] = {
		{ "/volume_db", Target::KIND_VOLUME_DB },
		{ "/mute", Target::KIND_MUTE },
		{ "/bypass", Target::KIND_BYPASS },
	};
	for (const Suffix &suffix : suffixes) {
		const String text = suffix.text;
		if (p_target.ends_with(text) && p_target.length() > text.length()) {
			r_target.kind = suffix.kind;
			r_target.bus = p_target.substr(0, p_target.length() - text.length());
			return true;
		}
	}

	const int effect_pos = p_target.find("/effect/");
	if (effect_pos <= 0) {
		return false;
	}
	const String rest = p_target.substr(effect_pos + 8);
	const int slash = rest.find_char('/');
	if (slash <= 0) {
		return false;
	}
	const String index_text = rest.substr(0, slash);
	const String property = rest.substr(slash + 1);
	if (!index_text.is_valid_int() || property.is_empty()) {
		return false;
	}
	const int index = index_text.to_int();
	if (index < 0) {
		return false;
	}
	r_target.bus = p_target.substr(0, effect_pos);
	r_target.effect = index;
	if (property == "enabled") {
		r_target.kind = Target::KIND_EFFECT_ENABLED;
	} else {
		r_target.kind = Target::KIND_EFFECT_PROPERTY;
		r_target.property = property;
	}
	return true;
}

bool AudioMixer::read_target(const String &p_target, Variant &r_value) {
	AudioServer *server = AudioServer::get_singleton();
	Target target;
	if (!server || !parse_target(p_target, target)) {
		return false;
	}
	const int bus = server->get_bus_index(target.bus);
	if (bus < 0) {
		return false;
	}
	switch (target.kind) {
		case Target::KIND_VOLUME_DB:
			r_value = server->get_bus_volume_db(bus);
			return true;
		case Target::KIND_MUTE:
			r_value = server->is_bus_mute(bus);
			return true;
		case Target::KIND_BYPASS:
			r_value = server->is_bus_bypassing_effects(bus);
			return true;
		case Target::KIND_EFFECT_ENABLED:
			if (target.effect >= server->get_bus_effect_count(bus)) {
				return false;
			}
			r_value = server->is_bus_effect_enabled(bus, target.effect);
			return true;
		case Target::KIND_EFFECT_PROPERTY: {
			if (target.effect >= server->get_bus_effect_count(bus)) {
				return false;
			}
			Ref<AudioEffect> effect = server->get_bus_effect(bus, target.effect);
			if (effect.is_null()) {
				return false;
			}
			bool valid = false;
			const Variant value = effect->get(target.property, &valid);
			if (!valid) {
				return false;
			}
			r_value = value;
			return true;
		}
	}
	return false;
}

bool AudioMixer::write_target(const String &p_target, const Variant &p_value) {
	AudioServer *server = AudioServer::get_singleton();
	Target target;
	if (!server || !parse_target(p_target, target)) {
		return false;
	}
	const int bus = server->get_bus_index(target.bus);
	if (bus < 0) {
		return false;
	}
	bool flag = false;
	switch (target.kind) {
		case Target::KIND_VOLUME_DB:
			if (!_is_number(p_value)) {
				return false;
			}
			server->set_bus_volume_db(bus, p_value);
			return true;
		case Target::KIND_MUTE:
			if (!_is_flag(p_value, flag)) {
				return false;
			}
			server->set_bus_mute(bus, flag);
			return true;
		case Target::KIND_BYPASS:
			if (!_is_flag(p_value, flag)) {
				return false;
			}
			server->set_bus_bypass_effects(bus, flag);
			return true;
		case Target::KIND_EFFECT_ENABLED:
			if (target.effect >= server->get_bus_effect_count(bus) || !_is_flag(p_value, flag)) {
				return false;
			}
			server->set_bus_effect_enabled(bus, target.effect, flag);
			return true;
		case Target::KIND_EFFECT_PROPERTY: {
			if (target.effect >= server->get_bus_effect_count(bus)) {
				return false;
			}
			Ref<AudioEffect> effect = server->get_bus_effect(bus, target.effect);
			if (effect.is_null()) {
				return false;
			}
			bool valid = false;
			effect->get(target.property, &valid);
			if (!valid) {
				return false;
			}
			effect->set(target.property, p_value, &valid);
			return valid;
		}
	}
	return false;
}

Variant AudioMixer::blend_values(const Variant &p_a, const Variant &p_b, double p_t) {
	const bool numbers = _is_number(p_a) && _is_number(p_b) && (p_a.get_type() == Variant::FLOAT || p_b.get_type() == Variant::FLOAT);
	if (numbers) {
		if (p_t >= 1.0) {
			return p_b;
		}
		const double a = p_a;
		const double b = p_b;
		return a + (b - a) * CLAMP(p_t, 0.0, 1.0);
	}
	return p_t < 0.5 ? p_a : p_b;
}

Variant AudioMixer::blend_weighted(const Vector<Variant> &p_values, const Vector<double> &p_weights) {
	ERR_FAIL_COND_V(p_values.is_empty() || p_values.size() != p_weights.size(), Variant());
	bool all_numbers = true;
	bool any_float = false;
	double total = 0.0;
	double sum = 0.0;
	int heaviest = 0;
	for (int i = 0; i < p_values.size(); i++) {
		if (!_is_number(p_values[i])) {
			all_numbers = false;
		}
		any_float = any_float || p_values[i].get_type() == Variant::FLOAT;
		total += p_weights[i];
		sum += p_weights[i] * (_is_number(p_values[i]) ? (double)p_values[i] : 0.0);
		if (p_weights[i] > p_weights[heaviest]) {
			heaviest = i;
		}
	}
	if (all_numbers && any_float && total > 0.0) {
		return sum / total;
	}
	return p_values[heaviest];
}

void AudioMixer::_start_fade(const String &p_target, const Variant &p_from, const Variant &p_to, double p_duration) {
	if (p_duration <= 0.0 || p_from == p_to) {
		fades.erase(p_target);
		write_target(p_target, p_to);
		return;
	}
	Fade fade;
	fade.from = p_from;
	fade.to = p_to;
	fade.duration = p_duration;
	fades[p_target] = fade;
}

void AudioMixer::transition_to_snapshot(const Ref<AudioMixerSnapshot> &p_snapshot, double p_time) {
	ERR_FAIL_COND(p_snapshot.is_null());
	TypedArray<AudioMixerSnapshot> snapshots;
	snapshots.push_back(p_snapshot);
	PackedFloat32Array weights;
	weights.push_back(1.0);
	transition_to_snapshots(snapshots, weights, p_time);
}

void AudioMixer::transition_to_snapshots(const TypedArray<AudioMixerSnapshot> &p_snapshots, const PackedFloat32Array &p_weights, double p_time) {
	ERR_FAIL_COND_MSG(p_snapshots.is_empty(), "No snapshots given.");
	ERR_FAIL_COND_MSG(p_snapshots.size() != p_weights.size(), "Every snapshot needs a weight.");
	Vector<Ref<AudioMixerSnapshot>> snapshots;
	Vector<double> weights;
	double total = 0.0;
	for (int i = 0; i < p_snapshots.size(); i++) {
		Ref<AudioMixerSnapshot> snapshot = p_snapshots[i];
		ERR_FAIL_COND_MSG(snapshot.is_null(), "A snapshot in the list is null.");
		snapshots.push_back(snapshot);
		weights.push_back(MAX(0.0, (double)p_weights[i]));
		total += weights[i];
	}
	ERR_FAIL_COND_MSG(total <= 0.0, "The weights of the snapshots add up to zero.");

	HashSet<String> targets;
	for (const Ref<AudioMixerSnapshot> &snapshot : snapshots) {
		for (const Variant &key : snapshot->get_values().keys()) {
			targets.insert(key);
		}
	}
	for (const String &target : targets) {
		Vector<Variant> values;
		Vector<double> value_weights;
		for (int i = 0; i < snapshots.size(); i++) {
			if (weights[i] > 0.0 && snapshots[i]->has_value(target)) {
				values.push_back(snapshots[i]->get_value(target));
				value_weights.push_back(weights[i]);
			}
		}
		if (values.is_empty()) {
			continue;
		}
		const Variant goal = blend_weighted(values, value_weights);
		snapshot_values[target] = goal;
		if (overridden.has(target)) {
			continue;
		}
		Variant current;
		if (!read_target(target, current)) {
			continue;
		}
		_start_fade(target, current, goal, p_time);
	}
}

void AudioMixer::stop_transitions() {
	fades.clear();
}

bool AudioMixer::is_transitioning() const {
	return !fades.is_empty();
}

void AudioMixer::_load_settings() {
	if (settings_loaded) {
		return;
	}
	settings_loaded = true;
	const Dictionary parameters = GLOBAL_GET("audio/mixer/exposed_parameters");
	for (const Variant &key : parameters.keys()) {
		const String target = parameters[key];
		Target parsed;
		if (parse_target(target, parsed)) {
			exposed[StringName(String(key))] = target;
		} else {
			WARN_PRINT(vformat("Audio mixer parameter '%s' points at '%s', which is not a valid target (see AudioMixer).", String(key), target));
		}
	}
}

String AudioMixer::_target_of(const StringName &p_name) {
	_load_settings();
	const HashMap<StringName, String>::ConstIterator it = exposed.find(p_name);
	ERR_FAIL_COND_V_MSG(it == exposed.end(), String(), vformat("Audio mixer parameter '%s' is not exposed.", p_name));
	return it->value;
}

void AudioMixer::expose_parameter(const StringName &p_name, const String &p_target) {
	_load_settings();
	Target parsed;
	ERR_FAIL_COND_MSG(!parse_target(p_target, parsed), vformat("'%s' is not a valid audio mixer target.", p_target));
	ERR_FAIL_COND_MSG(String(p_name).is_empty(), "A parameter needs a name.");
	exposed[p_name] = p_target;
}

void AudioMixer::remove_exposed_parameter(const StringName &p_name) {
	_load_settings();
	const HashMap<StringName, String>::Iterator it = exposed.find(p_name);
	if (it == exposed.end()) {
		return;
	}
	overridden.erase(it->value);
	exposed.remove(it);
}

bool AudioMixer::has_parameter(const StringName &p_name) {
	_load_settings();
	return exposed.has(p_name);
}

PackedStringArray AudioMixer::get_parameter_names() {
	_load_settings();
	Vector<String> names;
	for (const KeyValue<StringName, String> &E : exposed) {
		names.push_back(E.key);
	}
	names.sort();
	PackedStringArray result;
	for (const String &name : names) {
		result.push_back(name);
	}
	return result;
}

Dictionary AudioMixer::get_exposed_parameters() {
	_load_settings();
	Dictionary result;
	for (const KeyValue<StringName, String> &E : exposed) {
		result[String(E.key)] = E.value;
	}
	return result;
}

bool AudioMixer::set_parameter(const StringName &p_name, const Variant &p_value) {
	const String target = _target_of(p_name);
	ERR_FAIL_COND_V(target.is_empty(), false);
	fades.erase(target);
	overridden.insert(target);
	return write_target(target, p_value);
}

Variant AudioMixer::get_parameter(const StringName &p_name) {
	const String target = _target_of(p_name);
	ERR_FAIL_COND_V(target.is_empty(), Variant());
	Variant value;
	if (!read_target(target, value)) {
		return Variant();
	}
	return value;
}

bool AudioMixer::tween_parameter(const StringName &p_name, const Variant &p_value, double p_time) {
	const String target = _target_of(p_name);
	ERR_FAIL_COND_V(target.is_empty(), false);
	Variant current;
	if (!read_target(target, current)) {
		return false;
	}
	overridden.insert(target);
	_start_fade(target, current, p_value, p_time);
	return true;
}

void AudioMixer::clear_parameter(const StringName &p_name) {
	const String target = _target_of(p_name);
	ERR_FAIL_COND(target.is_empty());
	overridden.erase(target);
	fades.erase(target);
	const HashMap<String, Variant>::ConstIterator it = snapshot_values.find(target);
	if (it != snapshot_values.end()) {
		write_target(target, it->value);
	}
}

void AudioMixer::process(double p_delta) {
	if (fades.is_empty()) {
		return;
	}
	Vector<String> finished;
	for (KeyValue<String, Fade> &E : fades) {
		Fade &fade = E.value;
		fade.elapsed += p_delta;
		const double t = MIN(fade.elapsed / fade.duration, 1.0);
		write_target(E.key, blend_values(fade.from, fade.to, t));
		if (t >= 1.0) {
			finished.push_back(E.key);
		}
	}
	for (const String &target : finished) {
		fades.erase(target);
	}
	if (!finished.is_empty() && fades.is_empty()) {
		emit_signal(SNAME("transition_finished"));
	}
}

void AudioMixer::idle_callback() {
	if (!singleton) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	if (singleton->fades.is_empty()) {
		singleton->last_tick_usec = now;
		return;
	}
	const double delta = (now - singleton->last_tick_usec) / 1000000.0;
	singleton->last_tick_usec = now;
	singleton->process(delta);
}

void AudioMixer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("transition_to_snapshot", "snapshot", "time"), &AudioMixer::transition_to_snapshot, DEFVAL(1.0));
	ClassDB::bind_method(D_METHOD("transition_to_snapshots", "snapshots", "weights", "time"), &AudioMixer::transition_to_snapshots, DEFVAL(1.0));
	ClassDB::bind_method(D_METHOD("stop_transitions"), &AudioMixer::stop_transitions);
	ClassDB::bind_method(D_METHOD("is_transitioning"), &AudioMixer::is_transitioning);

	ClassDB::bind_method(D_METHOD("expose_parameter", "name", "target"), &AudioMixer::expose_parameter);
	ClassDB::bind_method(D_METHOD("remove_exposed_parameter", "name"), &AudioMixer::remove_exposed_parameter);
	ClassDB::bind_method(D_METHOD("has_parameter", "name"), &AudioMixer::has_parameter);
	ClassDB::bind_method(D_METHOD("get_parameter_names"), &AudioMixer::get_parameter_names);
	ClassDB::bind_method(D_METHOD("get_exposed_parameters"), &AudioMixer::get_exposed_parameters);
	ClassDB::bind_method(D_METHOD("set_parameter", "name", "value"), &AudioMixer::set_parameter);
	ClassDB::bind_method(D_METHOD("get_parameter", "name"), &AudioMixer::get_parameter);
	ClassDB::bind_method(D_METHOD("tween_parameter", "name", "value", "time"), &AudioMixer::tween_parameter);
	ClassDB::bind_method(D_METHOD("clear_parameter", "name"), &AudioMixer::clear_parameter);

	ADD_SIGNAL(MethodInfo("transition_finished"));
}

AudioMixer::AudioMixer() {
	singleton = this;
}

AudioMixer::~AudioMixer() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
