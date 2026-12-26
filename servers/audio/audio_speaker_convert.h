/**************************************************************************/
/*  audio_speaker_convert.h                                               */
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

#include "core/typedefs.h"

// Converts between the channel layouts that Godot mixes in (2, 4, 6 or 8 channels, in the order
// L R C LFE RL RR SL SR). It is used when the speaker mode that the game asks for is not the one of the
// sound device, for example a 5.1 game on headphones, or a stereo game on a 5.1 system.
class AudioSpeakerConvert {
public:
	static constexpr int CHANNELS_MAX = 8;

	// gains[destination channel][source channel]. The channel counts are 2, 4, 6 or 8.
	struct Matrix {
		int source_channels = 2;
		int destination_channels = 2;
		float gains[CHANNELS_MAX][CHANNELS_MAX] = {};
	};

	// Going down: the center goes to left and right at 0.707, the rear and side channels go to the nearest
	// front or rear speakers at 0.707 (the usual downmix), the LFE is left out, because Godot's LFE gets
	// every sound and would double them. Going up: the channels keep their place and the new ones stay silent.
	static Matrix build(int p_source_channels, int p_destination_channels);
};
