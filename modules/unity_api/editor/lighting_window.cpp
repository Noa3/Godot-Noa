/**************************************************************************/
/*  lighting_window.cpp                                                   */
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

#ifdef TOOLS_ENABLED

#include "lighting_window.h"

#include "extension_catalog.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/3d/lightmap_gi_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/progress_bar.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/spin_box.h"

#include "modules/modules_enabled.gen.h"

static const char *SETTING_DENOISER = "rendering/lightmapping/denoising/denoiser";

String LightingWindow::_format_duration(double p_msec) {
	const int seconds = int(Math::round(p_msec / 1000.0));
	if (seconds < 60) {
		return vformat(TTR("%d s"), MAX(seconds, 1));
	}
	if (seconds < 3600) {
		return vformat(TTR("%d min %02d s"), seconds / 60, seconds % 60);
	}
	return vformat(TTR("%d h %02d min"), seconds / 3600, (seconds % 3600) / 60);
}

LightmapGI *LightingWindow::_get_current() const {
	return Object::cast_to<LightmapGI>(ObjectDB::get_instance(current));
}

void LightingWindow::_find_nodes(Node *p_node, Vector<LightmapGI *> &r_nodes) const {
	LightmapGI *gi = Object::cast_to<LightmapGI>(p_node);
	if (gi) {
		r_nodes.push_back(gi);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_find_nodes(p_node->get_child(i), r_nodes);
	}
}

void LightingWindow::_queue_refresh() {
	if (refresh_queued) {
		return;
	}
	refresh_queued = true;
	callable_mp(this, &LightingWindow::_refresh).call_deferred();
}

