/**************************************************************************/
/*  test_project_agent_guide.cpp                                          */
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

TEST_FORCE_LINK(test_project_agent_guide)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/project_manager/project_agent_guide.h"
#include "editor/project_manager/project_operations.h"

namespace TestProjectAgentGuide {

static String _dir(const String &p_name) {
	const String dir = OS::get_singleton()->get_cache_path().path_join("agent_guide_test").path_join(p_name);
	DirAccess::make_dir_recursive_absolute(dir);
	return dir;
}

TEST_CASE("[Editor][ProjectManager] The agent guide is written into a new project and never over an existing file") {
	const String fresh = _dir("fresh");
	Ref<DirAccess> d = DirAccess::open(fresh);
	d->remove("AGENTS.md");
	HashMap<String, Variant> settings;
	settings["application/config/name"] = "agent_guide_fresh";
	settings["rendering/renderer/rendering_method"] = "forward_plus";
	REQUIRE(ProjectOperations::create_project(fresh, settings) == OK);
	// Without the box ticked the dialog does not call write(): create_project alone must not write the guide.
	CHECK_FALSE(FileAccess::exists(fresh.path_join("AGENTS.md")));

	CHECK(ProjectAgentGuide::write(fresh) == OK);
	REQUIRE(FileAccess::exists(fresh.path_join("AGENTS.md")));
	CHECK(FileAccess::get_file_as_string(fresh.path_join("AGENTS.md")) == ProjectAgentGuide::get_text());
	CHECK_FALSE(ProjectAgentGuide::get_text().is_empty());

	const String existing = _dir("existing");
	{
		Ref<FileAccess> f = FileAccess::open(existing.path_join("AGENTS.md"), FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("mine");
	}
	ProjectAgentGuide::write(existing);
	CHECK(FileAccess::get_file_as_string(existing.path_join("AGENTS.md")) == "mine");
}

} // namespace TestProjectAgentGuide

#endif // TOOLS_ENABLED
