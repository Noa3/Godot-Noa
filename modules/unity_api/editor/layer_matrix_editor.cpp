/**************************************************************************/
/*  layer_matrix_editor.cpp                                               */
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

#include "layer_matrix_editor.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/scroll_container.h"

LayerMatrix::Space LayerMatrixDialog::_current_space() const {
	return space_picker->get_selected() == 0 ? LayerMatrix::SPACE_2D : LayerMatrix::SPACE_3D;
}

String LayerMatrixDialog::_layer_name(int p_layer) const {
	const String prefix = _current_space() == LayerMatrix::SPACE_2D ? "layer_names/2d_physics/layer_" : "layer_names/3d_physics/layer_";
	return GLOBAL_GET(prefix + itos(p_layer + 1));
}

Vector<int> LayerMatrixDialog::_visible_layers() const {
	Vector<int> layers;
	bool any_named = false;
	for (int i = 0; i < LayerMatrix::LAYER_COUNT; i++) {
		any_named = any_named || !_layer_name(i).is_empty();
	}
	// Without any names, all 32 layers are shown (there would be nothing to show otherwise).
	const bool only_named = named_only_check->is_pressed() && any_named;
	for (int i = 0; i < LayerMatrix::LAYER_COUNT; i++) {
		if (!only_named || !_layer_name(i).is_empty()) {
			layers.push_back(i);
		}
	}
	return layers;
}

void LayerMatrixDialog::_rebuild() {
	LayerMatrix::Space space = _current_space();
	const Vector<uint32_t> &r = rows[space];
	enabled_check->set_pressed_no_signal(enabled[space]);

	while (grid->get_child_count() > 0) {
		Node *c = grid->get_child(0);
		grid->remove_child(c);
		c->queue_free();
	}
	const Vector<int> layers = _visible_layers();
	grid->set_columns(layers.size() + 1);

	// Header row: layer numbers (the names are in the tooltips and in the row labels).
	grid->add_child(memnew(Control));
	for (int col : layers) {
		Label *l = memnew(Label);
		l->set_text(itos(col + 1));
		l->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		l->set_mouse_filter(Control::MOUSE_FILTER_STOP);
		l->set_tooltip_text(vformat("%d: %s", col + 1, _layer_name(col)));
		grid->add_child(l);
	}
	// The matrix is symmetric, so only one half is shown; a cell changes both of its sides.
	for (int ri = 0; ri < layers.size(); ri++) {
		const int row = layers[ri];
		Label *name = memnew(Label);
		const String layer_name = _layer_name(row);
		name->set_text(itos(row + 1) + (layer_name.is_empty() ? String() : ": " + layer_name));
		grid->add_child(name);
		for (int ci = 0; ci < layers.size(); ci++) {
			const int col = layers[ci];
			if (ci < ri) {
				grid->add_child(memnew(Control));
				continue;
			}
			CheckBox *cb = memnew(CheckBox);
			cb->set_pressed_no_signal(r[row] & (1u << col));
			cb->set_tooltip_text(vformat(TTR("%s collides with %s"), row + 1 + (layer_name.is_empty() ? String() : ": " + layer_name), String::num_int64(col + 1) + (_layer_name(col).is_empty() ? String() : ": " + _layer_name(col))));
			cb->connect(SceneStringName(toggled), callable_mp(this, &LayerMatrixDialog::_cell_toggled).bind(row, col));
			grid->add_child(cb);
		}
	}
}

void LayerMatrixDialog::_set_all(bool p_on) {
	Vector<uint32_t> &r = rows[_current_space()];
	const Vector<int> layers = _visible_layers();
	for (int a : layers) {
		for (int b : layers) {
			if (p_on) {
				r.write[a] |= (1u << b);
			} else {
				r.write[a] &= ~(1u << b);
			}
		}
	}
	_rebuild();
}

void LayerMatrixDialog::_space_changed(int p_idx) {
	_rebuild();
}

void LayerMatrixDialog::_named_only_toggled(bool p_on) {
	_rebuild();
}

void LayerMatrixDialog::_enabled_toggled(bool p_on) {
	enabled[_current_space()] = p_on;
}

