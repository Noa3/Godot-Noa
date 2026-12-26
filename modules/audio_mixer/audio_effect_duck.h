/**************************************************************************/
/*  audio_effect_duck.h                                                   */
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

#include "servers/audio/audio_effect.h"

class AudioEffectDuck;

// The gain of the duck effect. Kept apart from the audio buses so that it can be tested sample by sample.
struct AudioDuckState {
	float detector = 0.0f; // Level of the side chain signal (linear).
	float gain_db = 0.0f; // Gain that is applied now, 0 or less.
	float held_amount = 0.0f; // How much the signal asked for ducking (0 to 1), kept for the hold time.
	int hold_left = 0; // Samples until the held amount may fall.

	struct Settings {
		float threshold_db = -30.0f;
		float duck_db = -12.0f;
		float knee_db = 6.0f;
		float attack_ms = 20.0f;
		float hold_ms = 100.0f;
		float release_ms = 600.0f;
		float sample_rate = 44100.0f;
	};

	// Reads p_trigger (what the loud bus plays) and writes p_src with the gain of the duck applied to p_dst.
	// p_trigger can be null, then the gain goes back to 0 dB.
	void process(const Settings &p_settings, const AudioFrame *p_src, const AudioFrame *p_trigger, AudioFrame *p_dst, int p_frame_count);
};

class AudioEffectDuckInstance : public AudioEffectInstance {
	GDCLASS(AudioEffectDuckInstance, AudioEffectInstance);
	friend class AudioEffectDuck;

	Ref<AudioEffectDuck> base;
	AudioDuckState state;
	int current_channel = -1;

public:
	virtual void set_current_channel(int p_channel) override { current_channel = p_channel; }
	virtual void process(const AudioFrame *p_src_frames, AudioFrame *p_dst_frames, int p_frame_count) override;
};

// Makes the bus quieter while another bus (the side chain) is loud, for example music under speech.
class AudioEffectDuck : public AudioEffect {
	GDCLASS(AudioEffectDuck, AudioEffect);
	friend class AudioEffectDuckInstance;

	StringName sidechain;
	float threshold_db = -30.0f;
	float duck_db = -12.0f;
	float knee_db = 6.0f;
	float attack_ms = 20.0f;
	float hold_ms = 100.0f;
	float release_ms = 600.0f;

protected:
	static void _bind_methods();

public:
	virtual Ref<AudioEffectInstance> instantiate() override;

	void set_sidechain(const StringName &p_sidechain);
	StringName get_sidechain() const;
	void set_threshold_db(float p_threshold_db);
	float get_threshold_db() const;
	void set_duck_db(float p_duck_db);
	float get_duck_db() const;
	void set_knee_db(float p_knee_db);
	float get_knee_db() const;
	void set_attack_ms(float p_attack_ms);
	float get_attack_ms() const;
	void set_hold_ms(float p_hold_ms);
	float get_hold_ms() const;
	void set_release_ms(float p_release_ms);
	float get_release_ms() const;
};
