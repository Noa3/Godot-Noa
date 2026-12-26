/**************************************************************************/
/*  audio_source_modifier_3d.h                                            */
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

#include "scene/main/node.h"

class AudioStreamPlayer3D;

// A child node of an AudioStreamPlayer3D that changes how the sound is heard, for example by walls in between. The
// player asks its modifiers once per listener in its audio update (which runs in the physics step).
class AudioSourceModifier3D : public Node {
	GDCLASS(AudioSourceModifier3D, Node);

	AudioStreamPlayer3D *player = nullptr;

protected:
	void _notification(int p_what);
	static void _bind_methods() {}

public:
	struct Adjustment {
		float volume_db = 0.0f; // Added to the volume. Negative = quieter.
		float filter_db = 0.0f; // Added to the high shelf gain of the attenuation filter. Negative = duller.
	};

	AudioStreamPlayer3D *get_player() const { return player; }

	// `p_source_position` is where the sound comes from for this listener (the position of the node, or the nearest point of a shape).
	virtual void modify(uint64_t p_listener_id, const Vector3 &p_listener_origin, const Vector3 &p_source_position, Adjustment &r_adjustment) {}

	PackedStringArray get_configuration_warnings() const override;
};