void LightingWindow::_set_property(const StringName &p_property, const Variant &p_value) {
	if (updating) {
		return;
	}
	LightmapGI *gi = _get_current();
	ERR_FAIL_NULL(gi);
	if (gi->get(p_property) == p_value) {
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Lighting Setting"), UndoRedo::MERGE_ENDS, gi);
	ur->add_do_property(gi, p_property, p_value);
	ur->add_undo_property(gi, p_property, gi->get(p_property));
	ur->commit_action();
}

void LightingWindow::_value_changed(const Variant &p_value, const StringName &p_property) {
	_set_property(p_property, p_value);
}

void LightingWindow::_apply_preset(int p_index) {
	LightmapGI *gi = _get_current();
	if (!gi || p_index <= 0) {
		return;
	}
	struct Values {
		int quality;
		int bounces;
		bool supersampling;
		bool denoiser;
		float indirect;
	};
	// Fast preview: look at the light in minutes. Balanced: the default. Final: what ships.
	static const Values presets[] = {
		{ 0, 1, false, true, 1.0f },
		{ 1, 3, false, true, 1.0f },
		{ 2, 4, false, true, 1.0f },
	};
	const Values &v = presets[CLAMP(p_index - 1, 0, 2)];
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Apply Lighting Preset"), UndoRedo::MERGE_DISABLE, gi);
	const struct {
		const char *name;
		Variant value;
	} changes[] = {
		{ "quality", v.quality },
		{ "bounces", v.bounces },
		{ "supersampling", v.supersampling },
		{ "use_denoiser", v.denoiser },
		{ "bounce_indirect_energy", v.indirect },
	};
	for (const auto &c : changes) {
		ur->add_do_property(gi, c.name, c.value);
		ur->add_undo_property(gi, c.name, gi->get(c.name));
	}
	ur->commit_action();
	updating = true;
	preset->select(0);
	updating = false;
}

void LightingWindow::_denoiser_method_selected(int p_index) {
	if (updating) {
		return;
	}
	ProjectSettings::get_singleton()->set_setting(SETTING_DENOISER, p_index);
	ProjectSettings::get_singleton()->save();
	_queue_refresh();
}

void LightingWindow::_node_picked(int p_index) {
	current = ObjectID(uint64_t(node_picker->get_item_metadata(p_index)));
	_queue_refresh();
}

void LightingWindow::_create_node() {
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	if (!root) {
		EditorNode::get_singleton()->show_warning(TTR("Open a 3D scene first."));
		return;
	}
	LightmapGI *gi = memnew(LightmapGI);
	gi->set_name("LightmapGI");
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Add LightmapGI"), UndoRedo::MERGE_DISABLE, root);
	ur->add_do_method(root, "add_child", gi, true);
	ur->add_do_method(gi, "set_owner", root);
	ur->add_do_reference(gi);
	ur->add_undo_method(root, "remove_child", gi);
	ur->commit_action();
	current = gi->get_instance_id();
	_queue_refresh();
}

void LightingWindow::_select_node() {
	LightmapGI *gi = _get_current();
	if (gi) {
		EditorInterface::get_singleton()->edit_node(gi);
	}
}

void LightingWindow::_bake() {
	LightmapGI *gi = _get_current();
	if (!gi) {
		return;
	}
	LightmapGIEditorPlugin::bake_lightmap(gi);
	_update_bake_progress();
	_queue_refresh();
}

// While a background bake runs the button cancels it and a bar shows the step; the editor stays usable.
void LightingWindow::_update_bake_progress() {
	const bool baking = LightmapGIEditorPlugin::is_baking();
	bake_progress->set_visible(baking);
	bake_step->set_visible(baking);
	bake_button->set_text(baking ? TTR("Cancel Bake") : TTR("Bake Lightmaps"));
	if (baking) {
		float progress;
		String step;
		LightmapGIEditorPlugin::get_bake_progress(progress, step);
		bake_progress->set_value(progress * 100.0);
		bake_step->set_text(step);
	}
	set_process(baking);
}

bool LightingWindow::is_baking() const {
	return LightmapGIEditorPlugin::is_baking();
}

void LightingWindow::cancel_bake() {
	LightmapGIEditorPlugin::cancel_bake();
}

bool LightingWindow::_is_oidn_available() const {
	const String configured = EDITOR_GET("filesystem/tools/oidn/oidn_denoise_path");
	if (!configured.is_empty() && (FileAccess::exists(configured) || DirAccess::dir_exists_absolute(configured))) {
		return true;
	}
	const String exe = OS::get_singleton()->get_name() == "Windows" ? "bin/oidnDenoise.exe" : "bin/oidnDenoise";
	return !ExtensionCatalog::find_tool_file("oidn", exe, ExtensionCatalog::get_tools_dir()).is_empty();
}

void LightingWindow::_refresh() {
	refresh_queued = false;
	updating = true;

	Node *root = EditorNode::get_singleton()->get_edited_scene();
	Vector<LightmapGI *> nodes;
	if (root) {
		_find_nodes(root, nodes);
	}

	node_picker->clear();
	int selected = -1;
	for (int i = 0; i < nodes.size(); i++) {
		node_picker->add_item(String(root->get_path_to(nodes[i])));
		node_picker->set_item_metadata(i, uint64_t(nodes[i]->get_instance_id()));
		if (nodes[i]->get_instance_id() == current) {
			selected = i;
		}
	}
	if (selected < 0 && !nodes.is_empty()) {
		selected = 0;
		current = nodes[0]->get_instance_id();
	}
	if (selected >= 0) {
		node_picker->select(selected);
	}
	LightmapGI *gi = _get_current();
	if (nodes.is_empty()) {
		gi = nullptr;
	}

	node_picker->set_visible(gi != nullptr);
	create_button->set_visible(gi == nullptr);
	select_button->set_visible(gi != nullptr);
	grid->set_visible(gi != nullptr);
	Object::cast_to<Control>(preset->get_parent())->set_visible(gi != nullptr);
	bake_button->set_disabled(gi == nullptr);
	scene_info->set_visible(true);
	cost_info->set_visible(gi != nullptr);

	if (!gi) {
		estimated_msec = 0.0;
		scene_info->set_text(root ? TTR("This scene has no LightmapGI node. Add one to bake light into lightmaps.") : TTR("Open a 3D scene to see its lighting."));
		updating = false;
		return;
	}

	const int rays[4] = {
		LightmapBakeEstimate::get_ray_count_for_quality(0),
		LightmapBakeEstimate::get_ray_count_for_quality(1),
		LightmapBakeEstimate::get_ray_count_for_quality(2),
		LightmapBakeEstimate::get_ray_count_for_quality(3),
	};
	const char *names[4] = { TTRC("Low"), TTRC("Medium"), TTRC("High"), TTRC("Ultra") };
	quality->clear();
	for (int i = 0; i < 4; i++) {
		quality->add_item(vformat(TTR("%s (%d rays per texel)"), TTR(names[i]), rays[i]));
	}
	quality->select(gi->get_bake_quality());
	bounces->set_value(gi->get_bounces());
	indirect->set_value(gi->get_bounce_indirect_energy());
	resolution->set_value(gi->get_texel_scale());
	directional->set_pressed(gi->is_directional());
	supersampling->set_pressed(gi->is_supersampling_enabled());
	supersampling_factor->set_value(gi->get_supersampling_factor());
	supersampling_factor->set_editable(gi->is_supersampling_enabled());
	max_size->set_value(gi->get_max_texture_size());
	use_denoiser->set_pressed(gi->is_using_denoiser());
	denoiser_method->select(LightmapBakeEstimate::is_oidn_selected() ? 1 : 0);
	denoiser_method->set_disabled(!gi->is_using_denoiser());
	denoiser_range->set_value(gi->get_denoiser_range());
	denoiser_range->set_editable(gi->is_using_denoiser() && !LightmapBakeEstimate::is_oidn_selected());
	probes->select(gi->get_generate_probes());
	interior->set_pressed(gi->is_interior());

	// What takes part in the bake.
	const Node *scan_root = gi->get_parent() ? gi->get_parent() : root;
	const LightmapBakeEstimate::Scan scan = LightmapBakeEstimate::scan(scan_root);
	String info;
	{
		// Is the baked light still what the scene looks like? A bake always recomputes the whole atlas, because
		// the bounces tie all objects together; this only says whether and what changed since the last one.
		const Dictionary changes = gi->get_bake_changes(const_cast<Node *>(scan_root));
		if (!bool(changes["baked"])) {
			info = TTR("[b]Lighting:[/b] not baked yet.") + "\n";
		} else if (!bool(changes["known"])) {
			info = TTR("[b]Lighting:[/b] baked by an older version, bake again to track what changes afterwards.") + "\n";
		} else if (bool(changes["up_to_date"])) {
			info = TTR("[b]Lighting:[/b] up to date. Moved objects, lights and settings are tracked; changed materials and sky textures are not.") + "\n";
		} else {
			Vector<String> parts;
			const int meshes_moved = int(changes["meshes_changed"]);
			const int meshes_added = int(changes["meshes_added"]);
			const int meshes_removed = int(changes["meshes_removed"]);
			const int lights_changed = int(changes["lights_changed"]);
			const int lights_added = int(changes["lights_added"]);
			const int lights_removed = int(changes["lights_removed"]);
			if (meshes_moved > 0) {
				parts.push_back(vformat(TTRN("%d mesh moved or changed", "%d meshes moved or changed", meshes_moved), meshes_moved));
			}
			if (meshes_added > 0) {
				parts.push_back(vformat(TTRN("%d mesh added", "%d meshes added", meshes_added), meshes_added));
			}
			if (meshes_removed > 0) {
				parts.push_back(vformat(TTRN("%d mesh removed", "%d meshes removed", meshes_removed), meshes_removed));
			}
			if (lights_changed > 0) {
				parts.push_back(vformat(TTRN("%d light changed", "%d lights changed", lights_changed), lights_changed));
			}
			if (lights_added > 0) {
				parts.push_back(vformat(TTRN("%d light added", "%d lights added", lights_added), lights_added));
			}
			if (lights_removed > 0) {
				parts.push_back(vformat(TTRN("%d light removed", "%d lights removed", lights_removed), lights_removed));
			}
			if (bool(changes["probes"])) {
				parts.push_back(TTR("probe positions changed"));
			}
			if (bool(changes["settings"])) {
				parts.push_back(TTR("bake settings changed"));
			}
			info = "[color=#e6b450][b]" + TTR("Lighting is out of date:") + "[/b] " + String(", ").join(parts) + ".[/color]\n";
		}
	}
	{
		const Dictionary touching = gi->get_touching_meshes(const_cast<Node *>(scan_root));
		const int pairs = int(touching["pairs"]);
		if (pairs > 0) {
			info += "[color=#e6b450]" + vformat(TTRN("%d pair of large meshes only touches (for example %s and %s).", "%d pairs of large meshes only touch (for example %s and %s).", pairs), pairs, String(touching["first_a"]), String(touching["first_b"])) + " " +
					TTR("A thin line of wrong light can show at such a seam. Let the parts overlap by a few centimeters, for example push the wall into the floor.") + "[/color]\n";
		}
	}
	{
		// The renderer draws baked light from a limited number of LightmapGI nodes at once; the meshes of further
		// nodes in view are drawn without it.
		int lightmap_nodes = 0;
		LocalVector<const Node *> todo;
		todo.push_back(root);
		while (!todo.is_empty()) {
			const Node *n = todo[todo.size() - 1];
			todo.remove_at(todo.size() - 1);
			if (Object::cast_to<LightmapGI>(n)) {
				lightmap_nodes++;
			}
			for (int i = 0; i < n->get_child_count(); i++) {
				todo.push_back(n->get_child(i));
			}
		}
		const int max_visible = CLAMP(int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/max_visible_lightmaps")), 8, 32);
		if (lightmap_nodes > max_visible) {
			info += "[color=#e6b450]" + vformat(TTR("This scene has %d LightmapGI nodes, but only %d can show their baked light at the same time. The meshes of the others lose it when they are in view. Bake the level in fewer nodes (one node with many meshes costs nothing extra) or raise Project Settings > Rendering > Lightmapping > Lightmap GI > Max Visible Lightmaps (up to 32, devices with few textures per shader stage stay at 8)."), lightmap_nodes, max_visible) + "[/color]\n";
		}
	}
	info += vformat(TTR("[b]Takes part:[/b] %d meshes (GI mode Static, with UV2), %d baked lights, %d probes."), scan.baked_meshes, scan.baked_lights, scan.probes);
	if (scan.meshes_without_uv2 > 0) {
		info += "\n[color=#e6b450]" + vformat(TTR("%d static meshes are skipped: they have no UV2 or no normals. Use Mesh > Unwrap UV2 for Lightmap/AO, or turn on Add UV2 on the primitive."), scan.meshes_without_uv2) + "[/color]";
	}
	info += "\n" + vformat(TTR("Not baked: %d meshes with GI mode Dynamic (lit by probes), %d with GI mode Disabled. %d dynamic lights (only used for the shadow mask)."), scan.dynamic_meshes, scan.disabled_meshes, scan.shadowmask_lights);
	if (gi->is_using_denoiser() && LightmapBakeEstimate::is_oidn_selected() && !_is_oidn_available()) {
		info += "\n[color=#e6b450]" + TTR("The OIDN denoiser is selected but not installed. Install it in the Package Manager (Project > Tools > Package Manager > OIDN) or choose JNLM.") + "[/color]";
	}
	scene_info->set_text(info);

	// What it costs.
	const LightmapBakeEstimate::Settings settings = LightmapBakeEstimate::settings_from(gi);
	const LightmapBakeEstimate::Calibration calibration = LightmapGIEditorPlugin::get_calibration();
	const LightmapBakeEstimate::Estimate est = LightmapBakeEstimate::estimate(scan, settings, calibration);
	estimated_msec = est.msec_total;
	String cost = vformat(TTR("[b]Atlas:[/b] about %s texels, about %s of graphics memory while baking."),
			String::num_int64(int64_t(est.atlas_texels)).replace(",", ""), String::humanize_size(uint64_t(est.memory_bytes)));
	if (est.memory_bytes > 3.0 * 1024 * 1024 * 1024) {
		cost += "\n[color=#e6b450]" + TTR("This may not fit into the memory of many graphics cards. Lower the resolution scale or the supersampling, or split the scene into several LightmapGI nodes.") + "[/color]";
	}
	if (est.calibrated) {
		cost += "\n" + vformat(TTR("[b]Estimated time:[/b] %s (direct %s, indirect %s, denoising %s, other %s)."), _format_duration(est.msec_total), _format_duration(est.msec_direct), _format_duration(est.msec_indirect), _format_duration(est.msec_denoise), _format_duration(est.msec_other));
		if (settings.bounces > 0 && est.msec_indirect > 0.0) {
			cost += "\n" + vformat(TTR("One more bounce would add about %s. Paths end early, so every further bounce adds less time and less light."), _format_duration(est.msec_per_extra_bounce));
		} else if (settings.bounces == 0) {
			cost += "\n" + vformat(TTR("Bounces are off, only direct light is baked. One bounce would add about %s."), _format_duration(est.atlas_texels * settings.ray_count * calibration.ms_indirect));
		}
	} else {
		cost += "\n" + TTR("[b]Time:[/b] unknown until a lightmap has been baked on this computer. After the first bake this shows an estimate for every setting.");
		if (settings.bounces > 0) {
			cost += "\n" + vformat(TTR("Cost ratio: the indirect pass is about %d times the work of the direct pass. Paths end early, so every further bounce adds less."), int(est.units_direct > 0.0 ? est.units_indirect / est.units_direct : 0.0));
		}
	}
	const Dictionary stats = gi->get_last_bake_stats();
	if (stats.has("total_msec")) {
		cost += "\n" + vformat(TTR("[b]Last bake in this session:[/b] %s."), _format_duration(double(stats["total_msec"])));
	}
	cost_info->set_text(cost);

	updating = false;
}

void LightingWindow::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			EditorNode::get_singleton()->connect("scene_changed", callable_mp(this, &LightingWindow::_queue_refresh));
			EditorUndoRedoManager::get_singleton()->connect("version_changed", callable_mp(this, &LightingWindow::_queue_refresh));
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_tree()) {
				_queue_refresh();
				_update_bake_progress();
			}
		} break;
		case NOTIFICATION_PROCESS: {
			const bool was_baking = bake_progress->is_visible();
			_update_bake_progress();
			if (was_baking && !LightmapGIEditorPlugin::is_baking()) {
				_queue_refresh();
			}
		} break;
	}
}

