/**************************************************************************/
/*  audio_channel_map.cpp                                                 */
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

#include "audio_channel_map.h"

#include "core/math/math_defs.h"

static int _count_bits(uint32_t p_value) {
	int count = 0;
	while (p_value) {
		count += p_value & 1;
		p_value >>= 1;
	}
	return count;
}

uint32_t AudioChannelMap::get_default_mask(int p_device_channels) {
	switch (p_device_channels) {
		case 1:
			return MASK_FRONT_CENTER;
		case 2:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT;
		case 3:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_LFE; // 2.1
		case 4:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_BACK_LEFT | MASK_BACK_RIGHT; // 4.0
		case 5:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_FRONT_CENTER | MASK_BACK_LEFT | MASK_BACK_RIGHT; // 5.0
		case 6:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_FRONT_CENTER | MASK_LFE | MASK_BACK_LEFT | MASK_BACK_RIGHT; // 5.1
		case 7:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_FRONT_CENTER | MASK_LFE | MASK_BACK_CENTER | MASK_SIDE_LEFT | MASK_SIDE_RIGHT; // 6.1
		case 8:
			return MASK_FRONT_LEFT | MASK_FRONT_RIGHT | MASK_FRONT_CENTER | MASK_LFE | MASK_BACK_LEFT | MASK_BACK_RIGHT | MASK_SIDE_LEFT | MASK_SIDE_RIGHT; // 7.1
	}
	return 0;
}

AudioChannelMap::Map AudioChannelMap::build(uint32_t p_mask, int p_device_channels) {
	Map map;
	map.device_channels = CLAMP(p_device_channels, 1, DEVICE_CHANNELS_MAX);

	// A mono device gets both sides mixed together.
	if (map.device_channels == 1) {
		map.godot_channels = 2;
		map.gains[0][CH_LEFT] = 0.5f;
		map.gains[0][CH_RIGHT] = 0.5f;
		return map;
	}

	if (p_mask == 0 || _count_bits(p_mask) != map.device_channels) {
		p_mask = get_default_mask(map.device_channels);
	}
	if (p_mask == 0) {
		// A layout that nothing is known about (more than 8 channels without a mask): stereo on the first two.
		map.godot_channels = 2;
		map.gains[0][CH_LEFT] = 1.0f;
		map.gains[1][CH_RIGHT] = 1.0f;
		return map;
	}

	const bool has_center = p_mask & MASK_FRONT_CENTER;
	const bool has_lfe = p_mask & MASK_LFE;
	const bool has_back = (p_mask & MASK_BACK_LEFT) && (p_mask & MASK_BACK_RIGHT);
	const bool has_side = (p_mask & MASK_SIDE_LEFT) && (p_mask & MASK_SIDE_RIGHT);
	const bool has_back_center = p_mask & MASK_BACK_CENTER;

	// How many channels Godot mixes for this layout.
	if (has_back && has_side) {
		map.godot_channels = 8;
	} else if (has_back || has_side || has_back_center) {
		map.godot_channels = 6;
	} else if (has_center || has_lfe) {
		map.godot_channels = 4;
	} else {
		map.godot_channels = 2;
	}

	const float half_power = (float)Math::SQRT12;

	int device_channel = 0;
	for (int bit = 0; bit < 32 && device_channel < map.device_channels; bit++) {
		const uint32_t flag = 1u << bit;
		if (!(p_mask & flag)) {
			continue;
		}
		float *gains = map.gains[device_channel++];
		switch (flag) {
			case MASK_FRONT_LEFT:
				gains[CH_LEFT] = 1.0f;
				if (!has_center && map.godot_channels >= 4) {
					gains[CH_CENTER] = half_power;
				}
				break;
			case MASK_FRONT_RIGHT:
				gains[CH_RIGHT] = 1.0f;
				if (!has_center && map.godot_channels >= 4) {
					gains[CH_CENTER] = half_power;
				}
				break;
			case MASK_FRONT_CENTER:
				gains[CH_CENTER] = 1.0f;
				break;
			case MASK_LFE:
				gains[CH_LFE] = 1.0f;
				break;
			case MASK_BACK_LEFT:
				gains[CH_REAR_LEFT] = 1.0f;
				break;
			case MASK_BACK_RIGHT:
				gains[CH_REAR_RIGHT] = 1.0f;
				break;
			case MASK_SIDE_LEFT:
				// With back speakers too, the sides are the side channels. Without them, they take the rear.
				gains[has_back ? CH_SIDE_LEFT : CH_REAR_LEFT] = 1.0f;
				break;
			case MASK_SIDE_RIGHT:
				gains[has_back ? CH_SIDE_RIGHT : CH_REAR_RIGHT] = 1.0f;
				break;
			case MASK_BACK_CENTER:
				// Only used for the rear if there is no pair of rear speakers.
				if (!has_back && !has_side) {
					gains[CH_REAR_LEFT] = half_power;
					gains[CH_REAR_RIGHT] = half_power;
				}
				break;
			default:
				break; // Other speakers (front of center, height) stay silent.
		}
	}

	// Godot's LFE always gets everything, so without an LFE speaker it is left out, not mixed into the others.

	bool identity = map.godot_channels == map.device_channels;
	for (int d = 0; identity && d < map.device_channels; d++) {
		for (int g = 0; g < GODOT_CHANNELS_MAX; g++) {
			if (map.gains[d][g] != (d == g ? 1.0f : 0.0f)) {
				identity = false;
				break;
			}
		}
	}
	map.identity = identity;
	return map;
}
