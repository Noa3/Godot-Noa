/**************************************************************************/
/*  test_audio_channel_map.cpp                                            */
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

TEST_FORCE_LINK(test_audio_channel_map)

#include "servers/audio/audio_channel_map.h"

namespace TestAudioChannelMap {

typedef AudioChannelMap ACM;

// The device channel that gets this Godot channel with full gain, or -1.
static int _device_channel_of(const ACM::Map &p_map, ACM::GodotChannel p_channel) {
	for (int d = 0; d < p_map.device_channels; d++) {
		if (p_map.gains[d][p_channel] == 1.0f) {
			return d;
		}
	}
	return -1;
}

TEST_SUITE("[AudioChannelMap]") {
	TEST_CASE("[AudioChannelMap] Standard layouts pass through unchanged") {
		const ACM::Map stereo = ACM::build(0, 2);
		CHECK(stereo.godot_channels == 2);
		CHECK(stereo.identity);

		const ACM::Map surround_51 = ACM::build(0x3F, 6);
		CHECK(surround_51.godot_channels == 6);
		CHECK(surround_51.identity);

		// 5.1 with side speakers instead of back speakers: same channels, same order.
		const ACM::Map surround_51_side = ACM::build(ACM::MASK_FRONT_LEFT | ACM::MASK_FRONT_RIGHT | ACM::MASK_FRONT_CENTER | ACM::MASK_LFE | ACM::MASK_SIDE_LEFT | ACM::MASK_SIDE_RIGHT, 6);
		CHECK(surround_51_side.godot_channels == 6);
		CHECK(surround_51_side.identity);

		const ACM::Map surround_71 = ACM::build(0x63F, 8);
		CHECK(surround_71.godot_channels == 8);
		CHECK(surround_71.identity);
	}

	TEST_CASE("[AudioChannelMap] Quad has no center and no LFE speaker") {
		const ACM::Map quad = ACM::build(0x33, 4);
		CHECK(quad.godot_channels == 6);
		CHECK_FALSE(quad.identity);
		// Rear channels go to the two rear speakers (device channels 2 and 3), not the center and LFE of Godot.
		CHECK(_device_channel_of(quad, ACM::CH_REAR_LEFT) == 2);
		CHECK(_device_channel_of(quad, ACM::CH_REAR_RIGHT) == 3);
		// The center is split to the front speakers, the LFE is dropped.
		CHECK(quad.gains[0][ACM::CH_CENTER] == doctest::Approx(0.7071f));
		CHECK(quad.gains[1][ACM::CH_CENTER] == doctest::Approx(0.7071f));
		CHECK(quad.gains[2][ACM::CH_CENTER] == 0.0f);
		for (int d = 0; d < 4; d++) {
			CHECK(quad.gains[d][ACM::CH_LFE] == 0.0f);
		}
	}

	TEST_CASE("[AudioChannelMap] 2.1 keeps center out of the subwoofer") {
		const ACM::Map map = ACM::build(ACM::MASK_FRONT_LEFT | ACM::MASK_FRONT_RIGHT | ACM::MASK_LFE, 3);
		CHECK(map.godot_channels == 4);
		CHECK(_device_channel_of(map, ACM::CH_LFE) == 2);
		CHECK(map.gains[2][ACM::CH_CENTER] == 0.0f);
		CHECK(map.gains[0][ACM::CH_CENTER] == doctest::Approx(0.7071f));
		CHECK(map.gains[1][ACM::CH_CENTER] == doctest::Approx(0.7071f));
	}

	TEST_CASE("[AudioChannelMap] 5.0 puts the rear channels in the rear speakers") {
		const ACM::Map map = ACM::build(0x37, 5);
		CHECK(map.godot_channels == 6);
		CHECK(_device_channel_of(map, ACM::CH_CENTER) == 2);
		CHECK(_device_channel_of(map, ACM::CH_REAR_LEFT) == 3);
		CHECK(_device_channel_of(map, ACM::CH_REAR_RIGHT) == 4);
		CHECK(_device_channel_of(map, ACM::CH_LFE) == -1);
	}

	TEST_CASE("[AudioChannelMap] 7.0 and 6.1") {
		const ACM::Map seven_zero = ACM::build(ACM::MASK_FRONT_LEFT | ACM::MASK_FRONT_RIGHT | ACM::MASK_FRONT_CENTER | ACM::MASK_BACK_LEFT | ACM::MASK_BACK_RIGHT | ACM::MASK_SIDE_LEFT | ACM::MASK_SIDE_RIGHT, 7);
		CHECK(seven_zero.godot_channels == 8);
		CHECK(_device_channel_of(seven_zero, ACM::CH_REAR_LEFT) == 3);
		CHECK(_device_channel_of(seven_zero, ACM::CH_SIDE_LEFT) == 5);
		CHECK(_device_channel_of(seven_zero, ACM::CH_SIDE_RIGHT) == 6);
		CHECK(_device_channel_of(seven_zero, ACM::CH_LFE) == -1);

		// 6.1: back center plus sides. The sides take the rear channels of Godot's 5.1.
		const ACM::Map six_one = ACM::build(ACM::MASK_FRONT_LEFT | ACM::MASK_FRONT_RIGHT | ACM::MASK_FRONT_CENTER | ACM::MASK_LFE | ACM::MASK_BACK_CENTER | ACM::MASK_SIDE_LEFT | ACM::MASK_SIDE_RIGHT, 7);
		CHECK(six_one.godot_channels == 6);
		CHECK(_device_channel_of(six_one, ACM::CH_REAR_LEFT) == 5);
		CHECK(_device_channel_of(six_one, ACM::CH_REAR_RIGHT) == 6);
	}

	TEST_CASE("[AudioChannelMap] Mono, unknown mask and many channels") {
		const ACM::Map mono = ACM::build(0, 1);
		CHECK(mono.godot_channels == 2);
		CHECK(mono.gains[0][ACM::CH_LEFT] == 0.5f);
		CHECK(mono.gains[0][ACM::CH_RIGHT] == 0.5f);

		// A mask that does not fit the channel count is ignored, the usual layout for the count is used.
		const ACM::Map wrong = ACM::build(0x3, 6);
		CHECK(wrong.godot_channels == 6);
		CHECK(wrong.identity);

		// More than 8 channels without a usable mask: stereo on the first two channels, the others silent.
		const ACM::Map many = ACM::build(0, 12);
		CHECK(many.godot_channels == 2);
		CHECK(many.gains[0][ACM::CH_LEFT] == 1.0f);
		CHECK(many.gains[1][ACM::CH_RIGHT] == 1.0f);
		CHECK(many.gains[5][ACM::CH_LEFT] == 0.0f);
	}

	TEST_CASE("[AudioChannelMap] Masks of common Windows setups") {
		struct Setup {
			uint32_t mask;
			int device_channels;
			int godot_channels;
			bool identity;
		};
		const Setup setups[] = {
			{ 0x4, 1, 2, false }, // KSAUDIO_SPEAKER_MONO
			{ 0x3, 2, 2, true }, // STEREO
			{ 0xB, 3, 4, false }, // 2POINT1
			{ 0x7, 3, 4, false }, // 3.0
			{ 0x33, 4, 6, false }, // QUAD
			{ 0x107, 4, 6, false }, // SURROUND (front, center, back center)
			{ 0x37, 5, 6, false }, // 5.0
			{ 0x3F, 6, 6, true }, // 5POINT1
			{ 0x60F, 6, 6, true }, // 5POINT1_SURROUND (side speakers)
			{ 0x70F, 7, 6, false }, // 6.1
			{ 0xFF, 8, 6, false }, // 7POINT1 (with front-of-center speakers)
			{ 0x63F, 8, 8, true }, // 7POINT1_SURROUND
		};
		for (const Setup &setup : setups) {
			const ACM::Map map = ACM::build(setup.mask, setup.device_channels);
			CHECK_MESSAGE(map.godot_channels == setup.godot_channels, "mask 0x", setup.mask);
			CHECK_MESSAGE(map.identity == setup.identity, "mask 0x", setup.mask);
			// The front left channel of Godot always goes to the first speaker (except for a mono device).
			const bool front_left_first = _device_channel_of(map, ACM::CH_LEFT) == 0 || setup.device_channels == 1;
			CHECK(front_left_first);
			// A device channel mixes at most one full channel and the half-power part of the center.
			for (int d = 0; d < map.device_channels; d++) {
				float sum = 0.0f;
				for (int g = 0; g < ACM::GODOT_CHANNELS_MAX; g++) {
					sum += map.gains[d][g];
				}
				CHECK(sum <= 1.71f); // The front speaker plus 0.707 of the center is the most.
			}
		}
	}
}

} // namespace TestAudioChannelMap
