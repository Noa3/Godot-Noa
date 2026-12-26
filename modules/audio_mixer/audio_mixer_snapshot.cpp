/**************************************************************************/
/*  audio_mixer_snapshot.cpp                                              */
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

#include "audio_mixer_snapshot.h"

#include "audio_mixer.h"

#include "core/object/class_db.h"
#include "servers/audio/audio_server.h"

void AudioMixerSnapshot::set_values(const Dictionary &p_values) {
	values = p_values.duplicate();
}

Dictionary AudioMixerSnapshot::get_values() const {
	return values;
}

void AudioMixerSnapshot::set_value(const String &p_target, const Variant &p_value) {
	values[p_target] = p_value;
}

Variant AudioMixerSnapshot::get_value(const String &p_target, const Variant &p_default) const {
	return values.get(p_target, p_default);
}

bool AudioMixerSnapshot::has_value(const String &p_target) const {
	return values.has(p_target);
}

void AudioMixerSnapshot::erase_value(const String &p_target) {
	values.erase(p_target);
}

PackedStringArray AudioMixerSnapshot::get_targets() const {
	PackedStringArray targets;
	for (const Variant &key : values.keys()) {
		targets.push_back(key);
	}
	return targets;
}

void AudioMixerSnapshot::capture_bus(const StringName &p_bus, bool p_include_effects) {
	AudioServer *server = AudioServer::get_singleton();
	ERR_FAIL_NULL(server);
	const int bus = server->get_bus_index(p_bus);
	ERR_FAIL_COND_MSG(bus < 0, vformat("Audio bus '%s' does not exist.", p_bus));

	Vector<String> targets;
	targets.push_back(AudioMixer::volume_target(p_bus));
	targets.push_back(AudioMixer::mute_target(p_bus));
	targets.push_back(AudioMixer::bypass_target(p_bus));
	if (p_include_effects) {
		for (int i = 0; i < server->get_bus_effect_count(bus); i++) {
			targets.push_back(AudioMixer::effect_enabled_target(p_bus, i));
			Ref<AudioEffect> effect = server->get_bus_effect(bus, i);
			if (effect.is_null()) {
				continue;
			}
			List<PropertyInfo> props;
			effect->get_property_list(&props);
			for (const PropertyInfo &prop : props) {
				// Only numbers that fade smoothly; "resource_*" are settings of the resource itself.
				if (prop.type == Variant::FLOAT && (prop.usage & PROPERTY_USAGE_STORAGE) && !prop.name.begins_with("resource_")) {
					targets.push_back(AudioMixer::effect_property_target(p_bus, i, prop.name));
				}
			}
		}
	}
	for (const String &target : targets) {
		Variant value;
		if (AudioMixer::read_target(target, value)) {
			values[target] = value;
		}
	}
}

void AudioMixerSnapshot::capture_all(bool p_include_effects) {
	AudioServer *server = AudioServer::get_singleton();
	ERR_FAIL_NULL(server);
	for (int i = 0; i < server->get_bus_count(); i++) {
		capture_bus(server->get_bus_name(i), p_include_effects);
	}
}

void AudioMixerSnapshot::apply(double p_time) {
	AudioMixer *mixer = AudioMixer::get_singleton();
	ERR_FAIL_NULL(mixer);
	mixer->transition_to_snapshot(Ref<AudioMixerSnapshot>(this), p_time);
}

void AudioMixerSnapshot::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_values", "values"), &AudioMixerSnapshot::set_values);
	ClassDB::bind_method(D_METHOD("get_values"), &AudioMixerSnapshot::get_values);
	ClassDB::bind_method(D_METHOD("set_value", "target", "value"), &AudioMixerSnapshot::set_value);
	ClassDB::bind_method(D_METHOD("get_value", "target", "default"), &AudioMixerSnapshot::get_value, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("has_value", "target"), &AudioMixerSnapshot::has_value);
	ClassDB::bind_method(D_METHOD("erase_value", "target"), &AudioMixerSnapshot::erase_value);
	ClassDB::bind_method(D_METHOD("get_targets"), &AudioMixerSnapshot::get_targets);
	ClassDB::bind_method(D_METHOD("capture_bus", "bus", "include_effects"), &AudioMixerSnapshot::capture_bus, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("capture_all", "include_effects"), &AudioMixerSnapshot::capture_all, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("apply", "time"), &AudioMixerSnapshot::apply, DEFVAL(0.0));

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "values"), "set_values", "get_values");
}
