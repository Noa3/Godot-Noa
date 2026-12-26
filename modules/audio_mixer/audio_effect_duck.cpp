/**************************************************************************/
/*  audio_effect_duck.cpp                                                 */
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

#include "audio_effect_duck.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "servers/audio/audio_server.h"

static float _time_coefficient(float p_ms, float p_sample_rate) {
	const float samples = MAX(p_ms, 0.0f) * 0.001f * p_sample_rate;
	return samples < 1.0f ? 0.0f : Math::exp(-1.0f / samples);
}

void AudioDuckState::process(const Settings &p_settings, const AudioFrame *p_src, const AudioFrame *p_trigger, AudioFrame *p_dst, int p_frame_count) {
	const float attack = _time_coefficient(p_settings.attack_ms, p_settings.sample_rate);
	const float release = _time_coefficient(p_settings.release_ms, p_settings.sample_rate);
	// The detector forgets in 10 ms, so that the rounded wave of a tone does not make the gain flutter.
	const float forget = _time_coefficient(10.0f, p_settings.sample_rate);
	const int hold_samples = int(MAX(p_settings.hold_ms, 0.0f) * 0.001f * p_settings.sample_rate);
	const float knee = MAX(p_settings.knee_db, 0.0f);
	const float low = p_settings.threshold_db - knee * 0.5f;
	const float duck = MIN(p_settings.duck_db, 0.0f);

	for (int i = 0; i < p_frame_count; i++) {
		float amount = 0.0f;
		if (p_trigger) {
			const float peak = MAX(Math::abs(p_trigger[i].left), Math::abs(p_trigger[i].right));
			detector = peak > detector ? peak : peak + forget * (detector - peak);
			if (detector > 1e-7f) {
				const float level_db = Math::linear_to_db(detector);
				if (knee > 0.0f) {
					const float x = CLAMP((level_db - low) / knee, 0.0f, 1.0f);
					amount = x * x * (3.0f - 2.0f * x);
				} else {
					amount = level_db > p_settings.threshold_db ? 1.0f : 0.0f;
				}
			}
		}

		if (amount >= held_amount) {
			held_amount = amount;
			hold_left = hold_samples;
		} else if (hold_left > 0) {
			hold_left--;
		} else {
			held_amount = amount;
		}

		const float target_db = duck * held_amount;
		const float coefficient = target_db < gain_db ? attack : release;
		gain_db = target_db + coefficient * (gain_db - target_db);

		p_dst[i] = p_src[i] * Math::db_to_linear(gain_db);
	}
}

void AudioEffectDuckInstance::process(const AudioFrame *p_src_frames, AudioFrame *p_dst_frames, int p_frame_count) {
	AudioServer *server = AudioServer::get_singleton();
	const AudioFrame *trigger = nullptr;
	if (base->sidechain != StringName() && current_channel != -1) {
		// thread_find_bus_index() answers 0 (Master) for a name it does not know.
		const int bus = server->thread_find_bus_index(base->sidechain);
		if (bus > 0 || base->sidechain == SNAME("Master")) {
			trigger = server->thread_get_channel_mix_buffer(bus, current_channel);
		}
	}

	AudioDuckState::Settings settings;
	settings.threshold_db = base->threshold_db;
	settings.duck_db = base->duck_db;
	settings.knee_db = base->knee_db;
	settings.attack_ms = base->attack_ms;
	settings.hold_ms = base->hold_ms;
	settings.release_ms = base->release_ms;
	settings.sample_rate = server->get_mix_rate();
	state.process(settings, p_src_frames, trigger, p_dst_frames, p_frame_count);
}

Ref<AudioEffectInstance> AudioEffectDuck::instantiate() {
	Ref<AudioEffectDuckInstance> instance;
	instance.instantiate();
	instance->base = Ref<AudioEffectDuck>(this);
	return instance;
}

// Like the other effects, plain numbers are set without locking the audio server (a float is read as a whole by
// the audio thread). The side chain name is a StringName and is guarded. The server may not exist (tests, tools).
#define DUCK_SETTER(m_name, m_member) \
	void AudioEffectDuck::set_##m_name(float p_value) { \
		m_member = p_value; \
	} \
	float AudioEffectDuck::get_##m_name() const { \
		return m_member; \
	}

DUCK_SETTER(threshold_db, threshold_db)
DUCK_SETTER(duck_db, duck_db)
DUCK_SETTER(knee_db, knee_db)
DUCK_SETTER(attack_ms, attack_ms)
DUCK_SETTER(hold_ms, hold_ms)
DUCK_SETTER(release_ms, release_ms)

void AudioEffectDuck::set_sidechain(const StringName &p_sidechain) {
	AudioServer *server = AudioServer::get_singleton();
	if (server) {
		server->lock();
	}
	sidechain = p_sidechain;
	if (server) {
		server->unlock();
	}
}

StringName AudioEffectDuck::get_sidechain() const {
	return sidechain;
}

void AudioEffectDuck::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_sidechain", "sidechain"), &AudioEffectDuck::set_sidechain);
	ClassDB::bind_method(D_METHOD("get_sidechain"), &AudioEffectDuck::get_sidechain);
	ClassDB::bind_method(D_METHOD("set_threshold_db", "threshold_db"), &AudioEffectDuck::set_threshold_db);
	ClassDB::bind_method(D_METHOD("get_threshold_db"), &AudioEffectDuck::get_threshold_db);
	ClassDB::bind_method(D_METHOD("set_duck_db", "duck_db"), &AudioEffectDuck::set_duck_db);
	ClassDB::bind_method(D_METHOD("get_duck_db"), &AudioEffectDuck::get_duck_db);
	ClassDB::bind_method(D_METHOD("set_knee_db", "knee_db"), &AudioEffectDuck::set_knee_db);
	ClassDB::bind_method(D_METHOD("get_knee_db"), &AudioEffectDuck::get_knee_db);
	ClassDB::bind_method(D_METHOD("set_attack_ms", "attack_ms"), &AudioEffectDuck::set_attack_ms);
	ClassDB::bind_method(D_METHOD("get_attack_ms"), &AudioEffectDuck::get_attack_ms);
	ClassDB::bind_method(D_METHOD("set_hold_ms", "hold_ms"), &AudioEffectDuck::set_hold_ms);
	ClassDB::bind_method(D_METHOD("get_hold_ms"), &AudioEffectDuck::get_hold_ms);
	ClassDB::bind_method(D_METHOD("set_release_ms", "release_ms"), &AudioEffectDuck::set_release_ms);
	ClassDB::bind_method(D_METHOD("get_release_ms"), &AudioEffectDuck::get_release_ms);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "sidechain", PROPERTY_HINT_AUDIO_BUS), "set_sidechain", "get_sidechain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "threshold_db", PROPERTY_HINT_RANGE, "-60,0,0.1,suffix:dB"), "set_threshold_db", "get_threshold_db");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duck_db", PROPERTY_HINT_RANGE, "-60,0,0.1,suffix:dB"), "set_duck_db", "get_duck_db");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "knee_db", PROPERTY_HINT_RANGE, "0,24,0.1,suffix:dB"), "set_knee_db", "get_knee_db");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "attack_ms", PROPERTY_HINT_RANGE, "0,1000,1,suffix:ms"), "set_attack_ms", "get_attack_ms");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hold_ms", PROPERTY_HINT_RANGE, "0,2000,1,suffix:ms"), "set_hold_ms", "get_hold_ms");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "release_ms", PROPERTY_HINT_RANGE, "0,5000,1,suffix:ms"), "set_release_ms", "get_release_ms");
}
