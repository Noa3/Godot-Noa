/**************************************************************************/
/*  test_audio_mixer.h                                                    */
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

#include "../audio_effect_duck.h"
#include "../audio_mixer.h"
#include "../audio_mixer_snapshot.h"

#include "servers/audio/audio_server.h"
#include "servers/audio/effects/audio_effect_filter.h"
#include "tests/test_macros.h"

namespace TestAudioMixer {

// Two buses next to Master: "Music" with a low-pass filter, "Voice" without effects.
struct MixerFixture {
	AudioServer *server = AudioServer::get_singleton();
	Ref<AudioBusLayout> saved;

	MixerFixture() {
		saved = server->generate_bus_layout();
		server->set_bus_count(1);
		server->set_bus_volume_db(0, 0.0f);
		server->add_bus();
		server->set_bus_name(1, "Music");
		server->add_bus();
		server->set_bus_name(2, "Voice");
		Ref<AudioEffectLowPassFilter> filter;
		filter.instantiate();
		filter->set_cutoff(20000.0f);
		server->add_bus_effect(1, filter);
	}
	~MixerFixture() {
		AudioMixer::get_singleton()->stop_transitions();
		server->set_bus_layout(saved);
	}
};

TEST_CASE("[AudioMixer] targets are parsed from text") {
	AudioMixer::Target target;
	CHECK(AudioMixer::parse_target("Music/volume_db", target));
	CHECK(target.kind == AudioMixer::Target::KIND_VOLUME_DB);
	CHECK(target.bus == "Music");
	CHECK(AudioMixer::parse_target("Music/mute", target));
	CHECK(target.kind == AudioMixer::Target::KIND_MUTE);
	CHECK(AudioMixer::parse_target("Music/bypass", target));
	CHECK(target.kind == AudioMixer::Target::KIND_BYPASS);
	CHECK(AudioMixer::parse_target("Music/effect/2/enabled", target));
	CHECK(target.kind == AudioMixer::Target::KIND_EFFECT_ENABLED);
	CHECK(target.effect == 2);
	CHECK(AudioMixer::parse_target("Music/effect/0/cutoff_hz", target));
	CHECK(target.kind == AudioMixer::Target::KIND_EFFECT_PROPERTY);
	CHECK(target.property == StringName("cutoff_hz"));
	// Properties with a slash in their name (the equalizer bands) stay whole.
	CHECK(AudioMixer::parse_target("Music/effect/1/band_db/32_hz", target));
	CHECK(target.effect == 1);
	CHECK(target.property == StringName("band_db/32_hz"));

	CHECK_FALSE(AudioMixer::parse_target("/volume_db", target));
	CHECK_FALSE(AudioMixer::parse_target("Music", target));
	CHECK_FALSE(AudioMixer::parse_target("Music/effect/x/enabled", target));
	CHECK_FALSE(AudioMixer::parse_target("Music/effect/0", target));
	CHECK_FALSE(AudioMixer::parse_target("Music/effect/-1/enabled", target));
}

TEST_CASE("[AudioMixer] numbers fade and everything else switches in the middle") {
	CHECK(double(AudioMixer::blend_values(-10.0, 0.0, 0.25)) == doctest::Approx(-7.5));
	CHECK(double(AudioMixer::blend_values(-10.0, 0.0, 1.0)) == doctest::Approx(0.0));
	CHECK(bool(AudioMixer::blend_values(false, true, 0.49)) == false);
	CHECK(bool(AudioMixer::blend_values(false, true, 0.5)) == true);
	CHECK(int(AudioMixer::blend_values(1, 5, 0.3)) == 1);
	CHECK(int(AudioMixer::blend_values(1, 5, 0.6)) == 5);

	Vector<Variant> values;
	values.push_back(-20.0);
	values.push_back(0.0);
	Vector<double> weights;
	weights.push_back(1.0);
	weights.push_back(3.0);
	CHECK(double(AudioMixer::blend_weighted(values, weights)) == doctest::Approx(-5.0));
}

TEST_CASE("[Audio][AudioMixer] a snapshot is captured and applied") {
	MixerFixture fixture;
	AudioServer *server = fixture.server;
	server->set_bus_volume_db(1, -6.0f);
	server->set_bus_mute(2, true);

	Ref<AudioMixerSnapshot> calm;
	calm.instantiate();
	calm->capture_all();
	CHECK(calm->has_value("Music/volume_db"));
	CHECK(calm->has_value("Music/effect/0/enabled"));
	CHECK(calm->has_value("Music/effect/0/cutoff_hz"));
	CHECK_FALSE(calm->has_value("Music/effect/0/resource_local_to_scene"));
	CHECK(float(calm->get_value("Music/volume_db")) == doctest::Approx(-6.0f));
	CHECK(bool(calm->get_value("Voice/mute")) == true);

	server->set_bus_volume_db(1, 0.0f);
	server->set_bus_mute(2, false);
	calm->apply(0.0);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-6.0f));
	CHECK(server->is_bus_mute(2));
	CHECK_FALSE(AudioMixer::get_singleton()->is_transitioning());
}

