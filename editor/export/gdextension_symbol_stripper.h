/**************************************************************************/
/*  gdextension_symbol_stripper.h                                         */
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

#include "core/string/ustring.h"

// Godot-Noa: strips debug symbols from a GDExtension's own native library (the developer's
// Rust or C++ code, found via its .gdextension file) at export time, step 5 of build protection.
// This is about shrinking and hardening the developer's OWN shipped library, not about reading
// anyone else's binary.
//
// Safety rules, in order:
//  - The project's own copy of the library is never touched; only a temporary copy is modified.
//  - Nothing is removed from the dynamic symbol table (the public ABI other code calls into,
//    which on a shared library survives a normal `strip` by default); only debug info and local
//    symbols are stripped. The project's configured entry_symbol is looked up again afterwards
//    in the stripped copy, as the concrete proof that the library still loads and runs the same.
//  - Any failure along the way (tool missing, unrecognized file format, symbol not found
//    afterwards, ...) discards the attempt and keeps shipping the original, unmodified library;
//    stripping is a size/hardening optimization, never a thing the export depends on.
//  - The removed debug information is not discarded: it is written next to the export output, so
//    a later crash report (with addresses from the stripped library) can still be symbolized.
class GDExtensionSymbolStripper {
public:
	struct Result {
		bool stripped = false;
		String output_library_path; // Use this path with add_shared_object() either way.
		String debug_symbols_path; // Empty unless stripped is true.
	};

	// p_library_path: absolute filesystem path to the original shared library.
	// p_entry_symbol: the GDExtension entry point that must still be exported afterwards (may be
	// empty, e.g. for a dependency library that is not itself a GDExtension entry point).
	// p_export_dir: directory the export is being written to; the sidecar symbol file goes there.
	static void strip(const String &p_library_path, const String &p_entry_symbol, const String &p_export_dir, Result &r_result, String &r_skip_reason);
};
