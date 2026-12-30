/**************************************************************************/
/*  unity_audio_mixer.cpp                                                 */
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

#include "unity_audio_mixer.h"

#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/mutex.h"
#include "core/templates/hash_set.h"
#include "servers/audio/audio_effect.h"

namespace {

// Conversion of one Unity effect value into the value of the Godot property.
typedef double (*ConvertFunc)(double);

double convert_identity(double p_value) {
	return p_value;
}
double convert_ms_to_us(double p_value) {
	return p_value * 1000.0;
}
double convert_percent_to_unit(double p_value) {
	return CLAMP(p_value / 100.0, 0.0, 1.0);
}
double convert_percent_to_db(double p_value) {
	return Math::linear_to_db(MAX(p_value / 100.0, 0.001));
}
double convert_decay_to_db(double p_value) {
	return Math::linear_to_db(CLAMP(p_value, 0.001, 1.0));
}
double convert_millibel_to_unit(double p_value) {
	// Unity's reverb levels are in millibel (1/100 dB).
	return CLAMP(Math::db_to_linear(p_value / 100.0), 0.0, 1.0);
}
double convert_decay_time_to_room_size(double p_value) {
	return CLAMP(p_value / 20.0, 0.05, 1.0);
}
double convert_hf_ratio_to_damping(double p_value) {
	return CLAMP(1.0 - p_value, 0.0, 1.0);
}
double convert_ratio_to_duck_db(double p_value) {
	// Unity's duck volume is a compressor: a ratio of 2 halves what goes over the threshold.
	// Without knowing how loud the trigger is, a trigger 12 dB over the threshold is assumed.
	return -12.0 * (1.0 - 1.0 / MAX(p_value, 1.0));
}

struct ParamMap {
	const char *unity_name;
	const char *godot_property;
	ConvertFunc convert;
	double unity_default;
};

struct EffectMap {
	const char *unity_name;
	const char *godot_class;
	// The conversion is not exact (different model); reported as a warning.
	bool approximate;
	const ParamMap *params;
	int param_count;
};

#define PARAMS(m_name) m_name, (int)(sizeof(m_name) / sizeof(ParamMap))

const ParamMap LOWPASS_PARAMS[] = {
	{ "Cutoff freq", "cutoff_hz", convert_identity, 5000.0 },
};
const ParamMap HIGHPASS_PARAMS[] = {
	{ "Cutoff freq", "cutoff_hz", convert_identity, 5000.0 },
};
const ParamMap ECHO_PARAMS[] = {
	{ "Delay", "tap1_delay_ms", convert_identity, 500.0 },
	{ "Delay", "feedback_delay_ms", convert_identity, 500.0 },
	{ "Decay", "feedback_level_db", convert_decay_to_db, 0.5 },
	{ "Drymix", "dry", convert_percent_to_unit, 100.0 },
	{ "Wetmix", "tap1_level_db", convert_percent_to_db, 100.0 },
};
const ParamMap REVERB_PARAMS[] = {
	{ "Dry Level", "dry", convert_millibel_to_unit, 0.0 },
	{ "Room", "wet", convert_millibel_to_unit, -1000.0 },
	{ "Decay Time", "room_size", convert_decay_time_to_room_size, 1.0 },
	{ "Decay HF Ratio", "damping", convert_hf_ratio_to_damping, 0.5 },
};
const ParamMap COMPRESSOR_PARAMS[] = {
	{ "Threshold", "threshold", convert_identity, 0.0 },
	{ "Attack", "attack_us", convert_ms_to_us, 200.0 },
	{ "Release", "release_ms", convert_identity, 1000.0 },
	{ "Make up gain", "gain", convert_identity, 0.0 },
};
const ParamMap DUCK_PARAMS[] = {
	{ "Threshold", "threshold_db", convert_identity, -10.0 },
	{ "Ratio", "duck_db", convert_ratio_to_duck_db, 2.0 },
	{ "Attack Time", "attack_ms", convert_identity, 100.0 },
	{ "Release Time", "release_ms", convert_identity, 200.0 },
	{ "Knee", "knee_db", convert_identity, 2.5 },
};
const ParamMap PITCH_PARAMS[] = {
	{ "Pitch", "pitch_scale", convert_identity, 1.0 },
};
const ParamMap DISTORTION_PARAMS[] = {
	{ "Level", "drive", convert_identity, 0.5 },
};

const EffectMap EFFECTS[] = {
	{ "Lowpass Simple", "AudioEffectLowPassFilter", false, PARAMS(LOWPASS_PARAMS) },
	{ "Lowpass", "AudioEffectLowPassFilter", false, PARAMS(LOWPASS_PARAMS) },
	{ "Highpass Simple", "AudioEffectHighPassFilter", false, PARAMS(HIGHPASS_PARAMS) },
	{ "Highpass", "AudioEffectHighPassFilter", false, PARAMS(HIGHPASS_PARAMS) },
	{ "Echo", "AudioEffectDelay", true, PARAMS(ECHO_PARAMS) },
	{ "SFX Reverb", "AudioEffectReverb", true, PARAMS(REVERB_PARAMS) },
	{ "Compressor", "AudioEffectCompressor", false, PARAMS(COMPRESSOR_PARAMS) },
	{ "Duck Volume", "AudioEffectDuck", true, PARAMS(DUCK_PARAMS) },
	{ "Pitch Shifter", "AudioEffectPitchShift", false, PARAMS(PITCH_PARAMS) },
	{ "Distortion", "AudioEffectDistortion", false, PARAMS(DISTORTION_PARAMS) },
};

const EffectMap *find_effect(const String &p_unity_name) {
	for (const EffectMap &effect : EFFECTS) {
		if (p_unity_name == effect.unity_name) {
			return &effect;
		}
	}
	return nullptr;
}

String file_id_of(const Variant &p_ref) {
	if (p_ref.get_type() == Variant::DICTIONARY) {
		return itos(UnityYAML::to_int(Dictionary(p_ref).get("fileID", 0)));
	}
	return String();
}

struct GuidTarget {
	String target;
	ConvertFunc convert;
	// The value reaches a script unchanged (a parameter exposed under a name can be set in Unity's units).
	bool identity;
};

struct Builder {
	Dictionary docs; // fileID (String) to the body (Dictionary) of the document.
	HashMap<String, String> doc_types;
	HashMap<String, Vector<GuidTarget>> guid_targets;
	Vector<UnityAudioMixer::Snapshot> snapshots;
	UnityAudioMixer::Result *result = nullptr;
	HashSet<String> used_names;
	// Effect fileID of a Duck Volume (or other Receive) to the bus whose Send effect points at it.
	HashMap<String, String> send_sources;
	struct PendingDuck {
		int bus_index;
		int effect_index;
		String effect_id;
	};
	Vector<PendingDuck> pending_ducks;
	Dictionary start_values;

