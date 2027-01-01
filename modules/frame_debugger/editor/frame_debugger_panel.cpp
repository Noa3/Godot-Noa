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
#include "scene/gui/color_rect.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tab_container.h"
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
		// A new game starts with the culling view off.
		updating_culling_controls = true;
		culling_enabled_check->set_pressed(false);
		culling_freeze_check->set_pressed(false);
		updating_culling_controls = false;
		culling_status->set_text(TTR("Start the game and tick \"Show culling view\"."));
	}
	culling_enabled_check->set_disabled(!p_enabled);
	_update_buttons();
}

String FrameDebuggerPanel::_reason_name(int p_reason) {
	switch (p_reason) {
		case CullingView::REASON_LAYER: {
			return TTR("Layer mask");
		}
		case CullingView::REASON_ROOM: {
			return TTR("Room or hidden by script");
		}
		case CullingView::REASON_FRUSTUM: {
			return TTR("Outside the view");
		}
		case CullingView::REASON_FAR_PLANE: {
			return TTR("Too far (far plane)");
		}
		case CullingView::REASON_VISIBILITY_RANGE: {
			return TTR("Visibility range");
		}
		case CullingView::REASON_SMALL: {
			return TTR("Too small");
		}
		case CullingView::REASON_OCCLUSION: {
			return TTR("Occluded");
		}
	}
	return String();
}

String FrameDebuggerPanel::_reason_tooltip(int p_reason) {
	switch (p_reason) {
		case CullingView::REASON_LAYER: {
			return TTR("The camera's cull mask does not contain the layer of the object. Off by default: it is usually meant.");
		}
		case CullingView::REASON_ROOM: {
			return TTR("Hidden by room culling (Room3D) or by RenderingServer.instance_set_cull_hidden().");
		}
		case CullingView::REASON_FRUSTUM: {
			return TTR("Outside the left, right, top or bottom of the view, or behind the camera. Off by default: most of a scene is outside the view.");
		}
		case CullingView::REASON_FAR_PLANE: {
			return TTR("Behind the far plane of the camera (Camera3D.far).");
		}
		case CullingView::REASON_VISIBILITY_RANGE: {
			return TTR("Hidden by the visibility range of the object (visibility_range_begin and _end) or of its visibility parent.");
		}
		case CullingView::REASON_SMALL: {
			return TTR("Smaller on screen than rendering/limits/small_object_culling/min_pixels.");
		}
		case CullingView::REASON_OCCLUSION: {
			return TTR("Completely behind an OccluderInstance3D. Needs occlusion culling in the project settings and at least one occluder. The occlusion culling guard switches this off while it costs more than it saves, see the state below.");
		}
	}
	return String();
}

void FrameDebuggerPanel::_send_culling_config() {
	if (session.is_null() || !session->is_active()) {
		return;
	}
	uint32_t mask = 0;
	for (int i = 0; i < CullingView::REASON_MAX; i++) {
		if (culling_reason_checks[i]->is_pressed()) {
			mask |= 1u << i;
		}
	}
	Dictionary config;
	config["enabled"] = culling_enabled_check->is_pressed();
	config["boxes"] = culling_boxes_check->is_pressed();
	config["box_mask"] = (int64_t)mask;
	config["freeze"] = culling_freeze_check->is_pressed();
	config["depth_mip"] = culling_depth_check->is_pressed() ? (int)culling_depth_mip->get_value() : -1;
	Array args;
	args.push_back(config);
	session->send_message("frame_debugger:culling_set", args);
}

void FrameDebuggerPanel::_culling_controls_changed() {
	if (updating_culling_controls) {
		return;
	}
	const bool on = culling_enabled_check->is_pressed();
	culling_boxes_check->set_disabled(!on);
	culling_freeze_check->set_disabled(!on);
	culling_depth_check->set_disabled(!on);
	culling_depth_mip->set_editable(on && culling_depth_check->is_pressed());
	if (!on) {
		culling_summary->set_text(String());
		culling_occlusion_label->set_text(String());
		culling_external_label->set_text(String());
		culling_depth_preview->set_texture(Ref<Texture2D>());
		culling_depth_note->set_text(String());
		for (int i = 0; i < CullingView::REASON_MAX; i++) {
			culling_reason_counts[i]->set_text("-");
		}
		culling_status->set_text(enabled ? TTR("Tick \"Show culling view\" to see why objects are not drawn.") : TTR("Start the game and tick \"Show culling view\"."));
	} else {
		culling_status->set_text(TTR("Waiting for the next frame..."));
	}
	_send_culling_config();
}

