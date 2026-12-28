/**************************************************************************/
/*  frame_debugger_panel.cpp                                              */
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

#include "frame_debugger_panel.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/split_container.h"
#include "scene/gui/texture_rect.h"
#include "scene/gui/tree.h"
#include "scene/resources/image_texture.h"

static String _escape_bbcode(const String &p_text) {
	return p_text.replace("[", "[lb]");
}

String FrameDebuggerPanel::_format_count(uint64_t p_value) const {
	String digits = String::num_uint64(p_value);
	String result;
	const int len = digits.length();
	for (int i = 0; i < len; i++) {
		if (i > 0 && (len - i) % 3 == 0) {
			result += " ";
		}
		result += digits[i];
	}
	return result;
}

String FrameDebuggerPanel::_translate_game_label(const String &p_label) const {
	// The game cannot translate; it sends these two texts in English.
	if (p_label == "(no label)") {
		return TTR("(no label)");
	}
	if (p_label == "Screen") {
		return TTR("Screen");
	}
	return p_label;
}

String FrameDebuggerPanel::_describe_break(uint32_t p_flags, uint32_t p_set_mask) const {
	if (p_flags & FrameCapture::BREAK_FIRST_IN_PASS) {
		return TTR("First draw call of the pass");
	}
	Vector<String> reasons;
	if (p_flags & FrameCapture::BREAK_SHADER) {
		reasons.push_back(TTR("Different shader"));
	}
	if (p_flags & FrameCapture::BREAK_PIPELINE_STATE) {
		reasons.push_back(TTR("Different render state (blending, depth, culling)"));
	}
	for (uint32_t i = 0; i < 16; i++) {
		if (p_set_mask & (1u << i)) {
			switch (i) {
				case 0: {
					reasons.push_back(TTR("Different scene data (uniform set 0)"));
				} break;
				case 1: {
					reasons.push_back(TTR("Different pass data (uniform set 1)"));
				} break;
				case 2: {
					reasons.push_back(TTR("Different transforms (uniform set 2)"));
				} break;
				case 3: {
					reasons.push_back(TTR("Different material or textures (uniform set 3)"));
				} break;
				default: {
					reasons.push_back(vformat(TTR("Different uniform set %d"), i));
				} break;
			}
		}
	}
	if (p_flags & FrameCapture::BREAK_VERTEX_ARRAY) {
		reasons.push_back(TTR("Different mesh"));
	}
	if (p_flags & FrameCapture::BREAK_INDEX_ARRAY) {
		reasons.push_back(TTR("Different index buffer"));
	}
	if (p_flags & FrameCapture::BREAK_INDIRECT) {
		reasons.push_back(TTR("Indirect draw (count decided on the GPU)"));
	}
	if (p_flags & FrameCapture::BREAK_SCISSOR) {
		reasons.push_back(TTR("Different scissor rectangle"));
	}
	if (p_flags & FrameCapture::BREAK_VIEWPORT) {
		reasons.push_back(TTR("Different viewport"));
	}
	if (p_flags & FrameCapture::BREAK_PUSH_CONSTANT) {
		reasons.push_back(TTR("Different per-draw values"));
	}
	if (reasons.is_empty()) {
		return TTR("Same state as the previous draw call");
	}
	return String(", ").join(reasons);
}

