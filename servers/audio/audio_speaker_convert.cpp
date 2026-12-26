/**************************************************************************/
/*  audio_speaker_convert.cpp                                             */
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

#include "audio_speaker_convert.h"

#include "core/math/math_defs.h"

AudioSpeakerConvert::Matrix AudioSpeakerConvert::build(int p_source_channels, int p_destination_channels) {
	enum {
		L,
		R,
		C,
		LFE,
		RL,
		RR,
		SL,
		SR,
	};
	const float half_power = (float)Math::SQRT12;

	Matrix matrix;
	matrix.source_channels = CLAMP(p_source_channels, 2, CHANNELS_MAX);
	matrix.destination_channels = CLAMP(p_destination_channels, 2, CHANNELS_MAX);
	const int src = matrix.source_channels;
	const int dst = matrix.destination_channels;
	float (&g)[CHANNELS_MAX][CHANNELS_MAX] = matrix.gains;

	// Channels that both layouts have.
	for (int i = 0; i < MIN(src, dst); i++) {
		g[i][i] = 1.0f;
	}
	if (src <= dst) {
		return matrix;
	}

	// The channels that the destination does not have go to the nearest ones.
	if (src >= 4 && dst < 4) {
		g[L][C] = half_power;
		g[R][C] = half_power;
	}
	if (src >= 6) {
		if (dst >= 6) {
			// Nothing: the rear speakers exist.
		} else {
			g[L][RL] = half_power;
			g[R][RR] = half_power;
		}
	}
	if (src >= 8) {
		if (dst >= 6) {
			g[RL][SL] = half_power;
			g[RR][SR] = half_power;
		} else {
			g[L][SL] = half_power;
			g[R][SR] = half_power;
		}
	}
	return matrix;
}
