/**************************************************************************/
/*  shader_warmup_screen.cpp                                              */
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

#include "shader_warmup_screen.h"

#include "shader_warmup.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/box_container.h"
#include "scene/gui/center_container.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/label.h"
#include "scene/gui/progress_bar.h"
#include "scene/main/scene_tree.h"
#include "scene/resources/packed_scene.h"

void ShaderWarmupScreen::set_title(const String &p_title) {
	title = p_title;
}

void ShaderWarmupScreen::_on_progress(float p_progress, const String &p_status) {
	if (bar) {
		bar->set_value(p_progress * 100.0);
	}
	if (status_label) {
		status_label->set_text(p_status.get_file());
	}
}

void ShaderWarmupScreen::_on_finished(bool p_skipped) {
	if (next_scene.is_empty() || !get_tree()) {
		return;
	}
	// The next scene was read ahead with the rest, so this usually does not wait.
	Ref<PackedScene> scene;
	if (warmup) {
		scene = warmup->get_loaded(next_scene);
	}
	if (scene.is_valid()) {
		get_tree()->change_scene_to_packed(scene);
	} else {
		get_tree()->change_scene_to_file(next_scene);
	}
}

void ShaderWarmupScreen::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			set_anchors_and_offsets_preset(PRESET_FULL_RECT);

			ColorRect *background = memnew(ColorRect);
			background->set_color(Color(0.11, 0.11, 0.12));
			background->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
			add_child(background);

			CenterContainer *center = memnew(CenterContainer);
			center->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
			add_child(center);

			VBoxContainer *box = memnew(VBoxContainer);
			box->set_custom_minimum_size(Size2(420, 0));
			center->add_child(box);

			Label *title_label = memnew(Label);
			title_label->set_text(title.is_empty() ? RTR("Preparing graphics...") : title);
			title_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
			box->add_child(title_label);

			bar = memnew(ProgressBar);
			bar->set_show_percentage(false);
			bar->set_custom_minimum_size(Size2(0, 12));
			box->add_child(bar);

			status_label = memnew(Label);
			status_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
			status_label->set_modulate(Color(1, 1, 1, 0.5));
			box->add_child(status_label);

			warmup = memnew(ShaderWarmup);
			warmup->set_autostart(false);
			warmup->set_warm_up_paths(warm_up_paths);
			PackedStringArray preload = preload_paths;
			if (!next_scene.is_empty() && !preload.has(next_scene) && !warm_up_paths.has(next_scene)) {
				preload.push_back(next_scene);
			}
			warmup->set_preload_paths(preload);
			warmup->connect("progress_changed", callable_mp(this, &ShaderWarmupScreen::_on_progress));
			warmup->connect("finished", callable_mp(this, &ShaderWarmupScreen::_on_finished));
			add_child(warmup);
			warmup->start();
		} break;
	}
}

void ShaderWarmupScreen::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_warm_up_paths", "paths"), &ShaderWarmupScreen::set_warm_up_paths);
	ClassDB::bind_method(D_METHOD("get_warm_up_paths"), &ShaderWarmupScreen::get_warm_up_paths);
	ClassDB::bind_method(D_METHOD("set_preload_paths", "paths"), &ShaderWarmupScreen::set_preload_paths);
	ClassDB::bind_method(D_METHOD("get_preload_paths"), &ShaderWarmupScreen::get_preload_paths);
	ClassDB::bind_method(D_METHOD("set_next_scene", "path"), &ShaderWarmupScreen::set_next_scene);
	ClassDB::bind_method(D_METHOD("get_next_scene"), &ShaderWarmupScreen::get_next_scene);
	ClassDB::bind_method(D_METHOD("set_title", "title"), &ShaderWarmupScreen::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &ShaderWarmupScreen::get_title);
	ClassDB::bind_method(D_METHOD("get_warmup"), &ShaderWarmupScreen::get_warmup);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "warm_up_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":*.tscn,*.scn,*.tres,*.res,*.material,*.mesh"), "set_warm_up_paths", "get_warm_up_paths");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "preload_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":"), "set_preload_paths", "get_preload_paths");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "next_scene", PROPERTY_HINT_FILE, "*.tscn,*.scn"), "set_next_scene", "get_next_scene");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
}

ShaderWarmupScreen::ShaderWarmupScreen() {
}
