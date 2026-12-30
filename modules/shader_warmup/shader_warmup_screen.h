/**************************************************************************/
/*  shader_warmup_screen.h                                                */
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

#include "scene/gui/control.h"

class Label;
class ProgressBar;
class ShaderWarmup;

// A ready-made loading screen for ShaderWarmup: a dark background, a title, a progress bar and the name of what
// is being prepared. When the work is done it opens `next_scene`. Projects that want their own look use a
// ShaderWarmup node and build the screen themselves.
class ShaderWarmupScreen : public Control {
	GDCLASS(ShaderWarmupScreen, Control);

	PackedStringArray warm_up_paths;
	PackedStringArray preload_paths;
	String next_scene;
	String title;

	ShaderWarmup *warmup = nullptr;
	ProgressBar *bar = nullptr;
	Label *status_label = nullptr;

	void _on_progress(float p_progress, const String &p_status);
	void _on_finished(bool p_skipped);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_warm_up_paths(const PackedStringArray &p_paths) { warm_up_paths = p_paths; }
	PackedStringArray get_warm_up_paths() const { return warm_up_paths; }
	void set_preload_paths(const PackedStringArray &p_paths) { preload_paths = p_paths; }
	PackedStringArray get_preload_paths() const { return preload_paths; }
	void set_next_scene(const String &p_path) { next_scene = p_path; }
	String get_next_scene() const { return next_scene; }
	void set_title(const String &p_title);
	String get_title() const { return title; }
	ShaderWarmup *get_warmup() const { return warmup; }

	ShaderWarmupScreen();
};
