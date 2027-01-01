/**************************************************************************/
/*  frame_debugger_panel.h                                                */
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

#include "../culling_view.h"
#include "../frame_capture.h"

#include "editor/debugger/editor_debugger_plugin.h"
#include "scene/gui/box_container.h"

class Button;
class CheckBox;
class Label;
class RichTextLabel;
class SpinBox;
class TextureRect;
class Tree;
class TreeItem;

// The "Frame Debugger" tab of the debugger. Shows the render passes and draw calls of one captured frame.
class FrameDebuggerPanel : public VBoxContainer {
	GDCLASS(FrameDebuggerPanel, VBoxContainer);

	enum Column {
		COLUMN_NAME,
		COLUMN_SHADER,
		COLUMN_VERTICES,
		COLUMN_INDICES,
		COLUMN_INSTANCES,
		COLUMN_PRIMITIVES,
		COLUMN_REASON,
		COLUMN_MAX,
	};

	Ref<EditorDebuggerSession> session;
	FrameCapture capture;
	bool has_capture = false;
	bool waiting_for_capture = false;
	bool suspended_by_panel = false;
	bool enabled = false;

	Button *capture_button = nullptr;
	CheckBox *pause_check = nullptr;
	Button *resume_button = nullptr;
	Label *summary_label = nullptr;
	Label *status_label = nullptr;
	Tree *tree = nullptr;
	RichTextLabel *details = nullptr;
	TextureRect *preview = nullptr;
	Label *preview_note = nullptr;
	Vector2i latest_image_request = Vector2i(-1, -1);

	void _request_image(int p_step, int p_draw_limit);

	// The "Culling" page: why objects were not drawn (see docs/godot-noa/CULLING_VIEW.md).
	CheckBox *culling_enabled_check = nullptr;
	CheckBox *culling_boxes_check = nullptr;
	CheckBox *culling_freeze_check = nullptr;
	CheckBox *culling_depth_check = nullptr;
	SpinBox *culling_depth_mip = nullptr;
	Label *culling_summary = nullptr;
	Label *culling_status = nullptr;
	Label *culling_occlusion_label = nullptr;
	Label *culling_external_label = nullptr;
	Label *culling_depth_note = nullptr;
	TextureRect *culling_depth_preview = nullptr;
	CheckBox *culling_reason_checks[CullingView::REASON_MAX] = {};
	Label *culling_reason_counts[CullingView::REASON_MAX] = {};
	bool updating_culling_controls = false;

	void _build_culling_page(Control *p_parent);
	void _send_culling_config();
	void _culling_controls_changed();
	void _handle_culling_stats(const Dictionary &p_stats);
	static String _reason_name(int p_reason);
	static String _reason_tooltip(int p_reason);

	void _capture_pressed();
	void _resume_pressed();
	void _item_selected();
	void _show_capture();
	void _update_buttons();
	void _set_game_suspended(bool p_suspended);
	String _format_count(uint64_t p_value) const;
	String _describe_break(uint32_t p_flags, uint32_t p_set_mask) const;
	String _describe_break_short(uint32_t p_flags, uint32_t p_set_mask) const;
	String _translate_game_label(const String &p_label) const;
	String _describe_pass(int p_step) const;
	String _describe_draw(int p_step, int p_draw) const;
	String _describe_dispatch(int p_step, int p_dispatch) const;

protected:
	void _notification(int p_what);

public:
	void set_session(const Ref<EditorDebuggerSession> &p_session) { session = p_session; }
	void set_enabled(bool p_enabled);
	bool handle_debug_message(const String &p_message, const Array &p_data);

	FrameDebuggerPanel();
};