void FrameDebuggerPanel::_handle_culling_stats(const Dictionary &p_stats) {
	if (p_stats.get("unavailable", false)) {
		updating_culling_controls = true;
		culling_enabled_check->set_pressed(false);
		updating_culling_controls = false;
		culling_status->set_text(TTR("The culling view needs a renderer that culls a 3D scene. It does not work with --headless."));
		return;
	}
	if (!culling_enabled_check->is_pressed()) {
		return; // A message that was on its way while the view was switched off.
	}
	const int64_t geometry = p_stats.get("geometry", 0);
	const int64_t drawn = p_stats.get("drawn", 0);
	const PackedInt32Array hidden = p_stats.get("hidden", PackedInt32Array());
	int64_t hidden_total = 0;
	for (int i = 0; i < CullingView::REASON_MAX; i++) {
		const int64_t count = i < hidden.size() ? hidden[i] : 0;
		hidden_total += count;
		culling_reason_counts[i]->set_text(_format_count(count));
	}
	culling_summary->set_text(vformat(TTR("%s objects looked at: %s drawn, %s not drawn."), _format_count(geometry), _format_count(drawn), _format_count(hidden_total)));
	const int64_t shown = p_stats.get("boxes_shown", 0);
	const int64_t dropped = p_stats.get("boxes_dropped", 0);
	String status = vformat(TTR("Frame %d."), (int64_t)p_stats.get("frame", 0));
	if (p_stats.get("frozen", false)) {
		status += " " + TTR("The culling camera is frozen: the white frustum in the game is what is culled from.");
	}
	if (dropped > 0) {
		status += " " + vformat(TTR("%s boxes are drawn, %s more were left out."), _format_count(shown), _format_count(dropped));
	}
	culling_status->set_text(status);

	const Dictionary occlusion = p_stats.get("occlusion", Dictionary());
	if (!occlusion.is_empty()) {
		String line = vformat(TTR("Occlusion culling: %s"), String(occlusion.get("state", "")));
		const String reason = occlusion.get("pause_reason", "");
		if (!reason.is_empty()) {
			line += " (" + reason + ")";
		}
		culling_occlusion_label->set_text(line);
	}
	String external_text;
	const Array external = p_stats.get("external", Array());
	for (int i = 0; i < external.size(); i++) {
		const Array entry = external[i];
		if (entry.size() >= 3) {
			external_text += vformat("%s / %s: %s\n", String(entry[0]), String(entry[1]), _format_count((int64_t)entry[2]));
		}
	}
	culling_external_label->set_text(external_text);

	const Vector<uint8_t> png = p_stats.get("depth_png", Vector<uint8_t>());
	if (culling_depth_check->is_pressed() && !png.is_empty()) {
		Ref<Image> image;
		image.instantiate();
		if (image->load_png_from_buffer(png) == OK) {
			culling_depth_preview->set_texture(ImageTexture::create_from_image(image));
			const int mips = p_stats.get("depth_mip_count", 0);
			if (mips > 0) {
				culling_depth_mip->set_max(mips - 1);
			}
			culling_depth_note->set_text(vformat(TTR("Mip %d, %d x %d. Dark is near, white is far or nothing drawn."), (int)p_stats.get("depth_mip", 0), image->get_width(), image->get_height()));
		}
	} else if (culling_depth_check->is_pressed()) {
		culling_depth_preview->set_texture(Ref<Texture2D>());
		culling_depth_note->set_text(TTR("No occlusion buffer: occlusion culling is off in the project settings, or there is no occluder."));
	}
}

