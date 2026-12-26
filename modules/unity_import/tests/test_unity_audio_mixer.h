/**************************************************************************/
/*  test_unity_audio_mixer.h                                              */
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

#include "../unity_audio_mixer.h"

#include "core/object/class_db.h"
#include "servers/audio/effects/audio_effect_filter.h"
#include "tests/test_macros.h"

namespace TestUnityAudioMixer {

// A small mixer written by hand in the layout of Unity's text serialization: Master with the groups Music and
// Voice, a low-pass on Music, a Duck Volume on Music that listens to Voice, and two snapshots.
static const char *MIXER_TEXT =
		"%YAML 1.1\n"
		"%TAG !u! tag:unity3d.com,2011:\n"
		"--- !u!241 &24100000\n"
		"AudioMixerController:\n"
		"  m_ObjectHideFlags: 0\n"
		"  m_Name: Main\n"
		"  m_MasterGroup: {fileID: 243000001}\n"
		"  m_Snapshots:\n"
		"  - {fileID: 245000001}\n"
		"  - {fileID: 245000002}\n"
		"  m_StartSnapshot: {fileID: 245000001}\n"
		"  m_ExposedParameters:\n"
		"  - guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa01\n"
		"    name: MusicVolume\n"
		"  - guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa02\n"
		"    name: MusicCutoff\n"
		"  - guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa03\n"
		"    name: DuckRatio\n"
		"--- !u!243 &243000001\n"
		"AudioMixerGroupController:\n"
		"  m_Name: Master\n"
		"  m_Volume: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa00\n"
		"  m_Children:\n"
		"  - {fileID: 243000002}\n"
		"  - {fileID: 243000003}\n"
		"  m_Effects:\n"
		"  - {fileID: 244000001}\n"
		"  m_Mute: 0\n"
		"  m_Solo: 0\n"
		"  m_BypassEffects: 0\n"
		"--- !u!243 &243000002\n"
		"AudioMixerGroupController:\n"
		"  m_Name: Music\n"
		"  m_Volume: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa01\n"
		"  m_Children: []\n"
		"  m_Effects:\n"
		"  - {fileID: 244000002}\n"
		"  - {fileID: 244000003}\n"
		"  - {fileID: 244000004}\n"
		"  m_Mute: 0\n"
		"  m_Solo: 0\n"
		"  m_BypassEffects: 0\n"
		"--- !u!243 &243000003\n"
		"AudioMixerGroupController:\n"
		"  m_Name: Voice\n"
		"  m_Volume: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa10\n"
		"  m_Children: []\n"
		"  m_Effects:\n"
		"  - {fileID: 244000005}\n"
		"  - {fileID: 244000006}\n"
		"  m_Mute: 1\n"
		"  m_Solo: 0\n"
		"  m_BypassEffects: 0\n"
		"--- !u!244 &244000001\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Attenuation\n"
		"  m_Parameters: []\n"
		"--- !u!244 &244000002\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Attenuation\n"
		"  m_Parameters: []\n"
		"--- !u!244 &244000003\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Lowpass Simple\n"
		"  m_Bypass: 0\n"
		"  m_Parameters:\n"
		"  - m_ParameterName: Cutoff freq\n"
		"    m_GUID: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa02\n"
		"--- !u!244 &244000004\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Duck Volume\n"
		"  m_Bypass: 0\n"
		"  m_Parameters:\n"
		"  - m_ParameterName: Threshold\n"
		"    m_GUID: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa05\n"
		"  - m_ParameterName: Ratio\n"
		"    m_GUID: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa03\n"
		"--- !u!244 &244000005\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Attenuation\n"
		"  m_Parameters: []\n"
		"--- !u!244 &244000006\n"
		"AudioMixerEffectController:\n"
		"  m_EffectName: Send\n"
		"  m_SendTarget: {fileID: 244000004}\n"
		"  m_Parameters: []\n"
		"--- !u!245 &245000001\n"
		"AudioMixerSnapshotController:\n"
		"  m_Name: Snapshot\n"
		"  m_FloatValues:\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa00: 0\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa01: -6.5\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa10: -3\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa02: 8000\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa03: 4\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa05: -20\n"
		"--- !u!245 &245000002\n"
		"AudioMixerSnapshotController:\n"
		"  m_Name: Underwater\n"
		"  m_FloatValues:\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa01: -18\n"
		"    aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa02: 500\n";

TEST_CASE("[Audio][UnityAudioMixer] groups become buses with parents as sends") {
	UnityAudioMixer::Result result;
	REQUIRE(UnityAudioMixer::convert_text(MIXER_TEXT, result) == OK);
	const Ref<AudioBusLayout> layout = result.layout;
	REQUIRE(layout.is_valid());
	REQUIRE(layout->get_bus_count() == 3);
	CHECK(layout->get_bus_name(0) == "Master");
	CHECK(layout->get_bus_name(1) == "Music");
	CHECK(layout->get_bus_name(2) == "Voice");
	CHECK(layout->get_bus_send(1) == StringName("Master"));
	CHECK(layout->get_bus_send(2) == StringName("Master"));
	// Volumes come from the snapshot Unity starts with.
	CHECK(layout->get_bus_volume_db(1) == doctest::Approx(-6.5f));
	CHECK(layout->get_bus_volume_db(2) == doctest::Approx(-3.0f));
	CHECK(layout->is_bus_mute(2));
	CHECK_FALSE(layout->is_bus_mute(1));

	CHECK(String(result.group_buses["243000002"]) == "Music");
	CHECK(String(result.group_buses["243000001"]) == "Master");
}

TEST_CASE("[Audio][UnityAudioMixer] effects are converted with their values") {
	UnityAudioMixer::Result result;
	REQUIRE(UnityAudioMixer::convert_text(MIXER_TEXT, result) == OK);
	const Ref<AudioBusLayout> layout = result.layout;
	REQUIRE(layout->get_bus_effect_count(1) >= 1);
	Ref<AudioEffectLowPassFilter> low_pass = layout->get_bus_effect(1, 0);
	REQUIRE(low_pass.is_valid());
	CHECK(low_pass->get_cutoff() == doctest::Approx(8000.0f));

	if (ClassDB::class_exists("AudioEffectDuck")) {
		REQUIRE(layout->get_bus_effect_count(1) == 2);
		Ref<AudioEffect> duck = layout->get_bus_effect(1, 1);
		CHECK(float(duck->get("threshold_db")) == doctest::Approx(-20.0f));
		// Ratio 4: three quarters of the assumed 12 dB are taken away.
		CHECK(float(duck->get("duck_db")) == doctest::Approx(-9.0f));
		// Voice has a Send that points at the Duck Volume of Music.
		CHECK(StringName(duck->get("sidechain")) == StringName("Voice"));
	}
	// The Send effect of Voice is not converted and says so.
	bool send_warning = false;
	for (const String &warning : result.warnings) {
		if (warning.contains("Send effect")) {
			send_warning = true;
		}
	}
	CHECK(send_warning);
}

TEST_CASE("[Audio][UnityAudioMixer] snapshots and exposed parameters become mixer targets") {
	UnityAudioMixer::Result result;
	REQUIRE(UnityAudioMixer::convert_text(MIXER_TEXT, result) == OK);
	REQUIRE(result.snapshots.size() == 2);
	CHECK(result.snapshots[0].name == "Snapshot");
	CHECK(result.snapshots[1].name == "Underwater");
	const Dictionary underwater = result.snapshots[1].values;
	CHECK(float(underwater["Music/volume_db"]) == doctest::Approx(-18.0f));
	CHECK(float(underwater["Music/effect/0/cutoff_hz"]) == doctest::Approx(500.0f));
	CHECK_FALSE(underwater.has("Voice/volume_db")); // The snapshot does not set it.

	// Volume and cutoff keep their unit, so they can be set by name. The duck ratio changes its unit, so it is not exposed.
	CHECK(String(result.exposed_parameters["MusicVolume"]) == "Music/volume_db");
	CHECK(String(result.exposed_parameters["MusicCutoff"]) == "Music/effect/0/cutoff_hz");
	CHECK_FALSE(result.exposed_parameters.has("DuckRatio"));
}

TEST_CASE("[Audio][UnityAudioMixer] the bus of a group is found by its file id") {
	UnityAudioMixer::Result result;
	REQUIRE(UnityAudioMixer::convert_text(MIXER_TEXT, result) == OK);
	CHECK(String(result.group_buses["243000003"]) == "Voice");
}

TEST_CASE("[Audio][UnityAudioMixer] a file that is no mixer is refused") {
	UnityAudioMixer::Result result;
	ERR_PRINT_OFF;
	CHECK(UnityAudioMixer::convert_text("--- !u!1 &100\nGameObject:\n  m_Name: A\n", result) != OK);
	ERR_PRINT_ON;
}

} // namespace TestUnityAudioMixer
