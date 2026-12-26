/**************************************************************************/
/*  test_audio_bus_meters.cpp                                             */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_bus_meters)

#ifdef TOOLS_ENABLED
#ifdef DEBUG_ENABLED

#include "editor/audio/audio_bus_meter_debugger.h"
#include "scene/debugger/audio_bus_debugger.h"
#include "servers/audio/audio_server.h"

namespace TestAudioBusMeters {

TEST_CASE("[Audio][AudioBusMeters] a silent mixer reports the floor level for every channel") {
	AudioServer *server = AudioServer::get_singleton();
	Ref<AudioBusLayout> saved = server->generate_bus_layout();
	server->set_bus_count(1);
	server->add_bus();
	server->set_bus_name(1, "Music");

	bool silent = false;
	const Array buses = AudioBusDebugger::make_meters(silent);
	CHECK(silent);
	REQUIRE(buses.size() == 2);
	const Array music = buses[1];
	CHECK(String(music[0]) == "Music");
	const PackedFloat32Array peaks = music[1];
	CHECK(peaks.size() == 2 * server->get_bus_channels(1));
	CHECK(peaks[0] == doctest::Approx(-100.0f));
	CHECK(peaks[1] == doctest::Approx(-100.0f));

	server->set_bus_layout(saved);
}

TEST_CASE("[Audio][AudioBusMeters] an active channel without sound still counts as silent") {
	AudioServer *server = AudioServer::get_singleton();
	Ref<AudioBusLayout> saved = server->generate_bus_layout();
	server->set_bus_count(1);
	server->add_bus();
	server->set_bus_name(1, "Music");

	// Asking for the buffer of a channel makes the mixer treat it as used and active (a stream is playing).
	server->thread_get_channel_mix_buffer(1, 0);
	bool silent = false;
	const Array buses = AudioBusDebugger::make_meters(silent);
	CHECK(silent);
	CHECK(buses.size() == 2);

	server->set_bus_layout(saved);
}

TEST_CASE("[AudioBusMeters] the editor finds the levels the game sent, until they get old") {
	Array music = { "Music", PackedFloat32Array({ -12.0f, -9.5f, -30.0f, -31.0f }) };
	Array sfx = { "SFX", PackedFloat32Array({ -100.0f, -100.0f }) };
	Array buses = { music, sfx };

	AudioBusMeters meters;
	float left = 0.0f;
	float right = 0.0f;
	CHECK_FALSE(meters.get_peak("Music", 0, left, right, 1000));

	meters.set_meters(buses, 1000);
	CHECK(meters.get_peak("Music", 0, left, right, 2000));
	CHECK(left == doctest::Approx(-12.0f));
	CHECK(right == doctest::Approx(-9.5f));
	CHECK(meters.get_peak("Music", 1, left, right, 2000));
	CHECK(left == doctest::Approx(-30.0f));
	CHECK(right == doctest::Approx(-31.0f));
	CHECK(meters.get_peak("SFX", 0, left, right, 2000));
	CHECK(left == doctest::Approx(-100.0f));

	// Unknown bus or channel: the caller falls back to its own meters.
	CHECK_FALSE(meters.get_peak("Voice", 0, left, right, 2000));
	CHECK_FALSE(meters.get_peak("SFX", 1, left, right, 2000));
	// The game went quiet and stopped sending.
	CHECK_FALSE(meters.get_peak("Music", 0, left, right, 1000 + AudioBusMeters::FRESH_USEC + 1));

	meters.clear();
	CHECK_FALSE(meters.get_peak("Music", 0, left, right, 2000));
}

} // namespace TestAudioBusMeters

#endif // DEBUG_ENABLED
#endif // TOOLS_ENABLED
