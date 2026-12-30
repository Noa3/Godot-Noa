/**************************************************************************/
/*  test_project_unity_copy.cpp                                           */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_project_unity_copy)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/project_manager/project_operations.h"

namespace TestProjectUnityCopy {

static void _write(const String &p_path, const String &p_content) {
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_content);
}

static void _list(const String &p_dir, const String &p_prefix, Vector<String> &r_out) {
	Ref<DirAccess> d = DirAccess::open(p_dir);
	REQUIRE(d.is_valid());
	d->set_include_hidden(true);
	d->list_dir_begin();
	for (String n = d->get_next(); !n.is_empty(); n = d->get_next()) {
		if (n == "." || n == "..") {
			continue;
		}
		if (d->current_is_dir()) {
			r_out.push_back(p_prefix + n + "/");
			_list(p_dir.path_join(n), p_prefix + n + "/", r_out);
		} else {
			r_out.push_back(p_prefix + n + " " + FileAccess::get_md5(p_dir.path_join(n)));
		}
	}
	d->list_dir_end();
	r_out.sort();
}

TEST_CASE("[Editor][ProjectManager] Opening a Unity folder copies it and never writes into the original") {
	const String base = ProjectSettings::get_singleton()->globalize_path("user://unity_copy_test");
	const String origin = base.path_join("Origin");
	const String destination = base.path_join("Copy");
	_write(origin.path_join("Assets/Scene.unity"), "scene");
	_write(origin.path_join("Assets/Art & Sound/a.png"), "png");
	_write(origin.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.0.0f1\n");
	_write(origin.path_join("Library/cache.bin"), "cache");
	_write(origin.path_join("Temp/t.tmp"), "tmp");
	_write(origin.path_join(".git/HEAD"), "ref");
	_write(origin.path_join("Logs/x.log"), "log");
	_write(origin.path_join("Assets/Library/keep.txt"), "kept, only the top level Library is skipped");

	Vector<String> before;
	_list(origin, "", before);

	String error;
	ProjectOperations::UnityCopyProgress progress;
	CHECK(ProjectOperations::copy_unity_project(origin, destination, &progress, error) == OK);
	CHECK(error.is_empty());
	CHECK(FileAccess::exists(destination.path_join("Assets/Scene.unity")));
	CHECK(FileAccess::exists(destination.path_join("Assets/Art & Sound/a.png")));
	CHECK(FileAccess::exists(destination.path_join("ProjectSettings/ProjectVersion.txt")));
	CHECK(FileAccess::exists(destination.path_join("Assets/Library/keep.txt")));
	CHECK_FALSE(DirAccess::dir_exists_absolute(destination.path_join("Library")));
	CHECK_FALSE(DirAccess::dir_exists_absolute(destination.path_join("Temp")));
	CHECK_FALSE(DirAccess::dir_exists_absolute(destination.path_join(".git")));
	CHECK_FALSE(DirAccess::dir_exists_absolute(destination.path_join("Logs")));
	CHECK(progress.files_done.get() == 4);
	CHECK(progress.bytes_done.get() == progress.bytes_total.get());

	// Never into the original or below it.
	CHECK(ProjectOperations::copy_unity_project(origin, origin, nullptr, error) == ERR_INVALID_PARAMETER);
	CHECK(ProjectOperations::copy_unity_project(origin, origin.path_join("Inside"), nullptr, error) == ERR_INVALID_PARAMETER);

	// The original has the same files with the same checksums as before.
	Vector<String> after;
	_list(origin, "", after);
	CHECK(before == after);
}

} // namespace TestProjectUnityCopy

#endif // TOOLS_ENABLED
