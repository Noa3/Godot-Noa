/**************************************************************************/
/*  test_shadowed_fork_class.h                                            */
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

#pragma once

#include "../gdscript.h"
#include "../gdscript_analyzer.h"
#include "../gdscript_cache.h"
#include "../gdscript_compiler.h"
#include "../gdscript_parser.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "scene/main/node.h"
#include "scene/resources/packed_scene.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

// A project's own class_name, member or autoload wins over a class that only GodotN has (not in upstream Godot), with the
// warning SHADOWED_FORK_CLASS. A class with the name of an upstream Godot class is still an error. The tests use the
// classes Timeline (module timeline), SaveSystem (module savegame) and InputManager (module input_system) and return
// early in a build without the module, because then there is no collision.

namespace TestShadowedForkClass {

struct Result {
	Vector<String> errors;
	Vector<String> warnings;
	Error compile_error = OK;
	String compile_message;

	bool has_error(const String &p_text) const {
		for (const String &error : errors) {
			if (error.contains(p_text)) {
				return true;
			}
		}
		return false;
	}
	bool has_warning(const String &p_name) const {
		return warnings.has(p_name);
	}
};

static void _write(const String &p_path, const String &p_text) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static Result _analyze(const String &p_code, const String &p_path, bool p_compile = true) {
	Result result;
#ifdef DEBUG_ENABLED
	GDScriptParser::update_project_settings();
#endif // DEBUG_ENABLED
	GDScriptParser parser;
	parser.parse(p_code, p_path, false);
	GDScriptAnalyzer analyzer(&parser);
	const Error err = analyzer.analyze();
	for (const GDScriptParser::ParserError &error : parser.get_errors()) {
		result.errors.push_back(error.message);
	}
#ifdef DEBUG_ENABLED
	for (const GDScriptWarning &warning : parser.get_warnings()) {
		result.warnings.push_back(warning.get_name());
	}
#endif // DEBUG_ENABLED
	if (p_compile && err == OK) {
		GDScriptCompiler compiler;
		Ref<GDScript> script;
		script.instantiate();
		script->set_path(p_path);
		result.compile_error = compiler.compile(&parser, script.ptr(), false);
		result.compile_message = compiler.get_error();
	}
	return result;
}

// Registers a global script class for a test and removes it again, also when a check fails.
struct GlobalClass {
	StringName name;
	GlobalClass(const StringName &p_name, const String &p_path, const StringName &p_base = "Node") :
			name(p_name) {
		ScriptServer::add_global_class(name, p_base, GDScriptLanguage::get_singleton()->get_name(), p_path, false, false);
	}
	~GlobalClass() {
		ScriptServer::remove_global_class(name);
	}
};

struct Autoload {
	StringName name;
	Autoload(const StringName &p_name, const String &p_path) :
			name(p_name) {
		ProjectSettings::AutoloadInfo info;
		info.name = p_name;
		info.path = p_path;
		info.is_singleton = true;
		ProjectSettings::get_singleton()->add_autoload(info);
	}
	~Autoload() {
		ProjectSettings::get_singleton()->remove_autoload(name);
	}
};

static const char *user_script = "extends Node\n\nfunc user_only() -> int:\n\treturn 7\n";

TEST_CASE("[Modules][GDScript][ForkClass] a class_name with the name of a GodotN class is a warning, not an error") {
	if (!ClassDB::class_exists("Timeline")) {
		return;
	}
	GDScriptLanguage::get_singleton()->init();
	const String path = TestUtils::get_temp_path("fork_class_name_timeline.gd");
	const String code = String("extends Node\nclass_name Timeline\n\nfunc user_only() -> int:\n\treturn 7\n");
	_write(path, code);

	SUBCASE("the class is already registered (an existing project)") {
		GlobalClass global("Timeline", path);
		const Result result = _analyze(code, path);
		CHECK_MESSAGE(result.errors.is_empty(), String("\n").join(result.errors));
		CHECK(result.compile_error == OK);
#ifdef DEBUG_ENABLED
		CHECK(result.has_warning("SHADOWED_FORK_CLASS"));
#endif // DEBUG_ENABLED
	}

	SUBCASE("the class is not registered yet (just created in the editor)") {
		const Result result = _analyze(code, path);
		CHECK_MESSAGE(result.errors.is_empty(), String("\n").join(result.errors));
		CHECK_MESSAGE(result.compile_error == OK, result.compile_message);
#ifdef DEBUG_ENABLED
		CHECK(result.has_warning("SHADOWED_FORK_CLASS"));
#endif // DEBUG_ENABLED
	}

	SUBCASE("an inner class with the name") {
		const String inner_path = TestUtils::get_temp_path("fork_class_inner.gd");
		const String inner_code = "extends Node\n\nclass Timeline:\n\tvar x := 1\n\nfunc f():\n\tvar t: Timeline = Timeline.new()\n\treturn t.x\n";
		_write(inner_path, inner_code); // The compiler reads the script file; without it "Error while getting cache" is logged.
		const Result result = _analyze(inner_code, inner_path);
		CHECK_MESSAGE(result.errors.is_empty(), String("\n").join(result.errors));
		CHECK(result.compile_error == OK);
#ifdef DEBUG_ENABLED
		CHECK(result.has_warning("SHADOWED_FORK_CLASS"));
#endif // DEBUG_ENABLED
	}
}

TEST_CASE("[Modules][GDScript][ForkClass] a class_name with the name of an upstream class is still an error") {
	GDScriptLanguage::get_singleton()->init();
	const Result result = _analyze("extends Node\nclass_name Node2D\n", TestUtils::get_temp_path("fork_class_upstream.gd"), false);
	CHECK(result.has_error(R"(Class "Node2D" hides a native class.)"));
	CHECK_FALSE(result.has_warning("SHADOWED_FORK_CLASS"));

	// Also when a global script class with that name exists: upstream classes are never shadowed.
	const String path = TestUtils::get_temp_path("fork_class_upstream2.gd");
	GlobalClass global("Node2D", path);
	const Result registered = _analyze("extends Node\nclass_name Node2D\n", path, false);
	CHECK(registered.has_error(R"(Class "Node2D" hides a native class.)"));

	const Result member = _analyze("extends Node\nconst Node2D = 1\n", TestUtils::get_temp_path("fork_class_upstream3.gd"), false);
	CHECK(member.has_error(R"(The member "Node2D" shadows a native class.)"));
}

TEST_CASE("[Modules][GDScript][ForkClass] other scripts use the project class, ClassDB still makes the engine class") {
	if (!ClassDB::class_exists("Timeline")) {
		return;
	}
	GDScriptLanguage::get_singleton()->init();
	const String class_path = TestUtils::get_temp_path("fork_class_user_timeline.gd");
	_write(class_path, "extends Node\nclass_name Timeline\n\nfunc user_only() -> int:\n\treturn 7\n");
	GlobalClass global("Timeline", class_path);

	CHECK(ClassDB::is_class_shadowed("Timeline"));
	CHECK_FALSE(GDScriptAnalyzer::class_exists("Timeline"));
	CHECK(GDScriptAnalyzer::native_class_exists("Timeline"));

	// A member that only the project's class has: with the engine class this is a type error.
	const String user_code = "extends RefCounted\n\nfunc typed():\n\tvar t := Timeline.new()\n\treturn t.user_only()\n\nfunc native_one():\n\treturn ClassDB.instantiate(&\"Timeline\")\n\nfunc user_one():\n\treturn Timeline.new()\n";
	const String user_path = TestUtils::get_temp_path("fork_class_user_of_timeline.gd");
	const Result result = _analyze(user_code, user_path);
	CHECK_MESSAGE(result.errors.is_empty(), String("\n").join(result.errors));
	CHECK_MESSAGE(result.compile_error == OK, result.compile_message);

	// Run it.
	Ref<GDScript> gdscript;
	gdscript.instantiate();
	gdscript->set_source_code(user_code);
	gdscript->set_path(user_path);
	ERR_PRINT_OFF;
	const Error reload_error = gdscript->reload();
	ERR_PRINT_ON;
	REQUIRE(reload_error == OK);
	Ref<RefCounted> instance = memnew(RefCounted);
	instance->set_script(gdscript);

	CHECK(int(instance->call("typed")) == 7);

	Object *native = instance->call("native_one");
	REQUIRE(native != nullptr);
	CHECK(native->get_class() == "Timeline");
	CHECK(native->get_script().is_null());
	memdelete(native);

	Object *project = instance->call("user_one");
	REQUIRE(project != nullptr);
	CHECK(project->get_class() == "Node"); // The project's class extends Node and has a script.
	CHECK(!project->get_script().is_null());
	CHECK(int(project->call("user_only")) == 7);
	memdelete(project);
}

TEST_CASE("[Modules][GDScript][ForkClass] a scene that names the GodotN class by type keeps loading the engine class") {
	if (!ClassDB::class_exists("Timeline")) {
		return;
	}
	GDScriptLanguage::get_singleton()->init();
	const String class_path = TestUtils::get_temp_path("fork_class_scene_timeline.gd");
	_write(class_path, "extends Node\nclass_name Timeline\n");
	GlobalClass global("Timeline", class_path);

	const String scene_path = TestUtils::get_temp_path("fork_class_scene.tscn");
	_write(scene_path, "[gd_scene format=3]\n\n[node name=\"Root\" type=\"Node\"]\n\n[node name=\"T\" type=\"Timeline\" parent=\".\"]\n");
	Ref<PackedScene> scene = ResourceLoader::load(scene_path, "PackedScene", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(scene.is_valid());
	Node *root = scene->instantiate();
	REQUIRE(root != nullptr);
	Node *child = root->get_child(0);
	REQUIRE(child != nullptr);
	CHECK(child->get_class() == "Timeline");
	CHECK(child->get_script().is_null());
	memdelete(root);
}

TEST_CASE("[Modules][GDScript][ForkClass] a script member with the name works for the const preload idiom") {
	if (!ClassDB::class_exists("SaveSystem")) {
		return;
	}
	GDScriptLanguage::get_singleton()->init();
	const String helper_path = TestUtils::get_temp_path("fork_class_save_system_helper.gd");
	_write(helper_path, "extends RefCounted\n\nfunc user_only() -> int:\n\treturn 7\n");

	// The usual idiom: a constant with the name of the preloaded class, used as a type and as a constructor.
	const String code = vformat("extends Node\n\nconst SaveSystem = preload(\"%s\")\n\nvar helper: SaveSystem = SaveSystem.new()\n\nfunc f():\n\treturn helper.user_only()\n", helper_path);
	const Result result = _analyze(code, TestUtils::get_temp_path("fork_class_const_idiom.gd"));
	CHECK_MESSAGE(result.errors.is_empty(), String("\n").join(result.errors));
	CHECK_MESSAGE(result.compile_error == OK, result.compile_message);
#ifdef DEBUG_ENABLED
	CHECK(result.has_warning("SHADOWED_FORK_CLASS"));
#endif // DEBUG_ENABLED

	// With an upstream class the same idiom is still an error.
	const Result upstream = _analyze(vformat("extends Node\n\nconst Node3D = preload(\"%s\")\n", helper_path), TestUtils::get_temp_path("fork_class_const_upstream.gd"), false);
	CHECK(upstream.has_error(R"(The member "Node3D" shadows a native class.)"));
}

TEST_CASE("[Modules][GDScript][ForkClass] an autoload with the name of a GodotN class") {
	if (!ClassDB::class_exists("InputManager")) {
		return;
	}
	GDScriptLanguage::get_singleton()->init();
	const String autoload_path = TestUtils::get_temp_path("fork_class_autoload_input_manager.gd");
	_write(autoload_path, user_script);
	Autoload autoload("InputManager", autoload_path);

	CHECK(ClassDB::is_class_shadowed("InputManager"));
	CHECK(ClassDB::class_exists("InputManager"));

	// The autoload script itself gets the warning.
	const Result own = _analyze(user_script, autoload_path);
	CHECK_MESSAGE(own.errors.is_empty(), String("\n").join(own.errors));
#ifdef DEBUG_ENABLED
	CHECK(own.has_warning("SHADOWED_FORK_CLASS"));
#endif // DEBUG_ENABLED

	// Other scripts call the autoload's own functions: with the engine singleton type this is a type error.
	const Result user = _analyze("extends Node\n\nfunc f():\n\treturn InputManager.user_only()\n", TestUtils::get_temp_path("fork_class_autoload_user.gd"));
	CHECK_MESSAGE(user.errors.is_empty(), String("\n").join(user.errors));
	CHECK_MESSAGE(user.compile_error == OK, user.compile_message);

	// At run time the autoload fills the global of the same name (as main.cpp does) and the engine singleton stays reachable by name.
	Object *engine_singleton = Engine::get_singleton()->has_singleton("InputManager") ? Engine::get_singleton()->get_singleton_object("InputManager") : nullptr;
	Ref<GDScript> gdscript;
	gdscript.instantiate();
	gdscript->set_source_code("extends RefCounted\n\nfunc f():\n\treturn InputManager.user_only()\n\nfunc engine():\n\treturn Engine.get_singleton(&\"InputManager\")\n");
	gdscript->set_path(TestUtils::get_temp_path("fork_class_autoload_run.gd"));
	ERR_PRINT_OFF;
	const Error reload_error = gdscript->reload();
	ERR_PRINT_ON;
	REQUIRE(reload_error == OK);
	Node *autoload_node = memnew(Node);
	Ref<GDScript> autoload_script;
	autoload_script.instantiate();
	autoload_script->set_source_code(user_script);
	autoload_script->set_path(autoload_path);
	REQUIRE(autoload_script->reload() == OK);
	autoload_node->set_script(autoload_script);
	GDScriptLanguage::get_singleton()->add_global_constant("InputManager", autoload_node);
	Ref<RefCounted> instance = memnew(RefCounted);
	instance->set_script(gdscript);
	CHECK(int(instance->call("f")) == 7);
	if (engine_singleton != nullptr) {
		Object *reached = instance->call("engine");
		CHECK(reached == engine_singleton);
		GDScriptLanguage::get_singleton()->add_global_constant("InputManager", engine_singleton);
	}
	memdelete(autoload_node);
}

} // namespace TestShadowedForkClass