void FrameDebuggerPanel::_build_culling_page(Control *p_parent) {
	VBoxContainer *page = memnew(VBoxContainer);
	p_parent->add_child(page);

	HBoxContainer *toolbar = memnew(HBoxContainer);
	page->add_child(toolbar);

	culling_enabled_check = memnew(CheckBox);
	culling_enabled_check->set_text(TTRC("Show culling view"));
	culling_enabled_check->set_tooltip_text(TTRC("Counts why objects are not drawn, and can draw their boxes in the game. Costs nothing while it is off."));
	culling_enabled_check->connect(SceneStringName(toggled), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
	toolbar->add_child(culling_enabled_check);

	culling_boxes_check = memnew(CheckBox);
	culling_boxes_check->set_text(TTRC("Draw boxes in the game"));
	culling_boxes_check->set_tooltip_text(TTRC("Draws the bounding box of every object that is not drawn, in the colour of its reason. The boxes are drawn over everything."));
	culling_boxes_check->set_pressed(true);
	culling_boxes_check->connect(SceneStringName(toggled), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
	toolbar->add_child(culling_boxes_check);

	culling_freeze_check = memnew(CheckBox);
	culling_freeze_check->set_text(TTRC("Freeze culling camera"));
	culling_freeze_check->set_tooltip_text(TTRC("Keeps culling from the camera of this moment while the picture is still drawn from the live camera. Fly away from the frozen frustum (drawn in white) to see what it would hide."));
	culling_freeze_check->connect(SceneStringName(toggled), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
	toolbar->add_child(culling_freeze_check);

	culling_summary = memnew(Label);
	culling_summary->set_h_size_flags(SIZE_EXPAND_FILL);
	culling_summary->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	toolbar->add_child(culling_summary);

	culling_status = memnew(Label);
	culling_status->set_theme_type_variation("HeaderSmall");
	culling_status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	culling_status->set_text(TTR("Start the game and tick \"Show culling view\"."));
	page->add_child(culling_status);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	page->add_child(split);

	VBoxContainer *left = memnew(VBoxContainer);
	left->set_h_size_flags(SIZE_EXPAND_FILL);
	split->add_child(left);

	GridContainer *grid = memnew(GridContainer);
	grid->set_columns(3);
	left->add_child(grid);
	const uint32_t default_mask = CullingView::get_default_box_mask();
	for (int i = 0; i < CullingView::REASON_MAX; i++) {
		ColorRect *swatch = memnew(ColorRect);
		swatch->set_custom_minimum_size(Size2(14, 14) * EDSCALE);
		swatch->set_v_size_flags(SIZE_SHRINK_CENTER);
		swatch->set_color(CullingView::get_reason_color(i));
		grid->add_child(swatch);

		culling_reason_checks[i] = memnew(CheckBox);
		culling_reason_checks[i]->set_text(_reason_name(i));
		culling_reason_checks[i]->set_tooltip_text(_reason_tooltip(i));
		culling_reason_checks[i]->set_pressed((default_mask & (1u << i)) != 0);
		culling_reason_checks[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		culling_reason_checks[i]->connect(SceneStringName(toggled), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
		grid->add_child(culling_reason_checks[i]);

		culling_reason_counts[i] = memnew(Label);
		culling_reason_counts[i]->set_text("-");
		culling_reason_counts[i]->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
		culling_reason_counts[i]->set_custom_minimum_size(Size2(80, 0) * EDSCALE);
		grid->add_child(culling_reason_counts[i]);
	}

	Label *grid_note = memnew(Label);
	grid_note->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	grid_note->set_text(TTR("The ticks choose whose boxes are drawn in the game. The numbers always count every reason."));
	left->add_child(grid_note);

	culling_occlusion_label = memnew(Label);
	culling_occlusion_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	left->add_child(culling_occlusion_label);

	culling_external_label = memnew(Label);
	culling_external_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	left->add_child(culling_external_label);

	VBoxContainer *right = memnew(VBoxContainer);
	right->set_custom_minimum_size(Size2(240 * EDSCALE, 0));
	split->add_child(right);

	HBoxContainer *depth_bar = memnew(HBoxContainer);
	right->add_child(depth_bar);
	culling_depth_check = memnew(CheckBox);
	culling_depth_check->set_text(TTRC("Occlusion buffer"));
	culling_depth_check->set_tooltip_text(TTRC("Shows the depth pyramid that the CPU occlusion culling uses (distance from the camera, dark is near, white is far or empty). Objects are hidden when they lie behind it."));
	culling_depth_check->connect(SceneStringName(toggled), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
	depth_bar->add_child(culling_depth_check);
	Label *mip_label = memnew(Label);
	mip_label->set_text(TTRC("Mip"));
	depth_bar->add_child(mip_label);
	culling_depth_mip = memnew(SpinBox);
	culling_depth_mip->set_min(0);
	culling_depth_mip->set_max(16);
	culling_depth_mip->set_step(1);
	culling_depth_mip->set_editable(false);
	culling_depth_mip->connect(SceneStringName(value_changed), callable_mp(this, &FrameDebuggerPanel::_culling_controls_changed).unbind(1));
	depth_bar->add_child(culling_depth_mip);

	culling_depth_preview = memnew(TextureRect);
	culling_depth_preview->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	culling_depth_preview->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	culling_depth_preview->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	culling_depth_preview->set_custom_minimum_size(Size2(0, 120 * EDSCALE));
	culling_depth_preview->set_v_size_flags(SIZE_EXPAND_FILL);
	right->add_child(culling_depth_preview);

	culling_depth_note = memnew(Label);
	culling_depth_note->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	right->add_child(culling_depth_note);
	split->set_split_offset(-260 * EDSCALE);

	culling_boxes_check->set_disabled(true);
	culling_freeze_check->set_disabled(true);
	culling_depth_check->set_disabled(true);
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
	if (p_message == "frame_debugger:culling") {
		ERR_FAIL_COND_V(p_data.is_empty(), true);
		_handle_culling_stats(p_data[0]);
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

	TabContainer *pages = memnew(TabContainer);
	pages->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(pages);

	VBoxContainer *draw_page = memnew(VBoxContainer);
	pages->add_child(draw_page);
	pages->set_tab_title(0, TTR("Draw Calls"));

	VBoxContainer *culling_page = memnew(VBoxContainer);
	pages->add_child(culling_page);
	pages->set_tab_title(1, TTR("Culling"));
	_build_culling_page(culling_page);

	HBoxContainer *toolbar = memnew(HBoxContainer);
	draw_page->add_child(toolbar);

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
	draw_page->add_child(status_label);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	draw_page->add_child(split);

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
