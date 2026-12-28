/**************************************************************************/
/*  test_justamcp_render_snapshot.cpp                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/
/* Copyright (c) 2024-present Blazium Engine contributors.                */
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


#ifdef TESTS_ENABLED

#include "test_justamcp_render_snapshot.h"

#include "../tools/justamcp_render_snapshot.h"

void test_justamcp_render_snapshot() {
	// Only plain paths of the opened project are accepted.
	CHECK(justamcp_snapshot_check_project_path("res://main.gd", "gd").is_empty());
	CHECK(justamcp_snapshot_check_project_path("res://a/b.tscn", "tscn,scn").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_project_path("/etc/passwd", "gd").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_project_path("res://../outside.gd", "gd").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_project_path("user://x.gd", "gd").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_project_path("res://main.txt", "gd").is_empty());

	CHECK(justamcp_snapshot_check_renderer("", "").is_empty());
	CHECK(justamcp_snapshot_check_renderer("mobile", "vulkan").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_renderer("mobile; rm -rf /", "").is_empty());
	CHECK_FALSE(justamcp_snapshot_check_renderer("", "directx").is_empty());

	Dictionary p;
	CHECK(justamcp_snapshot_target_frame(p, 30) == 10);
	p["time_sec"] = 1.5;
	CHECK(justamcp_snapshot_target_frame(p, 30) == 45);
	p["frame"] = 7;
	CHECK(justamcp_snapshot_target_frame(p, 30) == 7);
	p["frame"] = -3;
	CHECK(justamcp_snapshot_target_frame(p, 30) == 1);

	CHECK(justamcp_snapshot_script_is_main_loop("# demo\nextends SceneTree\nfunc _init(): pass"));
	CHECK(justamcp_snapshot_script_is_main_loop("@tool\nextends MainLoop # comment\n"));
	CHECK_FALSE(justamcp_snapshot_script_is_main_loop("extends Node3D\nfunc _ready(): pass"));
	CHECK_FALSE(justamcp_snapshot_script_is_main_loop("class_name Foo\nextends \"res://base.gd\"\n"));

	const String log =
			"Godot Engine v4.9\n"
			"SCRIPT ERROR: Parse Error: Identifier \"x\" not declared in the current scope.\n"
			"          at: GDScript::reload (res://main.gd:12)\n"
			"WARNING: Shader compiled slowly\n"
			"     at: compile (servers/rendering/foo.cpp:77)\n"
			"\x1b[31mERROR: Something broke\x1b[0m\n"
			"   Details of the failure\n"
			"   at: _process (res://scene.gd:5)\n"
			"ERROR: Something broke\n"
			"   Details of the failure\n"
			"   at: _process (res://scene.gd:5)\n";
	const Array issues = justamcp_snapshot_parse_log(log);
	REQUIRE(issues.size() == 3);
	Dictionary first = issues[0];
	CHECK(String(first["severity"]) == "error");
	CHECK(String(first["kind"]) == "SCRIPT ERROR");
	CHECK(String(first["file"]) == "res://main.gd");
	CHECK(int(first["line"]) == 12);
	CHECK(String(first["function"]) == "GDScript::reload");
	Dictionary warning = issues[1];
	CHECK(String(warning["severity"]) == "warning");
	CHECK(int(warning["line"]) == 77);
	Dictionary dup = issues[2];
	CHECK(String(dup["message"]) == "Something broke");
	CHECK(int(dup["count"]) == 2);
	CHECK(String(dup["details"]).contains("Details"));

	CHECK(justamcp_snapshot_runner_source().contains("get_rendering_not_ready_reasons"));
}

#endif // TESTS_ENABLED
