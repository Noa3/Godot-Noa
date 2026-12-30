/**************************************************************************/
/*  test_unity_hint.h                                                     */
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

#include "../unity_import_hint.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "tests/test_macros.h"

namespace TestUnityHint {

inline void touch(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string("x");
}

TEST_CASE("[UnityImportHint] finds Unity files in a plain project and ignores other files") {
	const String root = "user://unity_hint_test";
	{
		Ref<DirAccess> old = DirAccess::open(root);
		if (old.is_valid()) {
			old->erase_contents_recursive();
		}
	}
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(root + "/sub/deeper"));
	DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(root + "/.hidden"));
	touch(root + "/main.tscn");
	touch(root + "/Fake.mat"); // A .mat without a .meta is not necessarily Unity's.
	touch(root + "/.hidden/Level.unity"); // Hidden folders are skipped.
	int budget = 1000;
	CHECK_FALSE(UnityImportHint::contains_unity_files(root, budget));
	touch(root + "/sub/deeper/Level.unity");
	String example;
	budget = 1000;
	CHECK(UnityImportHint::contains_unity_files(root, budget, &example));
	CHECK(example.get_file() == "Level.unity");
	DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(root + "/sub/deeper/Level.unity"));
	touch(root + "/Fake.mat.meta");
	budget = 1000;
	CHECK(UnityImportHint::contains_unity_files(root, budget, &example));
	CHECK(example.get_file() == "Fake.mat");
	budget = 0; // No budget gives up instead of walking everything.
	CHECK_FALSE(UnityImportHint::contains_unity_files(root, budget));

	Ref<DirAccess> cleanup = DirAccess::open(root);
	REQUIRE(cleanup.is_valid());
	cleanup->erase_contents_recursive();
}

} // namespace TestUnityHint