String FrameDebuggerPanel::_describe_break_short(uint32_t p_flags, uint32_t p_set_mask) const {
	if (p_flags & FrameCapture::BREAK_FIRST_IN_PASS) {
		return TTR("First in pass");
	}
	Vector<String> reasons;
	if (p_flags & FrameCapture::BREAK_SHADER) {
		reasons.push_back(TTR("Shader"));
	}
	if (p_flags & FrameCapture::BREAK_PIPELINE_STATE) {
		reasons.push_back(TTR("Render state"));
	}
	for (uint32_t i = 0; i < 16; i++) {
		if (p_set_mask & (1u << i)) {
			switch (i) {
				case 0: {
					reasons.push_back(TTR("Scene data"));
				} break;
				case 1: {
					reasons.push_back(TTR("Pass data"));
				} break;
				case 2: {
					reasons.push_back(TTR("Transforms"));
				} break;
				case 3: {
					reasons.push_back(TTR("Material"));
				} break;
				default: {
					reasons.push_back(vformat(TTR("Uniform set %d"), i));
				} break;
			}
		}
	}
	if (p_flags & FrameCapture::BREAK_VERTEX_ARRAY) {
		reasons.push_back(TTR("Mesh"));
	}
	if (p_flags & FrameCapture::BREAK_INDEX_ARRAY) {
		reasons.push_back(TTR("Index buffer"));
	}
	if (p_flags & FrameCapture::BREAK_INDIRECT) {
		reasons.push_back(TTR("Indirect"));
	}
	if (p_flags & FrameCapture::BREAK_SCISSOR) {
		reasons.push_back(TTR("Scissor"));
	}
	if (p_flags & FrameCapture::BREAK_VIEWPORT) {
		reasons.push_back(TTR("Viewport"));
	}
	if (p_flags & FrameCapture::BREAK_PUSH_CONSTANT) {
		reasons.push_back(TTR("Per-draw values"));
	}
	if (reasons.is_empty()) {
		return TTR("Same state");
	}
	return String(", ").join(reasons);
}

String FrameDebuggerPanel::_describe_pass(int p_step) const {
	const FrameCapture::Step &step = capture.steps[p_step];
	String text;
	text += vformat("[b]%s[/b]\n", _escape_bbcode(_translate_game_label(capture.get_string(step.label))));
	if (step.kind == FrameCapture::STEP_COMPUTE) {
		text += vformat(TTR("Compute pass with %d dispatches."), step.dispatches.size());
		return text;
	}
	text += vformat(TTR("Render target: %s"), _escape_bbcode(_translate_game_label(capture.get_string(step.target)))) + "\n";
	uint64_t primitives = 0;
	int shader_changes = 0;
	int state_changes = 0;
	int material_changes = 0;
	int mesh_changes = 0;
	int only_per_draw = 0;
	for (const FrameCapture::Draw &draw : step.draws) {
		primitives += draw.primitives;
		if (draw.break_flags & FrameCapture::BREAK_FIRST_IN_PASS) {
			continue;
		}
		if (draw.break_flags & FrameCapture::BREAK_SHADER) {
			shader_changes++;
		} else if (draw.break_flags & FrameCapture::BREAK_PIPELINE_STATE) {
			state_changes++;
		} else if (draw.set_mask & (1u << 3)) {
			material_changes++;
		} else if (draw.break_flags & (FrameCapture::BREAK_VERTEX_ARRAY | FrameCapture::BREAK_INDEX_ARRAY)) {
			mesh_changes++;
		} else {
			only_per_draw++;
		}
	}
	text += vformat(TTR("%s draw calls, %s primitives."), _format_count(step.draws.size()), _format_count(primitives)) + "\n\n";
	text += TTR("Why draw calls could not be merged with the one before (first reason found):") + "\n";
	text += vformat(TTR("- Different shader: %d"), shader_changes) + "\n";
	text += vformat(TTR("- Different render state: %d"), state_changes) + "\n";
	text += vformat(TTR("- Different material or textures: %d"), material_changes) + "\n";
	text += vformat(TTR("- Different mesh: %d"), mesh_changes) + "\n";
	text += vformat(TTR("- Only per-draw values or other data: %d"), only_per_draw) + "\n";
	if (step.multisampled) {
		text += "\n" + TTR("This pass renders into a multisampled target.");
	}
	return text;
}

