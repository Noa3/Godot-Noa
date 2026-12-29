/**************************************************************************/
/*  test_justamcp_render_snapshot.h                                       */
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


#pragma once

#include "tests/test_macros.h"

#include "../tools/justamcp_project_tools.h"

#include "core/config/project_settings.h"

TEST_CASE("[Modules][JustAMCP] run_project_script is off by default and only takes project files") {
	JustAMCPProjectTools *tools = memnew(JustAMCPProjectTools);
	Dictionary args;
	args["path"] = "res://main.gd";

	// Off by default.
	Dictionary r = tools->execute_tool("run_project_script", args);
	CHECK(String(r.get("error", "")).begins_with("denied:"));

	ProjectSettings::get_singleton()->set_setting("blazium/justamcp/allow_run_project_script", true);
	const char *bad[] = { "", "/etc/passwd", "user://x.gd", "res://../x.gd", "res://.godot/x.gd", "res://a\\b.gd", "res://x.txt", "res://missing_file_for_test.gd" };
	for (const char *p : bad) {
		args["path"] = String(p);
		r = tools->execute_tool("run_project_script", args);
		INFO(p);
		CHECK(String(r.get("error", "")).begins_with("validation:"));
		CHECK_FALSE(bool(r.get("ok", false)));
	}
	ProjectSettings::get_singleton()->set_setting("blazium/justamcp/allow_run_project_script", false);
	memdelete(tools);
}