	Dictionary body(const String &p_id) const {
		return docs.has(p_id) ? Dictionary(docs[p_id]) : Dictionary();
	}

	String unique_name(const String &p_wanted) {
		String name = p_wanted.is_empty() ? String("Group") : p_wanted;
		String attempt = name;
		int n = 2;
		while (used_names.has(attempt)) {
			attempt = name + " " + itos(n++);
		}
		used_names.insert(attempt);
		return attempt;
	}

	double start_value(const String &p_guid, double p_default) const {
		if (start_values.has(p_guid)) {
			return UnityYAML::to_float(start_values[p_guid], p_default);
		}
		return p_default;
	}

	void add_group(const String &p_id, const String &p_parent_name) {
		const Dictionary group = body(p_id);
		const bool is_master = p_parent_name.is_empty();
		String name;
		int bus_index = 0;
		Ref<AudioBusLayout> layout = result->layout;
		if (is_master) {
			name = "Master";
			used_names.insert(name);
		} else {
			name = unique_name(String(group.get("m_Name", "Group")));
			layout->add_bus();
			bus_index = layout->get_bus_count() - 1;
			layout->set_bus_name(bus_index, name);
			layout->set_bus_send(bus_index, p_parent_name);
		}

		result->group_buses[p_id] = name;

		// Volume.
		const String volume_guid = String(group.get("m_Volume", ""));
		if (!volume_guid.is_empty()) {
			layout->set_bus_volume_db(bus_index, start_value(volume_guid, 0.0));
			Vector<GuidTarget> &list = guid_targets[volume_guid];
			list.push_back({ name + "/volume_db", convert_identity, true });
		}
		layout->set_bus_mute(bus_index, UnityYAML::to_int(group.get("m_Mute", 0)) != 0);
		layout->set_bus_solo(bus_index, UnityYAML::to_int(group.get("m_Solo", 0)) != 0);
		layout->set_bus_bypass_effects(bus_index, UnityYAML::to_int(group.get("m_BypassEffects", 0)) != 0);

		// Effects.
		const Array effects = group.get("m_Effects", Array());
		for (const Variant &effect_ref : effects) {
			add_effect(file_id_of(effect_ref), name, bus_index);
		}

		// Child groups.
		const Array children = group.get("m_Children", Array());
		for (const Variant &child_ref : children) {
			add_group(file_id_of(child_ref), name);
		}
	}

