/**************************************************************************/
/*  layer_matrix_editor.h                                                 */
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

#ifdef TOOLS_ENABLED

#include "../layer_matrix.h"

#include "editor/plugins/editor_plugin.h"
#include "scene/gui/dialogs.h"

class CheckBox;
class GridContainer;
class OptionButton;

class LayerMatrixDialog : public ConfirmationDialog {
	GDCLASS(LayerMatrixDialog, ConfirmationDialog);

	OptionButton *space_picker = nullptr;
	CheckBox *enabled_check = nullptr;
	CheckBox *named_only_check = nullptr;
	GridContainer *grid = nullptr;
	Vector<uint32_t> rows[2];
	bool enabled[2] = { false, false };

	LayerMatrix::Space _current_space() const;
	String _layer_name(int p_layer) const;
	Vector<int> _visible_layers() const;
	void _set_all(bool p_on);
	void _named_only_toggled(bool p_on);
	void _rebuild();
	void _space_changed(int p_idx);
	void _enabled_toggled(bool p_on);
	void _cell_toggled(bool p_on, int p_row, int p_col);
	void _confirmed();

public:
	void popup_dialog();
	LayerMatrixDialog();
};

class LayerMatrixPlugin : public EditorPlugin {
	GDCLASS(LayerMatrixPlugin, EditorPlugin);

	LayerMatrixDialog *dialog = nullptr;
	void _open();

public:
	virtual String get_plugin_name() const override { return "GodotNoaLayerMatrix"; }
	LayerMatrixPlugin();
	~LayerMatrixPlugin();
};

#endif // TOOLS_ENABLED