String FrameDebuggerPanel::_describe_draw(int p_step, int p_draw) const {
	const FrameCapture::Step &step = capture.steps[p_step];
	const FrameCapture::Draw &draw = step.draws[p_draw];
	String text;
	text += vformat("[b]%s[/b]\n", vformat(TTR("Draw call %d"), p_draw + 1));
	text += vformat(TTR("Pass: %s"), _escape_bbcode(_translate_game_label(capture.get_string(step.label)))) + "\n";
	text += vformat(TTR("Shader: %s"), _escape_bbcode(capture.get_string(draw.shader))) + "\n";
	text += vformat(TTR("Vertices: %s, indices: %s, instances: %s, primitives: %s"), _format_count(draw.vertex_count), _format_count(draw.index_count), _format_count(draw.instances), _format_count(draw.primitives)) + "\n\n";
	text += TTR("Why it starts a new draw call:") + "\n" + _escape_bbcode(_describe_break(draw.break_flags, draw.set_mask));
	return text;
}

String FrameDebuggerPanel::_describe_dispatch(int p_step, int p_dispatch) const {
	const FrameCapture::Step &step = capture.steps[p_step];
	const FrameCapture::Dispatch &dispatch = step.dispatches[p_dispatch];
	String text;
	text += vformat("[b]%s[/b]\n", vformat(TTR("Dispatch %d"), p_dispatch + 1));
	text += vformat(TTR("Pass: %s"), _escape_bbcode(_translate_game_label(capture.get_string(step.label)))) + "\n";
	text += vformat(TTR("Shader: %s"), _escape_bbcode(capture.get_string(dispatch.shader))) + "\n";
	if (dispatch.groups[0] == 0) {
		text += TTR("Work groups: decided on the GPU (indirect dispatch)");
	} else {
		text += vformat(TTR("Work groups: %d x %d x %d"), dispatch.groups[0], dispatch.groups[1], dispatch.groups[2]);
	}
	return text;
}

void FrameDebuggerPanel::_set_game_suspended(bool p_suspended) {
	if (session.is_null()) {
		return;
	}
	Array args;
	args.push_back(p_suspended);
	session->send_message("scene:suspend_changed", args);
	suspended_by_panel = p_suspended;
}

void FrameDebuggerPanel::_capture_pressed() {
	if (session.is_null() || !session->is_active()) {
		return;
	}
	if (pause_check->is_pressed() && !suspended_by_panel) {
		_set_game_suspended(true);
	}
	waiting_for_capture = true;
	status_label->set_text(TTR("Waiting for the next frame..."));
	session->send_message("frame_debugger:capture");
	_update_buttons();
}

void FrameDebuggerPanel::_resume_pressed() {
	_set_game_suspended(false);
	_update_buttons();
}

void FrameDebuggerPanel::_update_buttons() {
	capture_button->set_disabled(!enabled || waiting_for_capture);
	resume_button->set_visible(suspended_by_panel);
}

void FrameDebuggerPanel::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (!p_enabled) {
		waiting_for_capture = false;
		suspended_by_panel = false;
	}
	_update_buttons();
}

bool FrameDebuggerPanel::handle_debug_message(const String &p_message, const Array &p_data) {
	if (p_message == "frame_debugger:frame") {
		waiting_for_capture = false;
		ERR_FAIL_COND_V(p_data.is_empty(), true);
		const Vector<uint8_t> packed = p_data[0];
		FrameCapture result;
		if (!FrameCapture::from_packed_bytes(packed, result)) {
			status_label->set_text(TTR("The captured frame could not be read."));
			_update_buttons();
			return true;
		}
		capture = result;
		has_capture = true;
		_show_capture();
		_update_buttons();
		return true;
	}
	if (p_message == "frame_debugger:image") {
		ERR_FAIL_COND_V(p_data.size() < 4, true);
		const int step = p_data[0];
		const int limit = p_data[1];
		if (Vector2i(step, limit) != latest_image_request) {
			return true; // The selection moved on in the meantime.
		}
		const Vector<uint8_t> png = p_data[2];
		const String note = p_data[3];
		Ref<Image> image;
		if (!png.is_empty()) {
			image.instantiate();
			if (image->load_png_from_buffer(png) != OK) {
				image.unref();
			}
		}
		if (image.is_valid()) {
			preview->set_texture(ImageTexture::create_from_image(image));
			preview_note->set_text(note);
		} else {
			preview->set_texture(Ref<Texture2D>());
			preview_note->set_text(note.is_empty() ? TTR("No picture available.") : note);
		}
		return true;
	}
	if (p_message == "frame_debugger:unavailable") {
		waiting_for_capture = false;
		status_label->set_text(TTR("The Frame Debugger needs the Forward+ or Mobile renderer. The Compatibility renderer is not supported yet."));
		if (suspended_by_panel) {
			_set_game_suspended(false);
		}
		_update_buttons();
		return true;
	}
	return false;
}

