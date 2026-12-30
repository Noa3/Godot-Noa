/**************************************************************************/
/*  gdscript_identifier_obfuscator.h                                      */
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
#include "core/templates/vector.h"

// Build protection, step 3, level 1 ("local names"): renames local variables, function
// parameters, `for` loop variables and `match` pattern binds (including inside lambdas) to
// short generated names before a script is tokenized for export.
//
// This can never change how the game behaves: GDScript has no way to reach a local by its name
// string (no local-scope equivalent of `get()`/`call()`/`set()`), so every renamed occurrence is
// found through the parser's own already-resolved scope information (the same pointers the
// analyzer itself uses to tell one local apart from another), never by matching text. Member
// variables, member functions, class names, local constants and anything used as a string are
// left completely alone, and a declaration is only renamed when every one of its occurrences in
// the original source can be found back exactly where the parser says it is; otherwise that one
// declaration (and only that one) is skipped.
class GDScriptIdentifierObfuscator {
public:
	struct Result {
		String source; // The (possibly) renamed source. Always set, even when nothing changed.
		int renamed_count = 0;
		int skipped_count = 0; // Declarations found but left unrenamed (see class comment above).
		Vector<String> mapping; // "old_name -> new_name (line N)", for the mapping file.
	};

	// Always fills in r_result.source, with the original text unless renaming was both needed and
	// safe. r_skip_reason is set only when the whole file could not be analyzed here (for example
	// a script with a parse error); that is not treated as an export failure, the file is still
	// exported exactly as it was going to be without this option.
	static void obfuscate(const String &p_path, const String &p_source, Result &r_result, String &r_skip_reason);
};
