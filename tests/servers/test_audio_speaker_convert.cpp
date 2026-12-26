/**************************************************************************/
/*  test_audio_speaker_convert.cpp                                        */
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

TEST_FORCE_LINK(test_audio_speaker_convert)

#include "servers/audio/audio_speaker_convert.h"

namespace TestAudioSpeakerConvert {

typedef AudioSpeakerConvert ASC;

TEST_SUITE("[AudioSpeakerConvert]") {
	TEST_CASE("[AudioSpeakerConvert] Same layout is passed through") {
		for (int channels = 2; channels <= 8; channels += 2) {
			const ASC::Matrix matrix = ASC::build(channels, channels);
			for (int d = 0; d < ASC::CHANNELS_MAX; d++) {
				for (int s = 0; s < ASC::CHANNELS_MAX; s++) {
					CHECK(matrix.gains[d][s] == (d == s && d < channels ? 1.0f : 0.0f));
				}
			}
		}
	}

	TEST_CASE("[AudioSpeakerConvert] Surround to stereo") {
		const ASC::Matrix matrix = ASC::build(6, 2);
		// L = L + 0.707 C + 0.707 RL, R likewise. The LFE is left out.
		CHECK(matrix.gains[0][0] == 1.0f);
		CHECK(matrix.gains[0][2] == doctest::Approx(0.7071f));
		CHECK(matrix.gains[0][3] == 0.0f);
		CHECK(matrix.gains[0][4] == doctest::Approx(0.7071f));
		CHECK(matrix.gains[0][5] == 0.0f);
		CHECK(matrix.gains[1][1] == 1.0f);
		CHECK(matrix.gains[1][2] == doctest::Approx(0.7071f));
		CHECK(matrix.gains[1][5] == doctest::Approx(0.7071f));
		CHECK(matrix.gains[1][4] == 0.0f);

		const ASC::Matrix seven = ASC::build(8, 2);
		CHECK(seven.gains[0][6] == doctest::Approx(0.7071f));
		CHECK(seven.gains[1][7] == doctest::Approx(0.7071f));
		CHECK(seven.gains[0][7] == 0.0f);
	}

	TEST_CASE("[AudioSpeakerConvert] Seven-one to five-one and to three-one") {
		const ASC::Matrix five = ASC::build(8, 6);
		CHECK(five.gains[4][4] == 1.0f);
		CHECK(five.gains[4][6] == doctest::Approx(0.7071f));
		CHECK(five.gains[5][7] == doctest::Approx(0.7071f));
		CHECK(five.gains[0][6] == 0.0f);

		const ASC::Matrix three = ASC::build(6, 4);
		CHECK(three.gains[2][2] == 1.0f);
		CHECK(three.gains[3][3] == 1.0f);
		CHECK(three.gains[0][4] == doctest::Approx(0.7071f));
		CHECK(three.gains[1][5] == doctest::Approx(0.7071f));
		CHECK(three.gains[2][4] == 0.0f);
	}

	TEST_CASE("[AudioSpeakerConvert] Fewer channels keep their place") {
		const ASC::Matrix matrix = ASC::build(2, 6);
		CHECK(matrix.gains[0][0] == 1.0f);
		CHECK(matrix.gains[1][1] == 1.0f);
		for (int d = 2; d < 6; d++) {
			for (int s = 0; s < ASC::CHANNELS_MAX; s++) {
				CHECK(matrix.gains[d][s] == 0.0f);
			}
		}
	}
}

} // namespace TestAudioSpeakerConvert
