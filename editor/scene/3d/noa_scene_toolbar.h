/**************************************************************************/
/*  noa_scene_toolbar.h                                                   */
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

#include "scene/gui/panel_container.h"

class Button;
class MenuButton;
class Node3DEditorViewport;

// Overlay toolbar for the 3D viewport in the Unity-like UI mode. It only forwards to the viewport's
// existing view menu, so the menu and the toolbar always show the same state.
class NoaSceneToolbar : public PanelContainer {
	GDCLASS(NoaSceneToolbar, PanelContainer);

	Node3DEditorViewport *viewport = nullptr;

	MenuButton *draw_mode = nullptr;
	Button *button_2d = nullptr;
	Button *button_audio = nullptr;
	Button *button_effects = nullptr;
	Button *button_gizmos = nullptr;
	Button *button_grid = nullptr;

	bool updating = false;

	void _draw_mode_selected(int p_id);
	void _toggle_2d(bool p_on);
	void _toggle_item(int p_menu_id);
	Button *_add_toggle(const String &p_icon, const String &p_tooltip, int p_menu_id);
	bool _is_checked(int p_menu_id) const;
	void _refresh();

protected:
	void _notification(int p_what);

public:
	explicit NoaSceneToolbar(Node3DEditorViewport *p_viewport);
};