	void add_effect(const String &p_id, const String &p_bus_name, int p_bus_index) {
		const Dictionary effect = body(p_id);
		const String unity_name = String(effect.get("m_EffectName", ""));
		Ref<AudioBusLayout> layout = result->layout;

		if (unity_name == "Attenuation") {
			return; // The volume of the group.
		}
		if (unity_name == "Send") {
			const String target = file_id_of(effect.get("m_SendTarget", Variant()));
			if (!target.is_empty() && target != "0") {
				send_sources[target] = p_bus_name;
			}
			result->warnings.push_back(vformat("Group '%s': the Send effect is not converted. A Godot bus sends to one bus, the parent group.", p_bus_name));
			return;
		}
		if (unity_name == "Receive") {
			return; // Pairs with a Send, already reported there.
		}
		const EffectMap *map = find_effect(unity_name);
		if (!map) {
			result->warnings.push_back(vformat("Group '%s': the effect '%s' has no Godot equivalent and was left out.", p_bus_name, unity_name));
			return;
		}
		if (!ClassDB::class_exists(map->godot_class)) {
			result->warnings.push_back(vformat("Group '%s': the effect '%s' needs %s, which this build does not have. Left out.", p_bus_name, unity_name, map->godot_class));
			return;
		}
		Ref<AudioEffect> godot_effect = Ref<AudioEffect>(Object::cast_to<AudioEffect>(ClassDB::instantiate(map->godot_class)));
		if (godot_effect.is_null()) {
			return;
		}
		const int effect_index = layout->get_bus_effect_count(p_bus_index);
		if (map->approximate) {
			result->warnings.push_back(vformat("Group '%s': the effect '%s' was converted to %s with approximate settings. Listen to it and adjust.", p_bus_name, unity_name, map->godot_class));
		}

		// Unity names its effect parameters per effect; each carries a GUID that the snapshots use for its value.
		HashMap<String, String> guid_of_name;
		const Array params = effect.get("m_Parameters", Array());
		for (const Variant &param : params) {
			const Dictionary param_dict = param;
			guid_of_name[String(param_dict.get("m_ParameterName", ""))] = String(param_dict.get("m_GUID", ""));
		}
		for (int i = 0; i < map->param_count; i++) {
			const ParamMap &param = map->params[i];
			const HashMap<String, String>::ConstIterator it = guid_of_name.find(param.unity_name);
			double value = param.unity_default;
			if (it != guid_of_name.end() && !it->value.is_empty()) {
				value = start_value(it->value, param.unity_default);
				const String target = vformat("%s/effect/%d/%s", p_bus_name, effect_index, param.godot_property);
				guid_targets[it->value].push_back({ target, param.convert, param.convert == convert_identity });
			}
			godot_effect->set(param.godot_property, param.convert(value));
		}

		layout->add_bus_effect(p_bus_index, godot_effect);
		layout->set_bus_effect_enabled(p_bus_index, effect_index, UnityYAML::to_int(effect.get("m_Bypass", 0)) == 0);

		if (unity_name == "Duck Volume") {
			pending_ducks.push_back({ p_bus_index, effect_index, p_id });
		}
	}
};

} // namespace