void FrameDebuggerPanel::_show_capture() {
	tree->clear();
	details->clear();
	preview->set_texture(Ref<Texture2D>());
	latest_image_request = Vector2i(-1, -1);
	TreeItem *root = tree->create_item();

	uint64_t primitives = capture.get_primitive_count();
	summary_label->set_text(vformat(TTR("%s draw calls, %s primitives, %d render passes, %d compute dispatches"), _format_count(capture.get_draw_call_count()), _format_count(primitives), capture.get_pass_count(), capture.get_dispatch_count()));
	status_label->set_text(vformat(TTR("Frame %d, %s"), (int64_t)capture.frame_index, capture.renderer));

	const Color dim = get_theme_color(SNAME("font_disabled_color"), SNAME("Editor"));

	for (int i = 0; i < capture.steps.size(); i++) {
		const FrameCapture::Step &step = capture.steps[i];
		TreeItem *pass = tree->create_item(root);
		pass->set_text(COLUMN_NAME, vformat("%d. %s", i + 1, _translate_game_label(capture.get_string(step.label))));
		pass->set_metadata(COLUMN_NAME, Vector3i(i, -1, 0));
		if (step.kind == FrameCapture::STEP_DRAW_LIST) {
			pass->set_text(COLUMN_SHADER, _translate_game_label(capture.get_string(step.target)));
			uint64_t pass_primitives = 0;
			for (const FrameCapture::Draw &draw : step.draws) {
				pass_primitives += draw.primitives;
			}
			pass->set_text(COLUMN_PRIMITIVES, _format_count(pass_primitives));
			pass->set_text(COLUMN_REASON, vformat(TTR("%s draw calls"), _format_count(step.draws.size())));
		} else {
			pass->set_text(COLUMN_SHADER, TTR("Compute"));
			pass->set_text(COLUMN_REASON, vformat(TTR("%s dispatches"), _format_count(step.dispatches.size())));
		}
		for (int c = COLUMN_VERTICES; c <= COLUMN_PRIMITIVES; c++) {
			pass->set_text_alignment(c, HORIZONTAL_ALIGNMENT_RIGHT);
		}
		pass->set_custom_bg_color(COLUMN_NAME, get_theme_color(SNAME("dark_color_2"), SNAME("Editor")), true);
		for (int c = 1; c < COLUMN_MAX; c++) {
			pass->set_custom_bg_color(c, get_theme_color(SNAME("dark_color_2"), SNAME("Editor")));
		}

		for (int j = 0; j < step.draws.size(); j++) {
			const FrameCapture::Draw &draw = step.draws[j];
			TreeItem *item = tree->create_item(pass);
			item->set_text(COLUMN_NAME, vformat(TTR("Draw call %d"), j + 1));
			item->set_metadata(COLUMN_NAME, Vector3i(i, j, 1));
			item->set_text(COLUMN_SHADER, capture.get_string(draw.shader));
			item->set_text(COLUMN_VERTICES, _format_count(draw.vertex_count));
			item->set_text(COLUMN_INDICES, draw.indexed ? _format_count(draw.index_count) : String("-"));
			item->set_text(COLUMN_INSTANCES, _format_count(draw.instances));
			item->set_text(COLUMN_PRIMITIVES, _format_count(draw.primitives));
			item->set_text(COLUMN_REASON, _describe_break_short(draw.break_flags, draw.set_mask));
			item->set_tooltip_text(COLUMN_REASON, _describe_break(draw.break_flags, draw.set_mask));
			for (int c = COLUMN_VERTICES; c <= COLUMN_PRIMITIVES; c++) {
				item->set_text_alignment(c, HORIZONTAL_ALIGNMENT_RIGHT);
			}
			const uint32_t strong = FrameCapture::BREAK_SHADER | FrameCapture::BREAK_PIPELINE_STATE | FrameCapture::BREAK_VERTEX_ARRAY | FrameCapture::BREAK_INDEX_ARRAY;
			if (!(draw.break_flags & strong) && draw.set_mask == 0) {
				item->set_custom_color(COLUMN_REASON, dim);
			}
		}
		for (int j = 0; j < step.dispatches.size(); j++) {
			const FrameCapture::Dispatch &dispatch = step.dispatches[j];
			TreeItem *item = tree->create_item(pass);
			item->set_text(COLUMN_NAME, vformat(TTR("Dispatch %d"), j + 1));
			item->set_metadata(COLUMN_NAME, Vector3i(i, j, 2));
			item->set_text(COLUMN_SHADER, capture.get_string(dispatch.shader));
			if (dispatch.groups[0] == 0) {
				item->set_text(COLUMN_REASON, TTR("Indirect (work groups decided on the GPU)"));
			} else {
				item->set_text(COLUMN_REASON, vformat(TTR("Work groups: %d x %d x %d"), dispatch.groups[0], dispatch.groups[1], dispatch.groups[2]));
			}
		}
		// Passes with many draw calls start folded, so the list of passes stays readable.
		pass->set_collapsed(step.draws.size() + step.dispatches.size() > 24);
	}
}

