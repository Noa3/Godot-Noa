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
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/project_manager/project_operations.h"
#include "editor/project_manager/project_photo_look.h"
#include "scene/resources/environment.h"
#include "scene/resources/sky.h"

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

TEST_CASE("[Editor][ProjectManager] Every new project gets far shadows, BBLight, contact shadows and the GI ladder, and none gets the photo look by itself") {
	for (const String renderer : { "forward_plus", "mobile", "gl_compatibility" }) {
		Ref<ConfigFile> cf = _create("photo_base_" + renderer, renderer);
		CHECK(bool(cf->get_value("rendering", "lights_and_shadows/sdf_far_shadows/enabled", false)));
		CHECK(bool(cf->get_value("rendering", "global_illumination/bblight/enabled", false)));
		CHECK(int(cf->get_value("rendering", "quality/gi_ladder_from_level", -1)) == 3);
		CHECK(bool(cf->get_value("rendering", "lights_and_shadows/contact_shadow/enabled", false)));
		// The photo look is a choice in the dialog: nothing of it in a plain project.
		CHECK_FALSE(cf->has_section_key("rendering", "quality/auto_level"));
		CHECK_FALSE(cf->has_section_key("rendering", "environment/defaults/default_environment"));
	}
}

TEST_CASE("[Editor][ProjectManager] The photo look settings reach project.godot") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("new_defaults_test").path_join("photo_look");
	DirAccess::make_dir_recursive_absolute(dir);
	HashMap<String, Variant> settings = ProjectPhotoLook::get_settings();
	settings["application/config/name"] = "photo_look";
	settings["rendering/renderer/rendering_method"] = "forward_plus";
	settings[ProjectPhotoLook::get_environment_setting()] = String("res://") + ProjectPhotoLook::get_environment_file();
	REQUIRE(ProjectOperations::create_project(dir, settings) == OK);
	Ref<ConfigFile> cf;
	cf.instantiate();
	REQUIRE(cf->load(dir.path_join("project.godot")) == OK);
	CHECK(bool(cf->get_value("rendering", "quality/auto_level", false)));
	CHECK(bool(cf->get_value("rendering", "quality/auto_level_step_down", false)));
	CHECK(String(cf->get_value("rendering", "environment/defaults/default_environment", "")) == "res://default_env.tres");
	// The settings of the photo look are the automatic level and the path tracing bounces; the environment setting is added by the dialog, and only when the template has none.
	CHECK(ProjectPhotoLook::get_settings().size() == 3);
	CHECK(int(cf->get_value("rendering", "pathtracing/max_diffuse_bounces", 0)) == 4);
	CHECK_FALSE(ProjectPhotoLook::get_settings().has(ProjectPhotoLook::get_environment_setting()));
}

TEST_CASE("[Editor][ProjectManager] The photo look environment loads and has the promised effects") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("new_defaults_test").path_join("photo_env");
	DirAccess::make_dir_recursive_absolute(dir);
	const String path = dir.path_join(ProjectPhotoLook::get_environment_file());
	if (FileAccess::exists(path)) {
		DirAccess::remove_file_or_error(path);
	}
	REQUIRE(ProjectPhotoLook::write_environment(dir) == OK);

	Ref<Environment> env = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(env.is_valid());
	CHECK(env->get_background() == Environment::BG_SKY);
	CHECK(env->get_sky().is_valid());
	CHECK(env->get_tonemapper() == Environment::TONE_MAPPER_AGX);
	CHECK(env->is_sdfgi_enabled());
	CHECK(env->is_ssr_enabled());
	CHECK(env->is_ssao_enabled());
	CHECK(env->get_ssao_method() == Environment::SSAO_METHOD_GTAO);
	CHECK(env->is_ssil_enabled());
	CHECK(env->is_glow_enabled());
	// Path tracing stays off, but when it is switched on it starts with enough samples to converge.
	CHECK_FALSE(env->is_pathtracing_enabled());
	CHECK(env->get_pathtracing_samples_per_pixel() == 8);
	CHECK(env->get_pathtracing_max_bounces() == 6);
}

TEST_CASE("[Editor][ProjectManager] Writing the photo look environment never replaces a file that is there") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("new_defaults_test").path_join("photo_env_keep");
	DirAccess::make_dir_recursive_absolute(dir);
	const String path = dir.path_join(ProjectPhotoLook::get_environment_file());
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("the template's own environment");
	}
	CHECK(ProjectPhotoLook::write_environment(dir) == OK);
	CHECK(FileAccess::get_file_as_string(path) == "the template's own environment");
}

} // namespace TestProjectNewDefaults

#endif // TOOLS_ENABLED
