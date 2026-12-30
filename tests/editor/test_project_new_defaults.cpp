/**************************************************************************/
/*  test_project_new_defaults.cpp                                         */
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

TEST_FORCE_LINK(test_project_new_defaults)

#ifdef TOOLS_ENABLED

#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "editor/project_manager/project_operations.h"

namespace TestProjectNewDefaults {

static Ref<ConfigFile> _create(const String &p_name, const String &p_renderer) {
	const String dir = OS::get_singleton()->get_cache_path().path_join("new_defaults_test").path_join(p_name);
	DirAccess::make_dir_recursive_absolute(dir);
	HashMap<String, Variant> settings;
	settings["application/config/name"] = p_name;
	settings["rendering/renderer/rendering_method"] = p_renderer;
	REQUIRE(ProjectOperations::create_project(dir, settings) == OK);
	Ref<ConfigFile> cf;
	cf.instantiate();
	REQUIRE(cf->load(dir.path_join("project.godot")) == OK);
	return cf;
}

TEST_CASE("[Editor][ProjectManager] New projects get the GPU driver quirk and async shader defaults per renderer") {
	Ref<ConfigFile> fp = _create("fp", "forward_plus");
	CHECK(int(fp->get_value("rendering", "rendering_device/driver_quirks/ubershaders", -1)) == 3);
	CHECK(bool(fp->get_value("rendering", "shader_compiler/async_compile/enabled", false)));

	Ref<ConfigFile> mobile = _create("mobile", "mobile");
	CHECK(int(mobile->get_value("rendering", "rendering_device/driver_quirks/ubershaders", -1)) == 3);
	CHECK(int(mobile->get_value("rendering", "lightmapping/lightmap_gi/max_visible_lightmaps", -1)) == 16);
	CHECK_FALSE(mobile->has_section_key("rendering", "shader_compiler/async_compile/enabled"));

	Ref<ConfigFile> compat = _create("compat", "gl_compatibility");
	CHECK_FALSE(compat->has_section_key("rendering", "rendering_device/driver_quirks/ubershaders"));
}

} // namespace TestProjectNewDefaults

#endif // TOOLS_ENABLED
