/**************************************************************************/
/*  audio_channel_map.h                                                   */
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

// Works out how Godot's speaker channels go to the channels of a sound device whose speaker layout is given
// as a Windows channel mask (the dwChannelMask of WAVEFORMATEXTENSIBLE, bits in this order: front left, front
// right, front center, LFE, back left, back right, ..., back center, side left, side right, ...).
//
// Godot always mixes in the order L R C LFE RL RR SL SR (2, 4, 6 or 8 channels). A device with another layout
// (for example 4.0 with L R BL BR, 2.1 with L R LFE, or 5.0) must not get these channels one to one, or the
// center ends up in a rear speaker and the LFE in the wrong place. This class has no dependency on the
// operating system, so it can be tested everywhere.
class AudioChannelMap {
public:
	// Bits of the Windows channel mask.
	enum : uint32_t {
		MASK_FRONT_LEFT = 0x1,
		MASK_FRONT_RIGHT = 0x2,
		MASK_FRONT_CENTER = 0x4,
		MASK_LFE = 0x8,
		MASK_BACK_LEFT = 0x10,
		MASK_BACK_RIGHT = 0x20,
		MASK_BACK_CENTER = 0x100,
		MASK_SIDE_LEFT = 0x200,
		MASK_SIDE_RIGHT = 0x400,
	};

	// The channels of Godot's mix.
	enum GodotChannel {
		CH_LEFT,
		CH_RIGHT,
		CH_CENTER,
		CH_LFE,
		CH_REAR_LEFT,
		CH_REAR_RIGHT,
		CH_SIDE_LEFT,
		CH_SIDE_RIGHT,
		GODOT_CHANNELS_MAX,
	};

	static constexpr int DEVICE_CHANNELS_MAX = 32;

	struct Map {
		// How many channels Godot mixes: 2, 4, 6 or 8 (the speaker mode of the driver).
		int godot_channels = 2;
		int device_channels = 2;
		// gains[device channel][godot channel]: the output of a device channel is the sum of the Godot
		// channels times these gains.
		float gains[DEVICE_CHANNELS_MAX][GODOT_CHANNELS_MAX] = {};
		// True if every device channel just copies the Godot channel with the same number.
		bool identity = false;
	};

	// The mask that Windows uses for a device with this many channels when the driver gives none.
	static uint32_t get_default_mask(int p_device_channels);

	// p_mask 0 means unknown. If the mask does not name p_device_channels speakers, the default mask is used.
	static Map build(uint32_t p_mask, int p_device_channels);
};
