/**************************************************************************/
/*  gdextension_symbol_stripper.cpp                                       */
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

#include "gdextension_symbol_stripper.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/file_system/editor_paths.h"

namespace {

bool _run(const String &p_program, const Vector<String> &p_args, String &r_output, int &r_exit_code) {
	List<String> args;
	for (const String &a : p_args) {
		args.push_back(a);
	}
	r_exit_code = -1;
	r_output = String();
	const Error err = OS::get_singleton()->execute(p_program, args, &r_output, &r_exit_code, true);
	return err == OK;
}

bool _tool_available(const String &p_program) {
	String output;
	int code;
	return _run(p_program, { "--version" }, output, code) && code == 0;
}

// Whole-symbol match against one line of `nm`'s output (last whitespace-separated field), so a
// symbol that merely contains p_entry_symbol as a substring can never be mistaken for it.
bool _nm_output_has_symbol(const String &p_output, const String &p_entry_symbol) {
	for (const String &line : p_output.split("\n")) {
		const String trimmed = line.strip_edges();
		if (trimmed.is_empty()) {
			continue;
		}
		const int last_space = trimmed.rfind(" ");
		const String symbol_name = (last_space == -1) ? trimmed : trimmed.substr(last_space + 1);
		if (symbol_name == p_entry_symbol) {
			return true;
		}
	}
	return false;
}

} // namespace

void GDExtensionSymbolStripper::strip(const String &p_library_path, const String &p_entry_symbol, const String &p_export_dir, Result &r_result, String &r_skip_reason) {
	r_result = Result();
	r_result.output_library_path = p_library_path;
	r_skip_reason = String();

	if (!FileAccess::exists(p_library_path)) {
		r_skip_reason = "the library file was not found";
		return;
	}
	if (!_tool_available("objcopy") || !_tool_available("strip") || !_tool_available("nm")) {
		r_skip_reason = "objcopy, strip or nm is not available for this host/target";
		return;
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	const String temp_dir = EditorPaths::get_singleton()->get_temp_dir().path_join("_strip_symbols");
	if (da->make_dir_recursive(temp_dir) != OK) {
		r_skip_reason = "could not create a temporary working folder";
		return;
	}

	const String file_name = p_library_path.get_file();
	const String temp_library_path = temp_dir.path_join(file_name);
	if (da->copy(p_library_path, temp_library_path) != OK) {
		r_skip_reason = "could not copy the library to a temporary folder";
		return;
	}

	const String debug_file_name = file_name + ".debug";
	const String temp_debug_path = temp_dir.path_join(debug_file_name);

	String output;
	int code = -1;

	// Nothing recognizable to extract (already stripped, or a format these tools don't parse,
	// such as macOS/iOS binaries): leave the library exactly as it is, this is not an error.
	if (!_run("objcopy", { "--only-keep-debug", temp_library_path, temp_debug_path }, output, code) || code != 0) {
		r_skip_reason = "no debug symbols could be extracted (" + output.strip_edges() + ")";
		da->remove(temp_library_path);
		return;
	}

	// Plain `strip` on a shared library keeps the dynamic symbol table (the public ABI, including
	// the GDExtension entry point) by default; it only removes local symbols and debug info.
	if (!_run("strip", { "--strip-debug", "--strip-unneeded", temp_library_path }, output, code) || code != 0) {
		r_skip_reason = "strip failed (" + output.strip_edges() + ")";
		da->remove(temp_library_path);
		da->remove(temp_debug_path);
		return;
	}

	// Link the stripped library back to its debug file, so crash tools (gdb, addr2line, ...) can
	// still find it by name later. Not fatal if unsupported; the sidecar file alone still helps.
	_run("objcopy", { "--add-gnu-debuglink=" + temp_debug_path, temp_library_path }, output, code);

	if (!p_entry_symbol.is_empty()) {
		if (!_run("nm", { "-D", "--defined-only", temp_library_path }, output, code) || code != 0 || !_nm_output_has_symbol(output, p_entry_symbol)) {
			r_skip_reason = "the entry symbol \"" + p_entry_symbol + "\" did not survive stripping";
			da->remove(temp_library_path);
			da->remove(temp_debug_path);
			return;
		}
	}

	if (da->make_dir_recursive(p_export_dir) != OK) {
		r_skip_reason = "could not create the export folder for the symbol file";
		da->remove(temp_library_path);
		da->remove(temp_debug_path);
		return;
	}
	const String final_debug_path = p_export_dir.path_join(debug_file_name);
	if (da->copy(temp_debug_path, final_debug_path) != OK) {
		r_skip_reason = "could not write the symbol file next to the export";
		da->remove(temp_library_path);
		da->remove(temp_debug_path);
		return;
	}

	r_result.stripped = true;
	r_result.output_library_path = temp_library_path;
	r_result.debug_symbols_path = final_debug_path;
}