TEST_CASE("[Audio][AudioMixer] a transition blends over time") {
	MixerFixture fixture;
	AudioServer *server = fixture.server;
	AudioMixer *mixer = AudioMixer::get_singleton();

	Ref<AudioMixerSnapshot> underwater;
	underwater.instantiate();
	underwater->set_value("Music/volume_db", -12.0);
	underwater->set_value("Music/effect/0/cutoff_hz", 1000.0);
	underwater->set_value("Voice/mute", true);

	mixer->transition_to_snapshot(underwater, 2.0);
	CHECK(mixer->is_transitioning());
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(0.0f));

	mixer->process(0.5);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-3.0f));
	Ref<AudioEffectLowPassFilter> filter = server->get_bus_effect(1, 0);
	CHECK(filter->get_cutoff() == doctest::Approx(20000.0f + (1000.0f - 20000.0f) * 0.25f));
	CHECK_FALSE(server->is_bus_mute(2));

	mixer->process(0.6);
	CHECK(server->is_bus_mute(2)); // Switches past the middle.

	mixer->process(5.0);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-12.0f));
	CHECK(filter->get_cutoff() == doctest::Approx(1000.0f));
	CHECK_FALSE(mixer->is_transitioning());
}

TEST_CASE("[Audio][AudioMixer] several snapshots are mixed by weight") {
	MixerFixture fixture;
	AudioMixer *mixer = AudioMixer::get_singleton();

	Ref<AudioMixerSnapshot> quiet;
	quiet.instantiate();
	quiet->set_value("Music/volume_db", -20.0);
	Ref<AudioMixerSnapshot> loud;
	loud.instantiate();
	loud->set_value("Music/volume_db", 0.0);
	loud->set_value("Voice/volume_db", -4.0);

	TypedArray<AudioMixerSnapshot> snapshots;
	snapshots.push_back(quiet);
	snapshots.push_back(loud);
	PackedFloat32Array weights;
	weights.push_back(1.0f);
	weights.push_back(3.0f);
	mixer->transition_to_snapshots(snapshots, weights, 0.0);
	CHECK(fixture.server->get_bus_volume_db(1) == doctest::Approx(-5.0f));
	// A value only one snapshot has is not pulled towards zero by the other snapshot.
	CHECK(fixture.server->get_bus_volume_db(2) == doctest::Approx(-4.0f));
}

