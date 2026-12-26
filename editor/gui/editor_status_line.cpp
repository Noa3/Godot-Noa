/**************************************************************************/
/*  editor_status_line.cpp                                                */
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

#include "editor_status_line.h"

#include "core/object/callable_mp.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/texture_rect.h"

void EditorStatusLine::_message_added(const String &p_text, int p_type) {
	Color color = get_theme_color(SceneStringName(font_color), SNAME("Label"));
	String icon_name;
	switch (p_type) {
		case EditorLog::MSG_TYPE_ERROR: {
			color = get_theme_color(SNAME("error_color"), EditorStringName(Editor));
			icon_name = "StatusError";
		} break;
		case EditorLog::MSG_TYPE_WARNING: {
			color = get_theme_color(SNAME("warning_color"), EditorStringName(Editor));
			icon_name = "StatusWarning";
		} break;
		default: {
		} break;
	}
	label->set_text(p_text.strip_edges().get_slicec('\n', 0));
	label->add_theme_color_override(SceneStringName(font_color), color);
	label->set_tooltip_text(p_text);
	if (icon_name.is_empty()) {
		icon->set_texture(Ref<Texture2D>());
	} else {
		icon->set_texture(get_editor_theme_icon(icon_name));
	}
}

void EditorStatusLine::_connect_log() {
	if (EditorNode::get_log()) {
		EditorNode::get_log()->connect("message_added", callable_mp(this, &EditorStatusLine::_message_added));
	}
}

void EditorStatusLine::_pressed() {
	if (EditorNode::get_log()) {
		EditorNode::get_log()->make_visible();
	}
}

void EditorStatusLine::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		// The Console is created after this bar, so connect once everything is built.
		callable_mp(this, &EditorStatusLine::_connect_log).call_deferred();
	}
}

EditorStatusLine::EditorStatusLine() {
	set_name("StatusLine");
	button = memnew(Button);
	button->set_flat(true);
	button->set_focus_mode(FOCUS_NONE);
	button->set_h_size_flags(SIZE_EXPAND_FILL);
	button->set_tooltip_text(TTRC("Last message of the Console. Click to open the Console."));
	button->connect(SceneStringName(pressed), callable_mp(this, &EditorStatusLine::_pressed));
	add_child(button);

	HBoxContainer *content = memnew(HBoxContainer);
	content->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	content->set_mouse_filter(MOUSE_FILTER_IGNORE);
	button->add_child(content);

	icon = memnew(TextureRect);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	icon->set_mouse_filter(MOUSE_FILTER_IGNORE);
	content->add_child(icon);

	label = memnew(Label);
	label->set_h_size_flags(SIZE_EXPAND_FILL);
	label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	label->set_mouse_filter(MOUSE_FILTER_IGNORE);
	content->add_child(label);
	button->set_custom_minimum_size(Size2(0, 22) * EDSCALE);
}
