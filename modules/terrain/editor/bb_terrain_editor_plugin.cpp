/**************************************************************************/
/*  bb_terrain_editor_plugin.cpp                                          */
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

#include "bb_terrain_editor_plugin.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/3d/camera_3d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/spin_box.h"
#include "scene/main/viewport.h"

BBTerrain *BBTerrainEditorPlugin::_get_terrain() const {
	return Object::cast_to<BBTerrain>(ObjectDB::get_instance(terrain_id));
}

bool BBTerrainEditorPlugin::_is_enabled() const {
	BBTerrain *terrain = _get_terrain();
	return enable_button->is_pressed() && terrain && terrain->is_inside_tree() && terrain->get_data().is_valid() && terrain->get_data()->is_valid();
}

bool BBTerrainEditorPlugin::_raycast(Camera3D *p_camera, const Point2 &p_screen, Vector3 &r_hit) const {
	BBTerrain *terrain = _get_terrain();
	if (!terrain || !p_camera) {
		return false;
	}
	const Vector3 hit = terrain->intersect_ray(p_camera->project_ray_origin(p_screen), p_camera->project_ray_normal(p_screen));
	if (Math::is_nan(hit.x) || Math::is_nan(hit.y) || Math::is_nan(hit.z)) {
		return false;
	}
	r_hit = hit;
	return true;
}

void BBTerrainEditorPlugin::_begin_stroke(const Vector3 &p_hit) {
	BBTerrain *terrain = _get_terrain();
	ERR_FAIL_NULL(terrain);
	Ref<BBTerrainData> data = terrain->get_data();
	stroke_mode = (BBTerrainData::BrushMode)mode_option->get_selected_id();
	// The data is shared copy on write, so this snapshot only costs memory once the first dab changes it.
	snapshot_heights = data->get_heights();
	snapshot_splat = data->get_splat_bytes();
	dirty_region = Rect2i();
	flatten_height = p_hit.y - terrain->get_global_position().y;
	painting = true;
}

void BBTerrainEditorPlugin::_dab(const Vector3 &p_hit) {
	BBTerrain *terrain = _get_terrain();
	ERR_FAIL_NULL(terrain);
	Ref<BBTerrainData> data = terrain->get_data();
	const Vector3 local = p_hit - terrain->get_global_position();
	const float radius = radius_spin->get_value();
	float strength = strength_spin->get_value();
	if (stroke_mode == BBTerrainData::BRUSH_RAISE || stroke_mode == BBTerrainData::BRUSH_LOWER) {
		// The slider is a fraction; heights change by a part of the brush size per dab.
		strength *= radius * 0.05f;
	}
	const Rect2i region = data->apply_brush(stroke_mode, Vector2(local.x, local.z), radius, strength, falloff_spin->get_value(), layer_option->get_selected_id(), flatten_height);
	if (region.size.x > 0 && region.size.y > 0) {
		dirty_region = dirty_region.size.x > 0 ? dirty_region.merge(region) : region;
	}
}

void BBTerrainEditorPlugin::_end_stroke() {
	painting = false;
	BBTerrain *terrain = _get_terrain();
	if (!terrain) {
		return;
	}
	Ref<BBTerrainData> data = terrain->get_data();
	const Rect2i region = data->clip_region(dirty_region);
	if (region.size.x <= 0 || region.size.y <= 0) {
		snapshot_heights.clear();
		snapshot_splat.clear();
		return;
	}
	const int res = data->get_resolution();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (stroke_mode == BBTerrainData::BRUSH_PAINT) {
		Vector<uint8_t> before;
		before.resize(region.size.x * region.size.y * 4);
		uint8_t *w = before.ptrw();
		for (int z = 0; z < region.size.y; z++) {
			for (int x = 0; x < region.size.x; x++) {
				for (int c = 0; c < 4; c++) {
					w[(z * region.size.x + x) * 4 + c] = snapshot_splat[((region.position.y + z) * res + region.position.x + x) * 4 + c];
				}
			}
		}
		undo_redo->create_action(TTR("Paint Terrain"), UndoRedo::MERGE_DISABLE, terrain);
		undo_redo->add_do_method(data.ptr(), "set_splat_region", region, data->get_splat_region(region));
		undo_redo->add_undo_method(data.ptr(), "set_splat_region", region, before);
		undo_redo->commit_action(false);
	} else {
		Vector<float> before;
		before.resize(region.size.x * region.size.y);
		float *w = before.ptrw();
		for (int z = 0; z < region.size.y; z++) {
			for (int x = 0; x < region.size.x; x++) {
				w[z * region.size.x + x] = snapshot_heights[(region.position.y + z) * res + region.position.x + x];
			}
		}
		undo_redo->create_action(TTR("Sculpt Terrain"), UndoRedo::MERGE_DISABLE, terrain);
		undo_redo->add_do_method(data.ptr(), "set_height_region", region, data->get_height_region(region));
		undo_redo->add_undo_method(data.ptr(), "set_height_region", region, before);
		undo_redo->commit_action(false);
	}
	snapshot_heights.clear();
	snapshot_splat.clear();
	dirty_region = Rect2i();
}

