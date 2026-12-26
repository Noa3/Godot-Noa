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
#include "scene/gui/check_box.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/scroll_container.h"

LayerMatrix::Space LayerMatrixDialog::_current_space() const {
	return space_picker->get_selected() == 0 ? LayerMatrix::SPACE_2D : LayerMatrix::SPACE_3D;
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
	const String prefix = space == LayerMatrix::SPACE_2D ? "layer_names/2d_physics/layer_" : "layer_names/3d_physics/layer_";
	grid->set_columns(LayerMatrix::LAYER_COUNT + 1);

	// Header row: layer numbers.
	grid->add_child(memnew(Control));
	for (int col = 0; col < LayerMatrix::LAYER_COUNT; col++) {
		Label *l = memnew(Label);
		l->set_text(itos(col + 1));
		l->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		grid->add_child(l);
	}
	for (int row = 0; row < LayerMatrix::LAYER_COUNT; row++) {
		Label *name = memnew(Label);
		String layer_name = GLOBAL_GET(prefix + itos(row + 1));
		name->set_text(itos(row + 1) + (layer_name.is_empty() ? String() : ": " + layer_name));
		grid->add_child(name);
		for (int col = 0; col < LayerMatrix::LAYER_COUNT; col++) {
			CheckBox *cb = memnew(CheckBox);
			cb->set_pressed_no_signal(r[row] & (1u << col));
			cb->connect(SceneStringName(toggled), callable_mp(this, &LayerMatrixDialog::_cell_toggled).bind(row, col));
			grid->add_child(cb);
		}
	}
}

void LayerMatrixDialog::_space_changed(int p_idx) {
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