void FrameDebuggerPanel::_request_image(int p_step, int p_draw_limit) {
	latest_image_request = Vector2i(p_step, p_draw_limit);
	if (session.is_null() || !session->is_active()) {
		preview->set_texture(Ref<Texture2D>());
		preview_note->set_text(TTR("The game is not running."));
		return;
	}
	preview_note->set_text(TTR("Loading picture..."));
	Array args;
	args.push_back(p_step);
	args.push_back(p_draw_limit);
	session->send_message("frame_debugger:image", args);
}

void FrameDebuggerPanel::_item_selected() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return;
	}
	const Vector3i meta = item->get_metadata(COLUMN_NAME);
	String text;
	switch (meta.z) {
		case 0: {
			text = _describe_pass(meta.x);
			if (capture.steps[meta.x].kind == FrameCapture::STEP_DRAW_LIST) {
				_request_image(meta.x, -1);
			}
		} break;
		case 1: {
			text = _describe_draw(meta.x, meta.y);
			_request_image(meta.x, meta.y + 1);
		} break;
		case 2: {
			text = _describe_dispatch(meta.x, meta.y);
			latest_image_request = Vector2i(-1, -1);
			preview->set_texture(Ref<Texture2D>());
			preview_note->set_text(TTR("Compute passes have no picture."));
		} break;
	}
	details->clear();
	details->append_text(text);
}

void FrameDebuggerPanel::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			capture_button->set_button_icon(get_editor_theme_icon(SNAME("Camera3D")));
			resume_button->set_button_icon(get_editor_theme_icon(SNAME("Play")));
		} break;
	}
}