void BBTerrainEditorPlugin::_on_toggled(bool p_pressed) {
	if (!p_pressed && painting) {
		_end_stroke();
	}
	hover_valid = false;
	update_overlays();
}

void BBTerrainEditorPlugin::_on_mode_changed(int p_index) {
	layer_option->set_visible(mode_option->get_item_id(p_index) == BBTerrainData::BRUSH_PAINT);
}

bool BBTerrainEditorPlugin::handles(Object *p_object) const {
	return Object::cast_to<BBTerrain>(p_object) != nullptr;
}

void BBTerrainEditorPlugin::edit(Object *p_object) {
	if (painting) {
		_end_stroke();
	}
	BBTerrain *terrain = Object::cast_to<BBTerrain>(p_object);
	terrain_id = terrain ? terrain->get_instance_id() : ObjectID();
	hover_valid = false;
}

void BBTerrainEditorPlugin::make_visible(bool p_visible) {
	toolbar->set_visible(p_visible);
	if (!p_visible) {
		if (painting) {
			_end_stroke();
		}
		terrain_id = ObjectID();
		hover_valid = false;
		update_overlays();
	}
}

EditorPlugin::AfterGUIInput BBTerrainEditorPlugin::forward_3d_gui_input(Camera3D *p_camera, const Ref<InputEvent> &p_event) {
	if (!_is_enabled()) {
		return EditorPlugin::AFTER_GUI_INPUT_PASS;
	}
	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) {
			// Alt is the orbit modifier of the 3D editor.
			Vector3 hit;
			if (mb->is_alt_pressed() || !_raycast(p_camera, mb->get_position(), hit)) {
				return EditorPlugin::AFTER_GUI_INPUT_PASS;
			}
			_begin_stroke(hit);
			_dab(hit);
			hover_valid = true;
			hover_position = hit;
			update_overlays();
			return EditorPlugin::AFTER_GUI_INPUT_STOP;
		}
		if (painting) {
			_end_stroke();
			return EditorPlugin::AFTER_GUI_INPUT_STOP;
		}
		return EditorPlugin::AFTER_GUI_INPUT_PASS;
	}

	Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid()) {
		Vector3 hit;
		hover_valid = _raycast(p_camera, mm->get_position(), hit);
		if (hover_valid) {
			hover_position = hit;
		}
		if (painting && hover_valid) {
			_dab(hit);
		}
		update_overlays();
		return painting ? EditorPlugin::AFTER_GUI_INPUT_STOP : EditorPlugin::AFTER_GUI_INPUT_PASS;
	}
	return EditorPlugin::AFTER_GUI_INPUT_PASS;
}

