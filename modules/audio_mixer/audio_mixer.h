/**************************************************************************/
/*  audio_mixer.h                                                         */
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

#include "audio_mixer_snapshot.h"

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

// Names and smooth changes for the values of the audio buses.
//
// A "target" is a text that points at one value of the mixer:
//   "Music/volume_db", "Music/mute", "Music/bypass",
//   "Music/effect/0/enabled", "Music/effect/0/cutoff_hz" (effect number, then a property of the effect).
// Snapshots, parameters and fades all work on these targets.
class AudioMixer : public Object {
	GDCLASS(AudioMixer, Object);

public:
	struct Target {
		enum Kind {
			KIND_VOLUME_DB,
			KIND_MUTE,
			KIND_BYPASS,
			KIND_EFFECT_ENABLED,
			KIND_EFFECT_PROPERTY,
		};
		Kind kind = KIND_VOLUME_DB;
		String bus;
		int effect = -1;
		StringName property;
	};

private:
	static AudioMixer *singleton;

	struct Fade {
		Variant from;
		Variant to;
		double duration = 0.0;
		double elapsed = 0.0;
	};

	HashMap<String, Fade> fades;
	// What the last snapshot transition asked for, so that clear_parameter() can hand a value back.
	HashMap<String, Variant> snapshot_values;
	HashMap<StringName, String> exposed;
	// Targets that a script set by name. Snapshots leave them alone until clear_parameter().
	HashSet<String> overridden;
	bool settings_loaded = false;
	uint64_t last_tick_usec = 0;

	void _load_settings();
	String _target_of(const StringName &p_name);
	void _start_fade(const String &p_target, const Variant &p_from, const Variant &p_to, double p_duration);

protected:
	static void _bind_methods();

public:
	static AudioMixer *get_singleton() { return singleton; }
	static void idle_callback();

	static String volume_target(const StringName &p_bus);
	static String mute_target(const StringName &p_bus);
	static String bypass_target(const StringName &p_bus);
	static String effect_enabled_target(const StringName &p_bus, int p_effect);
	static String effect_property_target(const StringName &p_bus, int p_effect, const StringName &p_property);

	static bool parse_target(const String &p_target, Target &r_target);
	static bool read_target(const String &p_target, Variant &r_value);
	static bool write_target(const String &p_target, const Variant &p_value);

	// Between a and b. Numbers fade, everything else (on/off, whole numbers) switches in the middle.
	static Variant blend_values(const Variant &p_a, const Variant &p_b, double p_t);
	// Mix of values: numbers by weight, everything else takes the value with the largest weight.
	static Variant blend_weighted(const Vector<Variant> &p_values, const Vector<double> &p_weights);

	void transition_to_snapshot(const Ref<AudioMixerSnapshot> &p_snapshot, double p_time = 1.0);
	void transition_to_snapshots(const TypedArray<AudioMixerSnapshot> &p_snapshots, const PackedFloat32Array &p_weights, double p_time = 1.0);
	void stop_transitions();
	bool is_transitioning() const;

	void expose_parameter(const StringName &p_name, const String &p_target);
	void remove_exposed_parameter(const StringName &p_name);
	bool has_parameter(const StringName &p_name);
	PackedStringArray get_parameter_names();
	Dictionary get_exposed_parameters();

	bool set_parameter(const StringName &p_name, const Variant &p_value);
	Variant get_parameter(const StringName &p_name);
	bool tween_parameter(const StringName &p_name, const Variant &p_value, double p_time);
	void clear_parameter(const StringName &p_name);

	// Moves the running fades on by p_delta seconds. Called every frame with real time, also while the game is paused.
	void process(double p_delta);

	AudioMixer();
	~AudioMixer();
};