void LayerMatrixDialog::_cell_toggled(bool p_on, int p_row, int p_col) {
	Vector<uint32_t> &r = rows[_current_space()];
	// The matrix is symmetric: if A collides with B, B collides with A.
	for (int i = 0; i < 2; i++) {
		int a = i == 0 ? p_row : p_col;
		int b = i == 0 ? p_col : p_row;
		if (p_on) {
			r.write[a] |= (1u << b);
		} else {
			r.write[a] &= ~(1u << b);
		}
	}
	_rebuild();
}

void LayerMatrixDialog::_confirmed() {
	for (int s = 0; s < 2; s++) {
		LayerMatrix::Space space = s == 0 ? LayerMatrix::SPACE_2D : LayerMatrix::SPACE_3D;
		LayerMatrix::set_enabled(space, enabled[s]);
		LayerMatrix::set_rows(space, rows[s]);
	}
	ProjectSettings::get_singleton()->save();
}

void LayerMatrixDialog::popup_dialog() {
	for (int s = 0; s < 2; s++) {
		LayerMatrix::Space space = s == 0 ? LayerMatrix::SPACE_2D : LayerMatrix::SPACE_3D;
		rows[s] = LayerMatrix::get_rows(space);
		enabled[s] = LayerMatrix::is_enabled(space);
	}
	_rebuild();
	popup_centered_clamped(Size2(1100, 700) * EDSCALE);
}

LayerMatrixDialog::LayerMatrixDialog() {
	set_title(TTR("Layer Collision Matrix"));
	set_ok_button_text(TTR("Save"));
	connect(SceneStringName(confirmed), callable_mp(this, &LayerMatrixDialog::_confirmed));

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	space_picker = memnew(OptionButton);
	space_picker->add_item(TTR("Physics 2D"));
	space_picker->add_item(TTR("Physics 3D"));
	space_picker->connect(SceneStringName(item_selected), callable_mp(this, &LayerMatrixDialog::_space_changed));
	vb->add_child(space_picker);

	enabled_check = memnew(CheckBox);
	enabled_check->set_text(TTR("Use this matrix in running games"));
	enabled_check->connect(SceneStringName(toggled), callable_mp(this, &LayerMatrixDialog::_enabled_toggled));
	vb->add_child(enabled_check);

	HBoxContainer *tools = memnew(HBoxContainer);
	vb->add_child(tools);
	named_only_check = memnew(CheckBox);
	named_only_check->set_text(TTR("Only named layers"));
	named_only_check->set_tooltip_text(TTR("Layers get their names in Project Settings > Layer Names. Without any names all 32 layers are shown."));
	named_only_check->set_pressed_no_signal(true);
	named_only_check->connect(SceneStringName(toggled), callable_mp(this, &LayerMatrixDialog::_named_only_toggled));
	tools->add_child(named_only_check);
	Button *all_on = memnew(Button);
	all_on->set_text(TTR("Check All"));
	all_on->connect(SceneStringName(pressed), callable_mp(this, &LayerMatrixDialog::_set_all).bind(true));
	tools->add_child(all_on);
	Button *all_off = memnew(Button);
	all_off->set_text(TTR("Clear All"));
	all_off->connect(SceneStringName(pressed), callable_mp(this, &LayerMatrixDialog::_set_all).bind(false));
	tools->add_child(all_off);

	Label *warning = memnew(Label);
	warning->set_text(TTR("When enabled, the collision mask of every physics object that is on exactly one layer is replaced by the matrix row of that layer as soon as it enters the scene tree while the game runs. Masks set by hand on such objects are overridden. Objects on no layer or on several layers, and objects with the meta \"ignore_layer_matrix\", are not changed. Scene files are never modified."));
	warning->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	warning->set_custom_minimum_size(Size2(900, 0) * EDSCALE);
	vb->add_child(warning);

	ScrollContainer *scroll = memnew(ScrollContainer);
	scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(scroll);
	grid = memnew(GridContainer);
	scroll->add_child(grid);
}

void LayerMatrixPlugin::_open() {
	dialog->popup_dialog();
}

LayerMatrixPlugin::LayerMatrixPlugin() {
	dialog = memnew(LayerMatrixDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	add_tool_menu_item(TTRC("Layer Collision Matrix..."), callable_mp(this, &LayerMatrixPlugin::_open));
}

LayerMatrixPlugin::~LayerMatrixPlugin() {
	remove_tool_menu_item(TTRC("Layer Collision Matrix..."));
}

#endif // TOOLS_ENABLED