TEST_CASE("[Audio][AudioMixer] parameters work by name and keep snapshots away until cleared") {
	MixerFixture fixture;
	AudioServer *server = fixture.server;
	AudioMixer *mixer = AudioMixer::get_singleton();

	mixer->expose_parameter("MusicVolume", "Music/volume_db");
	CHECK(mixer->has_parameter("MusicVolume"));
	CHECK_FALSE(mixer->has_parameter("Other"));
	CHECK(mixer->get_parameter_names().has("MusicVolume"));

	CHECK(mixer->set_parameter("MusicVolume", -9.0));
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-9.0f));
	CHECK(float(mixer->get_parameter("MusicVolume")) == doctest::Approx(-9.0f));

	Ref<AudioMixerSnapshot> snapshot;
	snapshot.instantiate();
	snapshot->set_value("Music/volume_db", -30.0);
	snapshot->set_value("Voice/volume_db", -30.0);
	mixer->transition_to_snapshot(snapshot, 0.0);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-9.0f)); // Script wins.
	CHECK(server->get_bus_volume_db(2) == doctest::Approx(-30.0f));

	mixer->clear_parameter("MusicVolume");
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-30.0f)); // Back to what the snapshot wants.

	CHECK(mixer->tween_parameter("MusicVolume", -2.0, 1.0));
	mixer->process(0.5);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-16.0f));
	mixer->process(0.5);
	CHECK(server->get_bus_volume_db(1) == doctest::Approx(-2.0f));

	mixer->remove_exposed_parameter("MusicVolume");
	CHECK_FALSE(mixer->has_parameter("MusicVolume"));
}

TEST_CASE("[Audio][AudioMixer] unknown buses and effects are skipped without harm") {
	MixerFixture fixture;
	AudioMixer *mixer = AudioMixer::get_singleton();

	Ref<AudioMixerSnapshot> snapshot;
	snapshot.instantiate();
	snapshot->set_value("Gone/volume_db", -3.0);
	snapshot->set_value("Voice/effect/4/enabled", false);
	snapshot->set_value("Voice/volume_db", -3.0);
	mixer->transition_to_snapshot(snapshot, 0.0);
	CHECK(fixture.server->get_bus_volume_db(2) == doctest::Approx(-3.0f));
	CHECK_FALSE(AudioMixer::write_target("Gone/volume_db", -1.0));
	CHECK_FALSE(AudioMixer::write_target("Music/volume_db", "loud"));
}

// Renders `frames` of constant music (0.5) with a trigger that is 0.5 (-6 dB) while on, and returns the
// output level in dB relative to the music at the end of each block.
static float render_gain_db(AudioDuckState &p_state, const AudioDuckState::Settings &p_settings, float p_trigger, int p_frames) {
	Vector<AudioFrame> music;
	Vector<AudioFrame> trigger;
	Vector<AudioFrame> out;
	music.resize(p_frames);
	trigger.resize(p_frames);
	out.resize(p_frames);
	for (int i = 0; i < p_frames; i++) {
		music.write[i] = AudioFrame(0.5f, -0.5f);
		trigger.write[i] = AudioFrame(p_trigger, p_trigger);
	}
	p_state.process(p_settings, music.ptr(), p_trigger >= 0.0f ? trigger.ptr() : nullptr, out.ptrw(), p_frames);
	return Math::linear_to_db(out[p_frames - 1].left / 0.5f);
}

TEST_CASE("[AudioEffectDuck] a loud side chain lowers the signal by the set amount") {
	AudioDuckState state;
	AudioDuckState::Settings settings; // -30 dB threshold, -12 dB duck, 20 ms attack, 100 ms hold, 600 ms release.

	CHECK(render_gain_db(state, settings, 0.0f, 4410) == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));

	// Half way through the attack (time constant 20 ms) the gain is a little over 63 % of the way.
	const float during_attack = render_gain_db(state, settings, 0.5f, 882);
	CHECK(during_attack < -6.0f);
	CHECK(during_attack > -11.0f);

	CHECK(render_gain_db(state, settings, 0.5f, 44100) == doctest::Approx(-12.0f).epsilon(0.01));
}