double LightingWindow::get_estimated_msec() const {
	return estimated_msec;
}

String LightingWindow::get_info_text() const {
	return scene_info->get_parsed_text() + "\n" + cost_info->get_parsed_text();
}

void LightingWindow::_bind_methods() {
	ClassDB::bind_method(D_METHOD("refresh"), &LightingWindow::_refresh);
	ClassDB::bind_method(D_METHOD("bake"), &LightingWindow::_bake);
	ClassDB::bind_method(D_METHOD("get_info_text"), &LightingWindow::get_info_text);
	ClassDB::bind_method(D_METHOD("get_estimated_msec"), &LightingWindow::get_estimated_msec);
	ClassDB::bind_method(D_METHOD("is_baking"), &LightingWindow::is_baking);
	ClassDB::bind_method(D_METHOD("cancel_bake"), &LightingWindow::cancel_bake);
}

LightingWindow::LightingWindow() {
	set_name(TTRC("Lighting"));
	set_icon_name("Bake");
	set_default_slot(EditorDock::DOCK_SLOT_RIGHT_UL);
	set_available_layouts(EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);

	ScrollContainer *scroll = memnew(ScrollContainer);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	add_child(scroll);
	VBoxContainer *vb = memnew(VBoxContainer);
	vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	scroll->add_child(vb);

	HBoxContainer *top = memnew(HBoxContainer);
	vb->add_child(top);
	node_picker = memnew(OptionButton);
	node_picker->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	node_picker->set_clip_text(true);
	node_picker->connect("item_selected", callable_mp(this, &LightingWindow::_node_picked));
	top->add_child(node_picker);
	create_button = memnew(Button(TTR("Add LightmapGI to the Scene")));
	create_button->connect(SceneStringName(pressed), callable_mp(this, &LightingWindow::_create_node));
	top->add_child(create_button);
	select_button = memnew(Button(TTR("Select")));
	select_button->set_tooltip_text(TTR("Select the LightmapGI node and show all its properties in the Inspector."));
	select_button->connect(SceneStringName(pressed), callable_mp(this, &LightingWindow::_select_node));
	top->add_child(select_button);

	HBoxContainer *preset_row = memnew(HBoxContainer);
	vb->add_child(preset_row);
	preset_row->add_child(memnew(Label(TTR("Preset"))));
	preset = memnew(OptionButton);
	preset->add_item(TTR("Choose..."));
	preset->add_item(TTR("Fast preview (low quality, 1 bounce)"));
	preset->add_item(TTR("Balanced (medium quality, 3 bounces)"));
	preset->add_item(TTR("Final (high quality, 4 bounces)"));
	preset->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	preset->connect("item_selected", callable_mp(this, &LightingWindow::_apply_preset));
	preset_row->add_child(preset);

	grid = memnew(GridContainer);
	grid->set_columns(2);
	grid->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(grid);

	auto add_label = [&](const String &p_text, const String &p_tooltip) {
		Label *l = memnew(Label(p_text));
		l->set_tooltip_text(p_tooltip);
		l->set_mouse_filter(Control::MOUSE_FILTER_STOP);
		grid->add_child(l);
	};
	auto make_spin = [&](double p_min, double p_max, double p_step, bool p_greater = false) {
		SpinBox *s = memnew(SpinBox);
		s->set_custom_minimum_size(Size2(90, 0) * EDSCALE);
		s->set_min(p_min);
		s->set_max(p_max);
		s->set_step(p_step);
		s->set_allow_greater(p_greater);
		s->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		grid->add_child(s);
		return s;
	};

	add_label(TTR("Quality"), TTR("Rays per texel for direct light and bounces. The numbers are the project settings rendering/lightmapping/bake_quality/*."));
	quality = memnew(OptionButton);
	quality->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(quality);
	add_label(TTR("Bounces"), TTR("How often light may bounce. 0 bakes direct light only. The first bounce adds most of the visible indirect light."));
	bounces = make_spin(0, 16, 1, true);
	add_label(TTR("Indirect Intensity"), TTR("Multiplier for the light that bounces (LightmapGI.bounce_indirect_energy). Per light: Light3D.light_indirect_energy."));
	indirect = make_spin(0, 2, 0.01, true);
	add_label(TTR("Resolution Scale"), TTR("Multiplies the lightmap texels of every mesh (LightmapGI.texel_scale). Per mesh: GeometryInstance3D.gi_lightmap_texel_scale."));
	resolution = make_spin(0.01, 100, 0.01);
	add_label(TTR("Directional"), TTR("Also stores the direction of the light, for normal maps and rough reflections. About four times the memory."));
	directional = memnew(CheckBox);
	grid->add_child(directional);
	add_label(TTR("Supersampling"), TTR("Bakes at a higher resolution and scales down. Memory grows with the square of the factor."));
	supersampling = memnew(CheckBox);
	grid->add_child(supersampling);
	add_label(TTR("Supersampling Factor"), "");
	supersampling_factor = make_spin(1, 8, 1);
	add_label(TTR("Max Lightmap Size"), TTR("Largest size of one lightmap texture."));
	max_size = make_spin(2048, 16384, 1);
	add_label(TTR("Denoiser"), TTR("Removes the noise that few rays leave. JNLM runs on the graphics card; OIDN is a program you install once (Project > Tools > Package Manager)."));
	use_denoiser = memnew(CheckBox);
	grid->add_child(use_denoiser);
	add_label(TTR("Denoiser Method"), TTR("Project setting rendering/lightmapping/denoising/denoiser."));
	denoiser_method = memnew(OptionButton);
	denoiser_method->add_item("JNLM");
	denoiser_method->add_item("OIDN");
	denoiser_method->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	denoiser_method->connect("item_selected", callable_mp(this, &LightingWindow::_denoiser_method_selected));
	grid->add_child(denoiser_method);
	add_label(TTR("Denoiser Range"), TTR("Search window of JNLM in texels. Larger is smoother and slower."));
	denoiser_range = make_spin(1, 20, 1);
	add_label(TTR("Light Probes"), TTR("Probes for dynamic objects, generated every N cells of the scene bounds."));
	probes = memnew(OptionButton);
	probes->add_item(TTR("Disabled"));
	probes->add_item(TTR("Every 4 cells"));
	probes->add_item(TTR("Every 8 cells"));
	probes->add_item(TTR("Every 16 cells"));
	probes->add_item(TTR("Every 32 cells"));
	probes->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(probes);
	add_label(TTR("Interior"), TTR("Scene is closed: skip the environment light that reaches probes from outside."));
	interior = memnew(CheckBox);
	grid->add_child(interior);

	// Wire the controls to the properties of the LightmapGI node. Every change is an undo step.
	quality->connect("item_selected", callable_mp(this, &LightingWindow::_value_changed).bind("quality"));
	bounces->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("bounces"));
	indirect->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("bounce_indirect_energy"));
	resolution->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("texel_scale"));
	directional->connect("toggled", callable_mp(this, &LightingWindow::_value_changed).bind("directional"));
	supersampling->connect("toggled", callable_mp(this, &LightingWindow::_value_changed).bind("supersampling"));
	supersampling_factor->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("supersampling_factor"));
	max_size->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("max_texture_size"));
	use_denoiser->connect("toggled", callable_mp(this, &LightingWindow::_value_changed).bind("use_denoiser"));
	denoiser_range->connect("value_changed", callable_mp(this, &LightingWindow::_value_changed).bind("denoiser_range"));
	probes->connect("item_selected", callable_mp(this, &LightingWindow::_value_changed).bind("generate_probes_subdiv"));
	interior->connect("toggled", callable_mp(this, &LightingWindow::_value_changed).bind("interior"));

	HBoxContainer *buttons = memnew(HBoxContainer);
	vb->add_child(buttons);
	bake_button = memnew(Button(TTR("Bake Lightmaps")));
	bake_button->connect(SceneStringName(pressed), callable_mp(this, &LightingWindow::_bake));
	buttons->add_child(bake_button);
	bake_progress = memnew(ProgressBar);
	bake_progress->set_visible(false);
	bake_progress->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	buttons->add_child(bake_progress);
	bake_step = memnew(Label);
	bake_step->set_visible(false);
	bake_step->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	vb->add_child(bake_step);
#ifndef MODULE_LIGHTMAPPER_RD_ENABLED
	bake_button->set_disabled(true);
	bake_button->set_tooltip_text(TTR("Lightmaps cannot be baked, as the `lightmapper_rd` module was disabled at compile-time."));
#endif

	scene_info = memnew(RichTextLabel);
	scene_info->set_use_bbcode(true);
	scene_info->set_fit_content(true);
	scene_info->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(scene_info);
	cost_info = memnew(RichTextLabel);
	cost_info->set_use_bbcode(true);
	cost_info->set_fit_content(true);
	cost_info->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(cost_info);
}

void LightingPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(LightingWindow);
}

void LightingPlugin::_open() {
	window->make_visible();
}

LightingPlugin::LightingPlugin() {
	window = memnew(LightingWindow);
	window->set_custom_minimum_size(Size2(320, 0) * EDSCALE);
	EditorDockManager::get_singleton()->add_dock(window);
	window->close();
	add_tool_menu_item(TTRC("Lighting..."), callable_mp(this, &LightingPlugin::_open));
}

LightingPlugin::~LightingPlugin() {
	remove_tool_menu_item(TTRC("Lighting..."));
}

#endif // TOOLS_ENABLED
