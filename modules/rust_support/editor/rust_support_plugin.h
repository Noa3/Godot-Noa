/**************************************************************************/
/*  rust_support_plugin.h                                                 */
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

#include "core/os/thread.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class ConfirmationDialog;
class Label;
class LineEdit;

// Optional helper for writing game code in Rust with godot-rust (gdext).
//
// Rust is not built into the engine. It is a normal GDExtension that Cargo
// compiles. This plugin only sets up the Cargo project and the `.gdextension`
// file, runs `cargo build`, shows the compiler errors in the editor, and
// reloads the library afterwards. godot-rust is licensed under MPL-2.0.
class RustSupportPlugin : public EditorPlugin {
	GDCLASS(RustSupportPlugin, EditorPlugin);

	Button *build_button = nullptr;
	ConfirmationDialog *setup_dialog = nullptr;
	LineEdit *crate_name_edit = nullptr;
	Label *setup_info = nullptr;

	Thread build_thread;
	bool building = false;
	bool build_release = false;
	bool build_cargo_missing = false;
	int build_exit_code = -1;
	String build_manifest;
	String build_output;

	static String _sanitize_crate_name(const String &p_name);
	static String _default_crate_name();
	static String _find_gdextension_path();
	static String _find_cargo();
	static bool _is_rust_project();
	static void _build_thread_func(void *p_self);

	void _update_ui();
	void _show_setup_dialog();
	void _create_project();
	void _start_build(bool p_release);
	void _build_finished();
	void _log_build_output(const String &p_output, int &r_errors, int &r_warnings);
	void _reload_library();

protected:
	void _notification(int p_what);

public:
	RustSupportPlugin();
	~RustSupportPlugin();
};