void BBTerrainEditorPlugin::forward_3d_draw_over_viewport(Control *p_overlay) {
	if (!hover_valid || !_is_enabled()) {
		return;
	}
	BBTerrain *terrain = _get_terrain();
	// The overlay of a viewport belongs to the same parent as the sub viewport that holds its camera.
	Camera3D *camera = nullptr;
	for (int i = 0; i < 4; i++) {
		SubViewport *sub = EditorInterface::get_singleton()->get_editor_viewport_3d(i);
		if (sub && p_overlay->get_parent() && p_overlay->get_parent()->is_ancestor_of(sub)) {
			camera = sub->get_camera_3d();
			break;
		}
	}
	if (!camera) {
		return;
	}
	const float radius = radius_spin->get_value();
	const float inner = radius * (1.0f - (float)falloff_spin->get_value());
	const float radii[2] = { radius, inner };
	const Color colors[2] = { Color(1, 1, 1, 0.9), Color(1, 0.8, 0.2, 0.7) };
	constexpr int SEGMENTS = 64;
	for (int ring = 0; ring < 2; ring++) {
		if (ring == 1 && inner < radius * 0.05f) {
			continue;
		}
		Vector<Vector2> points;
		for (int i = 0; i <= SEGMENTS; i++) {
			const float a = Math::TAU * (float)i / (float)SEGMENTS;
			Vector3 world = hover_position + Vector3(Math::cos(a), 0, Math::sin(a)) * radii[ring];
			const float h = terrain->get_height_at(world);
			if (Math::is_nan(h)) {
				// Outside of the terrain: draw the ring at the height of the cursor.
				world.y = hover_position.y;
			} else {
				world.y = h + 0.05f;
			}
			if (camera->is_position_behind(world)) {
				if (points.size() > 1) {
					p_overlay->draw_polyline(points, colors[ring], 1.5f, true);
				}
				points.clear();
				continue;
			}
			points.push_back(camera->unproject_position(world));
		}
		if (points.size() > 1) {
			p_overlay->draw_polyline(points, colors[ring], 1.5f, true);
		}
	}
}

void BBTerrainEditorPlugin::_notification(int p_what) {
	if (p_what == NOTIFICATION_EXIT_TREE && painting) {
		painting = false;
	}
}

BBTerrainEditorPlugin::BBTerrainEditorPlugin() {
	toolbar = memnew(HBoxContainer);
	toolbar->hide();
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, toolbar);

	enable_button = memnew(Button);
	enable_button->set_text(TTR("Edit Terrain"));
	enable_button->set_toggle_mode(true);
	enable_button->set_tooltip_text(TTR("Left mouse button sculpts or paints the selected BBTerrain. Hold Alt to orbit as usual."));
	enable_button->connect("toggled", callable_mp(this, &BBTerrainEditorPlugin::_on_toggled));
	toolbar->add_child(enable_button);

	mode_option = memnew(OptionButton);
	mode_option->add_item(TTR("Raise"), BBTerrainData::BRUSH_RAISE);
	mode_option->add_item(TTR("Lower"), BBTerrainData::BRUSH_LOWER);
	mode_option->add_item(TTR("Smooth"), BBTerrainData::BRUSH_SMOOTH);
	mode_option->add_item(TTR("Flatten"), BBTerrainData::BRUSH_FLATTEN);
	mode_option->add_item(TTR("Paint"), BBTerrainData::BRUSH_PAINT);
	mode_option->set_tooltip_text(TTR("Brush mode. Flatten pulls the terrain to the height where the stroke started."));
	mode_option->connect("item_selected", callable_mp(this, &BBTerrainEditorPlugin::_on_mode_changed));
	toolbar->add_child(mode_option);

	layer_option = memnew(OptionButton);
	for (int i = 0; i < BBTerrain::LAYER_COUNT; i++) {
		layer_option->add_item(vformat(TTR("Layer %d"), i), i);
	}
	layer_option->set_tooltip_text(TTR("The texture layer that Paint adds."));
	layer_option->hide();
	toolbar->add_child(layer_option);

	radius_spin = memnew(SpinBox);
	radius_spin->set_min(0.5);
	radius_spin->set_max(1000.0);
	radius_spin->set_step(0.5);
	radius_spin->set_value(10.0);
	radius_spin->set_suffix("m");
	radius_spin->set_prefix(TTR("Radius") + " ");
	radius_spin->set_tooltip_text(TTR("Brush radius in meters."));
	toolbar->add_child(radius_spin);

	strength_spin = memnew(SpinBox);
	strength_spin->set_min(0.01);
	strength_spin->set_max(1.0);
	strength_spin->set_step(0.01);
	strength_spin->set_value(0.2);
	strength_spin->set_prefix(TTR("Strength") + " ");
	strength_spin->set_tooltip_text(TTR("Brush strength per mouse movement. Raise and Lower change the height by a part of the brush radius."));
	toolbar->add_child(strength_spin);

	falloff_spin = memnew(SpinBox);
	falloff_spin->set_min(0.0);
	falloff_spin->set_max(1.0);
	falloff_spin->set_step(0.05);
	falloff_spin->set_value(0.5);
	falloff_spin->set_prefix(TTR("Softness") + " ");
	falloff_spin->set_tooltip_text(TTR("Softness of the brush edge: 0 is a hard edge, 1 fades from the center."));
	toolbar->add_child(falloff_spin);
}
