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
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/gui/box_container.h"
#include "scene/gui/center_container.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/label.h"
#include "scene/gui/progress_bar.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/packed_scene.h"
#include "servers/rendering/renderer_geometry_instance.h"
#include "servers/rendering/rendering_server.h"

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
	if (hold_timeout > 0.0f && RenderShaderCompile::is_async_possible()) {
		// Moving the screen out of its parent is done between frames, not from inside the warm-up's own update.
		callable_mp(this, &ShaderWarmupScreen::_switch_scene).call_deferred();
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

// Shaders of the new scene's objects need pipelines for one or two frames, so the first picture of the level would show
// placeholders (asynchronous shader compilation). Opening the scene and keeping this screen on top until they are gone
// hides that. The level itself already runs underneath: its scripts, physics and animations see nothing unusual.
static constexpr uint64_t HOLD_MIN_FRAMES = 2; // Objects become pending in the first drawn frame of the new scene.

void ShaderWarmupScreen::_set_urgent(bool p_urgent) {
	if (p_urgent == urgent_held) {
		return;
	}
	urgent_held = p_urgent;
	// The player waits for this, so shaders compile with full priority even in the asynchronous shader modes.
	if (p_urgent) {
		RenderShaderCompile::urgent_requests.increment();
	} else {
		RenderShaderCompile::urgent_requests.decrement();
	}
}

void ShaderWarmupScreen::_begin_hold() {
	SceneTree *tree = get_tree();
	Window *root = tree->get_root();
	Node *old_parent = get_parent();

	CanvasLayer *layer = memnew(CanvasLayer);
	layer->set_name("ShaderWarmupHold");
	layer->set_layer(128);
	layer->set_process_mode(PROCESS_MODE_ALWAYS);

	if (old_parent) {
		old_parent->remove_child(this);
	}
	if (tree->get_current_scene() == this) {
		// The screen must not be freed with the old scene.
		tree->set_current_scene(nullptr);
	}
	set_process_mode(PROCESS_MODE_ALWAYS);
	layer->add_child(this);
	root->add_child(layer);

	holding = true;
	hold_start_msec = OS::get_singleton()->get_ticks_msec();
	hold_start_frame = Engine::get_singleton()->get_frames_drawn();
	_set_urgent(true);
	if (status_label) {
		status_label->set_text(RTR("Preparing materials..."));
	}
	set_process(true);
}

void ShaderWarmupScreen::_end_hold() {
	holding = false;
	set_process(false);
	_set_urgent(false);
	Node *layer = get_parent();
	if (layer && layer->get_name() == StringName("ShaderWarmupHold")) {
		layer->queue_free();
	} else {
		queue_free();
	}
}

void ShaderWarmupScreen::_switch_scene() {
	SceneTree *tree = get_tree();
	if (!tree || !is_inside_tree()) {
		return;
	}
	// The next scene was read ahead with the rest, so this usually does not wait.
	Ref<PackedScene> scene;
	if (warmup) {
		scene = warmup->get_loaded(next_scene);
	}
	if (scene.is_null()) {
		scene = ResourceLoader::load_scene(next_scene);
	}
	if (scene.is_null()) {
		// Cannot be opened: no hold, the error comes from the loader like without it.
		tree->change_scene_to_file(next_scene);
		return;
	}
	_begin_hold();
	if (tree->change_scene_to_packed(scene) != OK) {
		// Nothing to wait for, but also nothing else to show: stay like a screen without hold does.
		holding = false;
		set_process(false);
		_set_urgent(false);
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
		case NOTIFICATION_PROCESS: {
			if (!holding) {
				return;
			}
			// Only drawn frames advance the shaders, so a window that is not drawn (minimized, covered) is covered by the time limit.
			// There is no frame limit: at a high frame rate any number of frames passes in a fraction of the time limit.
			const uint64_t frames = Engine::get_singleton()->get_frames_drawn() - hold_start_frame;
			const uint64_t elapsed = OS::get_singleton()->get_ticks_msec() - hold_start_msec;
			const bool ready = frames >= HOLD_MIN_FRAMES && RenderingServer::get_singleton()->get_pending_shader_compilations() == 0;
			if (ready || elapsed >= (uint64_t)(hold_timeout * 1000.0f)) {
				_end_hold();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_set_urgent(false);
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
	ClassDB::bind_method(D_METHOD("set_hold_timeout", "seconds"), &ShaderWarmupScreen::set_hold_timeout);
	ClassDB::bind_method(D_METHOD("get_hold_timeout"), &ShaderWarmupScreen::get_hold_timeout);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "warm_up_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":*.tscn,*.scn,*.tres,*.res,*.material,*.mesh"), "set_warm_up_paths", "get_warm_up_paths");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "preload_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":"), "set_preload_paths", "get_preload_paths");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "next_scene", PROPERTY_HINT_FILE, "*.tscn,*.scn"), "set_next_scene", "get_next_scene");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hold_timeout", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater,suffix:s"), "set_hold_timeout", "get_hold_timeout");
}

ShaderWarmupScreen::ShaderWarmupScreen() {
}
