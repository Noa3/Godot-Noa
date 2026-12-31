/**************************************************************************/
/*  noa_scene_toolbar.cpp                                                 */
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

#include "noa_scene_toolbar.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/scene/3d/node_3d_editor_viewport.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/popup_menu.h"

void NoaSceneToolbar::_draw_mode_selected(int p_id) {
	viewport->_menu_option(p_id);
}

void NoaSceneToolbar::_toggle_2d(bool p_on) {
	if (updating) {
		return;
	}
	viewport->_menu_option(p_on ? Node3DEditorViewport::VIEW_ORTHOGONAL : Node3DEditorViewport::VIEW_PERSPECTIVE);
}

void NoaSceneToolbar::_toggle_item(int p_menu_id) {
	if (updating) {
		return;
	}
	viewport->_menu_option(p_menu_id);
}

bool NoaSceneToolbar::_is_checked(int p_menu_id) const {
	PopupMenu *menu = viewport->view_display_menu->get_popup();
	const int idx = menu->get_item_index(p_menu_id);
	return idx >= 0 && menu->is_item_checked(idx);
}

Button *NoaSceneToolbar::_add_toggle(const String &p_icon, const String &p_tooltip, int p_menu_id) {
	Button *b = memnew(Button);
	b->set_toggle_mode(true);
	b->set_flat(true);
	b->set_theme_type_variation("FlatButton");
	b->set_tooltip_text(p_tooltip);
	b->set_accessibility_name(p_tooltip);
	b->set_meta("noa_icon", p_icon);
	b->connect(SceneStringName(pressed), callable_mp(this, &NoaSceneToolbar::_toggle_item).bind(p_menu_id));
	return b;
}

void NoaSceneToolbar::_refresh() {
	updating = true;

	static const int modes[] = {
		Node3DEditorViewport::VIEW_DISPLAY_NORMAL,
		Node3DEditorViewport::VIEW_DISPLAY_WIREFRAME,
		Node3DEditorViewport::VIEW_DISPLAY_OVERDRAW,
		Node3DEditorViewport::VIEW_DISPLAY_LIGHTING,
		Node3DEditorViewport::VIEW_DISPLAY_UNSHADED,
	};
	PopupMenu *pm = draw_mode->get_popup();
	String label = TTR("Other");
	for (const int id : modes) {
		if (_is_checked(id)) {
			label = pm->get_item_text(pm->get_item_index(id));
			break;
		}
	}
	draw_mode->set_text(label);

	button_2d->set_pressed(_is_checked(Node3DEditorViewport::VIEW_ORTHOGONAL));
	button_audio->set_pressed(_is_checked(Node3DEditorViewport::VIEW_AUDIO_LISTENER));
	button_effects->set_pressed(_is_checked(Node3DEditorViewport::VIEW_ENVIRONMENT));
	button_gizmos->set_pressed(_is_checked(Node3DEditorViewport::VIEW_GIZMOS));
	button_grid->set_pressed(_is_checked(Node3DEditorViewport::VIEW_GRID));

	updating = false;
}

void NoaSceneToolbar::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color accent = get_theme_color(SNAME("accent_color"), EditorStringName(Editor));
			button_2d->add_theme_color_override("font_pressed_color", accent);
			button_2d->add_theme_color_override("font_hover_pressed_color", accent);
			Button *icon_buttons[] = { button_audio, button_effects, button_gizmos, button_grid };
			for (Button *b : icon_buttons) {
				b->set_button_icon(get_editor_theme_icon(StringName(String(b->get_meta("noa_icon")))));
			}
		} break;
		case NOTIFICATION_READY: {
			set_process(true);
		} break;
		case NOTIFICATION_PROCESS: {
			// Cheap: five checked flags. Keeps the toolbar right when the view menu or a shortcut changes state.
			if (is_visible_in_tree()) {
				_refresh();
			}
		} break;
	}
}

NoaSceneToolbar::NoaSceneToolbar(Node3DEditorViewport *p_viewport) {
	viewport = p_viewport;
	set_h_size_flags(SIZE_SHRINK_END);

	HBoxContainer *hb = memnew(HBoxContainer);
	hb->add_theme_constant_override("separation", 2 * EDSCALE);
	add_child(hb);

	draw_mode = memnew(MenuButton);
	draw_mode->set_flat(false);
	draw_mode->set_tooltip_text(TTR("Draw mode"));
	draw_mode->set_accessibility_name(TTR("Draw mode"));
	draw_mode->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	PopupMenu *pm = draw_mode->get_popup();
	pm->add_item(TTR("Shaded"), Node3DEditorViewport::VIEW_DISPLAY_NORMAL);
	pm->add_item(TTR("Wireframe"), Node3DEditorViewport::VIEW_DISPLAY_WIREFRAME);
	pm->add_item(TTR("Overdraw"), Node3DEditorViewport::VIEW_DISPLAY_OVERDRAW);
	pm->add_item(TTR("Lighting"), Node3DEditorViewport::VIEW_DISPLAY_LIGHTING);
	pm->add_item(TTR("Unshaded"), Node3DEditorViewport::VIEW_DISPLAY_UNSHADED);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &NoaSceneToolbar::_draw_mode_selected));
	hb->add_child(draw_mode);

	button_2d = memnew(Button);
	button_2d->set_toggle_mode(true);
	button_2d->set_flat(true);
	button_2d->set_theme_type_variation("FlatButton");
	button_2d->set_text("2D");
	button_2d->set_tooltip_text(TTR("Switch between a flat orthogonal view and the perspective view."));
	button_2d->connect(SceneStringName(toggled), callable_mp(this, &NoaSceneToolbar::_toggle_2d));
	hb->add_child(button_2d);

	button_audio = _add_toggle("NoaSceneAudio", TTR("Audio: hear the scene from the viewport camera."), Node3DEditorViewport::VIEW_AUDIO_LISTENER);
	button_effects = _add_toggle("NoaSceneEffects", TTR("Effects: show the environment and sky."), Node3DEditorViewport::VIEW_ENVIRONMENT);
	button_gizmos = _add_toggle("NoaSceneGizmos", TTR("Gizmos: show the icons and handles of nodes."), Node3DEditorViewport::VIEW_GIZMOS);
	button_grid = _add_toggle("NoaSceneGrid", TTR("Grid: show the ground grid."), Node3DEditorViewport::VIEW_GRID);
	hb->add_child(button_audio);
	hb->add_child(button_effects);
	hb->add_child(button_gizmos);
	hb->add_child(button_grid);
}
