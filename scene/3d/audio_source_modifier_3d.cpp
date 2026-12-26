/**************************************************************************/
/*  audio_source_modifier_3d.cpp                                          */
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

#include "audio_source_modifier_3d.h"

#include "scene/3d/audio_stream_player_3d.h"

void AudioSourceModifier3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			player = Object::cast_to<AudioStreamPlayer3D>(get_parent());
			if (player) {
				player->_add_source_modifier(this);
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			if (player) {
				player->_remove_source_modifier(this);
				player = nullptr;
			}
		} break;

		case NOTIFICATION_PARENTED: {
			update_configuration_warnings();
		} break;
	}
}

PackedStringArray AudioSourceModifier3D::get_configuration_warnings() const {
	PackedStringArray warnings = Node::get_configuration_warnings();
	if (!Object::cast_to<AudioStreamPlayer3D>(get_parent())) {
		warnings.push_back(RTR("This node only works as a child of an AudioStreamPlayer3D."));
	}
	return warnings;
}
