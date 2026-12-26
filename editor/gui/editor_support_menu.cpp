/**************************************************************************/
/*  editor_support_menu.cpp                                               */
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

#include "editor_support_menu.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/gui/control.h"
#include "servers/display/display_server.h"

// Godot-Noa: Where donations for Godot-Noa go (Noa's own PayPal link, given by Noa on 2026-12-26).
// Leave empty to show the entry greyed out. Never put an e-mail address here.
static const char *GODOT_NOA_DONATE_URL = "https://paypal.me/Noa3Donation";

void EditorSupportMenu::_id_pressed(int p_id) {
	switch (p_id) {
		case ITEM_GODOT: {
			OS::get_singleton()->shell_open(vformat("https://fund.godotengine.org/?ref=%s", ref));
		} break;
		case ITEM_GODOT_NOA: {
			const String url = GODOT_NOA_DONATE_URL;
			if (!url.is_empty()) {
				OS::get_singleton()->shell_open(url);
			}
		} break;
	}
}

void EditorSupportMenu::popup_at_mouse() {
	popup(Rect2i(DisplayServer::get_singleton()->mouse_get_position(), Size2i()));
}

void EditorSupportMenu::popup_below(Control *p_control) {
	ERR_FAIL_NULL(p_control);
	popup(Rect2i(p_control->get_screen_position() + Point2i(0, p_control->get_size().y), Size2i()));
}

EditorSupportMenu::EditorSupportMenu() {
	add_item(TTRC("Godot Engine"), ITEM_GODOT);
	set_item_tooltip(-1, TTRC("Support the development of Godot Engine."));
	add_item(TTRC("Godot-Noa"), ITEM_GODOT_NOA);
	set_item_tooltip(-1, TTRC("Support the development of Godot-Noa."));
	if (String(GODOT_NOA_DONATE_URL).is_empty()) {
		set_item_disabled(-1, true);
	}
	connect("id_pressed", callable_mp(this, &EditorSupportMenu::_id_pressed));
}