Error UnityAudioMixer::convert_text(const String &p_text, Result &r_result) {
	r_result = Result();
	Vector<UnityYAML::Document> documents;
	Error err = UnityYAML::parse_documents(p_text, documents);
	ERR_FAIL_COND_V_MSG(err != OK, err, "Could not read the Unity mixer file.");

	Builder builder;
	builder.result = &r_result;
	String controller_id;
	for (const UnityYAML::Document &doc : documents) {
		const String id = itos(doc.file_id);
		builder.docs[id] = doc.data;
		builder.doc_types[id] = doc.type_name;
		if (doc.type_name == "AudioMixerController") {
			controller_id = id;
		}
	}
	ERR_FAIL_COND_V_MSG(controller_id.is_empty(), ERR_PARSE_ERROR, "The file has no AudioMixerController, so it is not a Unity mixer.");
	const Dictionary controller = builder.body(controller_id);

	// Snapshots. The one Unity starts with gives the values of the buses.
	const Array snapshot_refs = controller.get("m_Snapshots", Array());
	const String start_id = file_id_of(controller.get("m_StartSnapshot", Variant()));
	for (const Variant &ref : snapshot_refs) {
		const String id = file_id_of(ref);
		if (id == start_id || (builder.start_values.is_empty() && start_id.is_empty())) {
			builder.start_values = Dictionary(builder.body(id).get("m_FloatValues", Dictionary()));
		}
	}

	r_result.layout.instantiate();
	builder.add_group(file_id_of(controller.get("m_MasterGroup", Variant())), String());

	// A Duck Volume listens to the group whose Send effect points at it.
	for (const Builder::PendingDuck &duck : builder.pending_ducks) {
		const HashMap<String, String>::ConstIterator source = builder.send_sources.find(duck.effect_id);
		Ref<AudioEffect> effect = r_result.layout->get_bus_effect(duck.bus_index, duck.effect_index);
		if (source == builder.send_sources.end() || effect.is_null()) {
			r_result.warnings.push_back(vformat("Group '%s': no Send effect points at its Duck Volume, so it has no side chain bus.", r_result.layout->get_bus_name(duck.bus_index)));
			continue;
		}
		effect->set("sidechain", StringName(source->value));
		effect->set("hold_ms", 0.0);
	}

	// Snapshots as lists of targets.
	for (const Variant &ref : snapshot_refs) {
		const Dictionary snapshot = builder.body(file_id_of(ref));
		UnityAudioMixer::Snapshot out;
		out.name = String(snapshot.get("m_Name", "Snapshot"));
		const Dictionary values = snapshot.get("m_FloatValues", Dictionary());
		for (const Variant &key : values.keys()) {
			const String guid = String(key);
			if (!builder.guid_targets.has(guid)) {
				continue;
			}
			const double raw = UnityYAML::to_float(values[key], 0.0);
			for (const GuidTarget &target : builder.guid_targets[guid]) {
				out.values[target.target] = target.convert(raw);
			}
		}
		r_result.snapshots.push_back(out);
	}

	// Exposed parameters. A value that changes its unit on the way (for example a ratio) is not exposed, because a
	// script that sets it in Unity's unit would get it wrong.
	const Array exposed = controller.get("m_ExposedParameters", Array());
	for (const Variant &entry : exposed) {
		const Dictionary param = entry;
		const String guid = String(param.get("guid", ""));
		const String name = String(param.get("name", ""));
		if (!builder.guid_targets.has(guid)) {
			r_result.warnings.push_back(vformat("The exposed parameter '%s' points at a value that has no Godot equivalent.", name));
			continue;
		}
		const Vector<GuidTarget> &targets = builder.guid_targets[guid];
		if (targets.size() != 1 || !targets[0].identity) {
			r_result.warnings.push_back(vformat("The exposed parameter '%s' changes its unit when converted, so it is not exposed. Use the Godot values of the effect instead.", name));
			continue;
		}
		r_result.exposed_parameters[name] = targets[0].target;
	}
	return OK;
}

Error UnityAudioMixer::convert_file(const String &p_path, Result &r_result) {
	String text;
	{
		Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
		ERR_FAIL_COND_V_MSG(file.is_null(), ERR_FILE_CANT_OPEN, vformat("Could not open '%s'.", p_path));
		text = file->get_as_text();
	}
	return convert_text(text, r_result);
}

static Dictionary _mixer_buses(const String &p_path) {
	static HashMap<String, Dictionary> cache;
	static Mutex mutex;
	MutexLock lock(mutex);
	if (!cache.has(p_path)) {
		UnityAudioMixer::Result result;
		if (UnityAudioMixer::convert_file(p_path, result) != OK) {
			cache[p_path] = Dictionary();
		} else {
			cache[p_path] = result.group_buses;
		}
	}
	return cache[p_path];
}

String UnityAudioMixer::get_bus_name(const String &p_path, int64_t p_group_file_id) {
	return String(_mixer_buses(p_path).get(itos(p_group_file_id), ""));
}

bool UnityAudioMixer::has_mixer(const String &p_path) {
	// A converted mixer always has its master group, so an empty table means the file could not be converted.
	return !_mixer_buses(p_path).is_empty();
}
