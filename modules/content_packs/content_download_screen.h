/**************************************************************************/
/*  content_download_screen.h                                             */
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

#include "content_packs.h"

#include "scene/gui/control.h"

class Label;
class ProgressBar;

// Godot-Noa: a ready-made screen that updates the game's content: it looks for a newer content list, loads what
// changed, switches over when everything is checked, and then loads the given addresses or labels.
class ContentDownloadScreen : public Control {
	GDCLASS(ContentDownloadScreen, Control);

public:
	enum Step {
		STEP_IDLE,
		STEP_CHECK,
		STEP_UPDATE,
		STEP_DOWNLOAD,
		STEP_DONE,
	};

private:
	PackedStringArray keys;
	bool auto_start = false;
	bool apply_updates = true;
	Step step = STEP_IDLE;
	int key_index = 0;
	Ref<ContentOperation> op;
	Label *label = nullptr;
	ProgressBar *bar = nullptr;

	void _begin_download_step();
	void _finish(bool p_success, const String &p_message);
	void _on_check(const Ref<ContentOperation> &p_op);
	void _on_update(const Ref<ContentOperation> &p_op);
	void _on_download(const Ref<ContentOperation> &p_op);
	void _refresh_text();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_keys(const PackedStringArray &p_keys) { keys = p_keys; }
	PackedStringArray get_keys() const { return keys; }
	void set_auto_start(bool p_enabled) { auto_start = p_enabled; }
	bool is_auto_start() const { return auto_start; }
	void set_apply_updates(bool p_enabled) { apply_updates = p_enabled; }
	bool is_apply_updates() const { return apply_updates; }

	void start();
	bool is_running() const { return step != STEP_IDLE && step != STEP_DONE; }
};

VARIANT_ENUM_CAST(ContentDownloadScreen::Step);
