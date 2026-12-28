/**************************************************************************/
/*  package_lock.h                                                        */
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

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// What a project needs that is not on this computer yet. res://packages.json is the lock file of the
// project: it names every package with its exact source (Git address and commit, or the download address and
// SHA-256 of an extension), sorted and with one entry per line, so it merges well in Git. It goes into
// version control and into a shared ZIP; the packages themselves can stay out.
//
// get_missing() compares the file with the folders on disk and returns one Dictionary per missing package:
// id, kind ("git", "folder" or "extension"), name, version, source (address shown to the developer),
// size_bytes (-1 if not known), sha256 and license (empty if not known).
// Nothing is loaded or run here; installing is the job of PackageRestorer, after the developer agreed.
class PackageLock : public Object {
	GDCLASS(PackageLock, Object);

protected:
	static void _bind_methods();

public:
	static Array get_missing();
	// res://packages.wanted.json, {"wanted": ["spline_kit", ...]}: catalog ids a project asks for (written by the Unity import).
	// Returns the valid ids (names, at most 50, no duplicates) that the project does not have yet; if there are none the file is
	// deleted. Nothing is downloaded here.
	static PackedStringArray get_wanted();
	static void remove_wanted_file();
	// The text of the one question: how many packages, how large, from where, with which license.
	static String describe(const Array &p_missing);
	// Total of the known sizes; "unknown" counts the entries without a size.
	static Dictionary get_total_size(const Array &p_missing);
};

#endif // TOOLS_ENABLED
