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

#include "../tools/justamcp_editor_tools.h"
#include "../tools/justamcp_project_tools.h"
#include "../tools/justamcp_settings_resolver.h"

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

TEST_CASE("[Modules][JustAMCP] MCP cannot change its own access settings") {
	const char *protected_keys[] = {
		"blazium/justamcp/allow_eval",
		"blazium/justamcp/allow_quit",
		"blazium/justamcp/allow_run_project_script",
		"blazium/justamcp/allow_execute_tool_bypass",
		"blazium/justamcp/runtime_token",
		"blazium/justamcp/override_editor_settings",
		"blazium/justamcp/bind_to_localhost_only",
		"blazium/justamcp/oauth_enabled",
		"blazium/justamcp/oauth_authorization_servers",
		"blazium/justamcp/client_id",
		"blazium/justamcp/client_secret",
		"blazium/justamcp/require_local_bearer",
		"blazium/justamcp/local_bearer",
		"blazium/justamcp/streamable_http_strict_origin",
		"blazium/justamcp/mcp_clients",
		"blazium/justamcp/bridge_url_allow_hosts",
		"blazium/justamcp/session_starts_read_only",
		"blazium/justamcp/tools/remote_control_tools",
		"blazium/justamcp/tools/remote_control_tools/blazium_remote_control_exec",
		"blazium/remote_control/server_enabled",
		"blazium/remote_control/bind_address",
		"blazium/remote_control/token",
		"blazium/remote_control/allow_eval",
		"BLAZIUM/JustAMCP/Allow_Eval",
	};
	for (const char *k : protected_keys) {
		INFO(k);
		CHECK(JustAMCPSettingsResolver::is_protected_setting_key(k));
	}
	const char *open_keys[] = {
		"application/config/name",
		"display/window/size/viewport_width",
		"blazium/justamcp/server_port",
		"blazium/justamcp/list_page_size",
		"blazium/justamcp/tools/scene_tools/blazium_create_node",
		"blazium/justamcp/checkpoint_before_destructive",
		"interface/editor/display_scale",
	};
	for (const char *k : open_keys) {
		INFO(k);
		CHECK_FALSE(JustAMCPSettingsResolver::is_protected_setting_key(k));
	}

	// The tools refuse before touching any setting (set_project_setting would otherwise save project.godot).
	ProjectSettings *ps = ProjectSettings::get_singleton();
	const bool prev_eval = bool(ps->get_setting("blazium/justamcp/allow_eval", false));
	JustAMCPProjectTools *project_tools = memnew(JustAMCPProjectTools);
	Dictionary args;
	args["key"] = "blazium/justamcp/allow_eval";
	args["value"] = true;
	Dictionary r = project_tools->execute_tool("set_project_setting", args);
	CHECK_FALSE(bool(r.get("ok", true)));
	CHECK(String(r.get("error", "")).begins_with("denied:"));
	CHECK(bool(ps->get_setting("blazium/justamcp/allow_eval", false)) == prev_eval);
	args["key"] = "blazium/remote_control/token";
	args["value"] = "abc";
	r = project_tools->execute_tool("set_project_setting", args);
	CHECK(String(r.get("error", "")).begins_with("denied:"));
	memdelete(project_tools);

	JustAMCPEditorTools *editor_tools = memnew(JustAMCPEditorTools);
	Dictionary eargs;
	eargs["setting"] = "blazium/justamcp/allow_eval";
	eargs["value"] = true;
	r = editor_tools->execute_tool("editor_set_settings", eargs);
	CHECK_FALSE(bool(r.get("ok", true)));
	CHECK(String(r.get("error", "")).begins_with("denied:"));
	memdelete(editor_tools);
}