TEST_CASE("[AudioEffectDuck] the signal returns after the hold and release times") {
	AudioDuckState state;
	AudioDuckState::Settings settings;
	render_gain_db(state, settings, 0.5f, 44100);

	// 50 ms after the side chain ended (the detector forgets in 10 ms, hold is 100 ms): still fully ducked.
	CHECK(render_gain_db(state, settings, 0.0f, 2205) == doctest::Approx(-12.0f).epsilon(0.02));
	// Hold (100 ms) + one release time (600 ms) after the end: back about 63 % of the way.
	const float after_one_release = render_gain_db(state, settings, 0.0f, int(0.65f * 44100));
	CHECK(after_one_release == doctest::Approx(-12.0f * 0.368f).epsilon(0.1));
	// A long time later: back to normal.
	CHECK(render_gain_db(state, settings, 0.0f, 5 * 44100) == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
}

TEST_CASE("[AudioEffectDuck] a quiet side chain and no side chain do nothing") {
	AudioDuckState::Settings settings;
	{
		AudioDuckState state;
		// 0.001 is -60 dB, far below the -30 dB threshold and its knee.
		CHECK(render_gain_db(state, settings, 0.001f, 44100) == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
	}
	{
		AudioDuckState state;
		render_gain_db(state, settings, 0.5f, 44100);
		// Trigger bus removed: the gain goes back to 0 dB.
		CHECK(render_gain_db(state, settings, -1.0f, 5 * 44100) == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
	}
	{
		AudioDuckState state;
		settings.duck_db = 0.0f;
		CHECK(render_gain_db(state, settings, 0.5f, 44100) == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
	}
}

TEST_CASE("[AudioEffectDuck] the knee makes the ducking set in gradually") {
	AudioDuckState::Settings settings;
	settings.threshold_db = -20.0f;
	settings.knee_db = 10.0f;
	settings.attack_ms = 0.0f;
	settings.hold_ms = 0.0f;
	// Trigger level of -20 dB (0.1): in the middle of the knee, smoothstep 0.5, so half of -12 dB.
	// (The detector only follows the peak, a constant signal is its own peak.)
	{
		AudioDuckState state;
		CHECK(render_gain_db(state, settings, 0.1f, 4410) == doctest::Approx(-6.0f).epsilon(0.02));
	}
	// -30 dB (0.0316) is at the lower end of the knee: no ducking. -10 dB (0.316) at the upper end: all of it.
	{
		AudioDuckState state;
		CHECK(render_gain_db(state, settings, 0.0316f, 4410) == doctest::Approx(0.0f).epsilon(0.05).scale(1.0));
	}
	{
		AudioDuckState state;
		CHECK(render_gain_db(state, settings, 0.316f, 4410) == doctest::Approx(-12.0f).epsilon(0.01));
	}
}

TEST_CASE("[Audio][AudioEffectDuck] settings reach the effect and snapshots can fade them") {
	MixerFixture fixture;
	AudioServer *server = fixture.server;
	Ref<AudioEffectDuck> duck;
	duck.instantiate();
	duck->set_sidechain("Voice");
	duck->set_duck_db(-20.0f);
	server->add_bus_effect(2, duck);
	CHECK(server->get_bus_effect(2, 0)->get("sidechain") == Variant(StringName("Voice")));

	Ref<AudioMixerSnapshot> snapshot;
	snapshot.instantiate();
	snapshot->capture_bus("Voice");
	CHECK(snapshot->has_value("Voice/effect/0/duck_db"));

	AudioMixer *mixer = AudioMixer::get_singleton();
	mixer->expose_parameter("DuckAmount", "Voice/effect/0/duck_db");
	mixer->tween_parameter("DuckAmount", -6.0, 2.0);
	mixer->process(1.0);
	CHECK(duck->get_duck_db() == doctest::Approx(-13.0f));
	mixer->process(1.0);
	CHECK(duck->get_duck_db() == doctest::Approx(-6.0f));
	mixer->remove_exposed_parameter("DuckAmount");
}

TEST_CASE("[AudioEffectDuck] can be set up without an audio server") {
	// Tools and importers create effects where no audio server runs (when this case runs alone, there is none).
	Ref<AudioEffectDuck> duck;
	duck.instantiate();
	duck->set_sidechain("Voice");
	duck->set_threshold_db(-20.0f);
	duck->set_duck_db(-9.0f);
	duck->set("knee_db", 3.0f);
	duck->set("sidechain", StringName("Other"));
	CHECK(duck->get_sidechain() == StringName("Other"));
	CHECK(duck->get_threshold_db() == doctest::Approx(-20.0f));
	CHECK(duck->get_duck_db() == doctest::Approx(-9.0f));
	CHECK(duck->get_knee_db() == doctest::Approx(3.0f));
}

} // namespace TestAudioMixer