FrameDebuggerPanel::FrameDebuggerPanel() {
	set_name(TTRC("Frame Debugger"));

	HBoxContainer *toolbar = memnew(HBoxContainer);
	add_child(toolbar);

	capture_button = memnew(Button);
	capture_button->set_text(TTRC("Capture Frame"));
	capture_button->set_tooltip_text(TTRC("Record every render pass and draw call of the next frame."));
	capture_button->connect(SceneStringName(pressed), callable_mp(this, &FrameDebuggerPanel::_capture_pressed));
	toolbar->add_child(capture_button);

	pause_check = memnew(CheckBox);
	pause_check->set_text(TTRC("Pause the game while capturing"));
	pause_check->set_tooltip_text(TTRC("Stops the game so the frame stays the same while you look at it."));
	pause_check->set_pressed(true);
	toolbar->add_child(pause_check);

	resume_button = memnew(Button);
	resume_button->set_text(TTRC("Resume Game"));
	resume_button->connect(SceneStringName(pressed), callable_mp(this, &FrameDebuggerPanel::_resume_pressed));
	resume_button->hide();
	toolbar->add_child(resume_button);

	summary_label = memnew(Label);
	summary_label->set_h_size_flags(SIZE_EXPAND_FILL);
	summary_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	toolbar->add_child(summary_label);

	status_label = memnew(Label);
	status_label->set_text(TTRC("Press \"Capture Frame\" while the game runs with the Forward+ or Mobile renderer."));
	status_label->set_theme_type_variation("HeaderSmall");
	add_child(status_label);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	tree = memnew(Tree);
	tree->set_columns(COLUMN_MAX);
	tree->set_column_titles_visible(true);
	tree->set_column_title(COLUMN_NAME, TTRC("Pass / Draw Call"));
	tree->set_column_title(COLUMN_SHADER, TTRC("Shader / Target"));
	tree->set_column_title(COLUMN_VERTICES, TTRC("Vertices"));
	tree->set_column_title(COLUMN_INDICES, TTRC("Indices"));
	tree->set_column_title(COLUMN_INSTANCES, TTRC("Instances"));
	tree->set_column_title(COLUMN_PRIMITIVES, TTRC("Primitives"));
	tree->set_column_title(COLUMN_REASON, TTRC("Why a new draw call"));
	tree->set_column_expand(COLUMN_NAME, true);
	tree->set_column_custom_minimum_width(COLUMN_NAME, 120 * EDSCALE);
	tree->set_column_expand(COLUMN_SHADER, true);
	tree->set_column_custom_minimum_width(COLUMN_SHADER, 130 * EDSCALE);
	for (int c = COLUMN_VERTICES; c <= COLUMN_PRIMITIVES; c++) {
		tree->set_column_expand(c, false);
		tree->set_column_custom_minimum_width(c, 62 * EDSCALE);
	}
	tree->set_column_expand(COLUMN_REASON, true);
	tree->set_column_custom_minimum_width(COLUMN_REASON, 200 * EDSCALE);
	for (int c = 0; c < COLUMN_MAX; c++) {
		tree->set_column_clip_content(c, true);
	}
	tree->set_hide_root(true);
	tree->set_select_mode(Tree::SELECT_ROW);
	tree->set_h_size_flags(SIZE_EXPAND_FILL);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->connect(SceneStringName(item_selected), callable_mp(this, &FrameDebuggerPanel::_item_selected));
	split->add_child(tree);

	VBoxContainer *side = memnew(VBoxContainer);
	side->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	split->add_child(side);

	preview = memnew(TextureRect);
	preview->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	preview->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	preview->set_custom_minimum_size(Size2(0, 120 * EDSCALE));
	preview->set_v_size_flags(SIZE_EXPAND_FILL);
	preview->set_stretch_ratio(2.0);
	side->add_child(preview);

	preview_note = memnew(Label);
	preview_note->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	preview_note->set_text(TTR("Select a pass or draw call to see the render target right after it."));
	side->add_child(preview_note);

	details = memnew(RichTextLabel);
	details->set_use_bbcode(true);
	details->set_selection_enabled(true);
	details->set_v_size_flags(SIZE_EXPAND_FILL);
	side->add_child(details);
	split->set_split_offset(-300 * EDSCALE);

	set_enabled(false);
}
