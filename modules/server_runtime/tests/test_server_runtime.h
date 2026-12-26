/**************************************************************************/
/*  test_server_runtime.h                                                 */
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

#include "../server_runtime.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "tests/test_macros.h"

namespace TestServerRuntime {

static String echo_command(const PackedStringArray &p_args) {
	return "[" + String("|").join(p_args) + "]";
}

static void no_return_command(const PackedStringArray &p_args) {
}

TEST_CASE("[ServerRuntime] Splitting a command line") {
	PackedStringArray t = ServerRuntime::split_command_line("kick 12 \"too slow\"  now");
	CHECK(t.size() == 4);
	CHECK(t[0] == "kick");
	CHECK(t[1] == "12");
	CHECK(t[2] == "too slow");
	CHECK(t[3] == "now");

	t = ServerRuntime::split_command_line("  say \"a \\\"quoted\\\" word\" ");
	CHECK(t.size() == 2);
	CHECK(t[1] == "a \"quoted\" word");

	t = ServerRuntime::split_command_line("name \"\"");
	CHECK(t.size() == 2);
	CHECK(t[1] == "");

	CHECK(ServerRuntime::split_command_line("   ").is_empty());
}

TEST_CASE("[ServerRuntime] Reading arguments") {
	Vector<String> args;
	args.push_back("--headless");
	args.push_back("--port=7777");
	args.push_back("--max-players");
	args.push_back("8");
	args.push_back("--no-console");
	args.push_back("-x");
	HashMap<String, String> values;
	ServerRuntime::parse_arguments(args, values);
	CHECK(values["port"] == "7777");
	CHECK(values["max_players"] == "8");
	CHECK(values["no_console"] == "true");
	CHECK(values["headless"] == "true");
	CHECK(!values.has("x"));
}

TEST_CASE("[ServerRuntime] Options use the type of the default") {
	ServerRuntime *r = memnew(ServerRuntime);
	r->declare_option("test_unset_option", 5, "x");
	CHECK(r->get_option("test_unset_option").get_type() == Variant::INT);
	CHECK(int(r->get_option("test_unset_option")) == 5);
	CHECK(int(r->get_option("TEST-unset-option", 9)) == 9);
	CHECK(r->get_option_source("test_unset_option") == "default");
	CHECK(!r->has_option("test_unset_option"));
	Dictionary o = r->get_options();
	CHECK(o.has("test_unset_option"));
	memdelete(r);
}

TEST_CASE("[ServerRuntime] Environment variables fill options") {
	ServerRuntime *r = memnew(ServerRuntime);
	r->set_env_prefix("GODOT_NOA_TEST_");
	OS::get_singleton()->set_environment("GODOT_NOA_TEST_PORT", "4242");
	OS::get_singleton()->set_environment("GODOT_NOA_TEST_VERBOSE", "yes");
	OS::get_singleton()->set_environment("GODOT_NOA_TEST_NAME", "My Server");
	CHECK(int(r->get_option("port", 7777)) == 4242);
	CHECK(bool(r->get_option("verbose", false)) == true);
	CHECK(String(r->get_option("name", "x")) == "My Server");
	CHECK(r->get_option_source("port") == "environment");
	OS::get_singleton()->set_environment("GODOT_NOA_TEST_PORT", "abc");
	ERR_PRINT_OFF;
	CHECK(int(r->get_option("port", 7777)) == 7777);
	ERR_PRINT_ON;
	OS::get_singleton()->unset_environment("GODOT_NOA_TEST_PORT");
	OS::get_singleton()->unset_environment("GODOT_NOA_TEST_VERBOSE");
	OS::get_singleton()->unset_environment("GODOT_NOA_TEST_NAME");
	memdelete(r);
}

TEST_CASE("[ServerRuntime] Commands") {
	ServerRuntime *r = memnew(ServerRuntime);
	CHECK(r->has_command("help"));
	CHECK(r->has_command("QUIT"));
	CHECK(r->execute("").is_empty());
	CHECK(r->execute("nosuchthing").contains("Unknown command"));

	r->register_command("echo", callable_mp_static(&echo_command), "Repeats.", "echo <words>");
	CHECK(r->execute("echo a \"b c\" d") == "[a|b c|d]");
	CHECK(r->execute("ECHO") == "[]");
	CHECK(r->execute("help").contains("echo"));
	CHECK(r->execute("help echo").contains("echo <words>"));

	r->register_command("silent", callable_mp_static(&no_return_command));
	CHECK(r->execute("silent x").is_empty());

	// A game's command replaces a built-in one.
	r->register_command("status", callable_mp_static(&echo_command));
	CHECK(r->execute("status 1") == "[1]");

	r->unregister_command("echo");
	CHECK(!r->has_command("echo"));
	CHECK(r->execute("kick").contains("Usage"));
	memdelete(r);
}

TEST_CASE("[ServerRuntime] The config command hides secrets") {
	ServerRuntime *r = memnew(ServerRuntime);
	r->set_env_prefix("GODOT_NOA_TEST_");
	OS::get_singleton()->set_environment("GODOT_NOA_TEST_PASSWORD", "hunter2");
	r->declare_option("password", "", "Join password");
	r->declare_option("port", 7777);
	String text = r->execute("config");
	CHECK(!text.contains("hunter2"));
	CHECK(text.contains("********"));
	CHECK(text.contains("7777"));
	CHECK(String(r->get_option("password")) == "hunter2");
	OS::get_singleton()->unset_environment("GODOT_NOA_TEST_PASSWORD");
	memdelete(r);
}

TEST_CASE("[ServerRuntime] Server log: text, json and rotation") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("server_runtime_test_log");
	DirAccess::make_dir_recursive_absolute(dir);
	const String path = dir.path_join("server.log");
	DirAccess::remove_absolute(path);
	DirAccess::remove_absolute(path + ".1");
	DirAccess::remove_absolute(path + ".2");

	ServerRuntime *r = memnew(ServerRuntime);
	CHECK(r->open_log(path, "text", 1, 2));
	CHECK(r->is_log_open());
	Dictionary fields;
	fields["id"] = 4;
	r->log("info", "player joined", fields);
	r->close_log();
	String text = FileAccess::get_file_as_string(path);
	CHECK(text.contains("[INFO] player joined id=4"));
	CHECK(text.begins_with("["));

	// json: one object per line.
	CHECK(r->open_log(path, "json", 1, 2));
	r->log("warn", "slow tick", fields);
	r->close_log();
	text = FileAccess::get_file_as_string(path);
	CHECK(FileAccess::exists(path + ".1")); // The first start's log was kept.
	Ref<JSON> json;
	json.instantiate();
	CHECK(json->parse(text.strip_edges()) == OK);
	Dictionary d = json->get_data();
	CHECK(String(d["level"]) == "warn");
	CHECK(String(d["message"]) == "slow tick");
	CHECK(int(Dictionary(d["fields"])["id"]) == 4);

	// rotation at 1 MB
	CHECK(r->open_log(path, "text", 1, 2));
	const String filler = String("x").repeat(100);
	for (int i = 0; i < 25000; i++) {
		r->write_log_only("debug", filler);
	}
	r->close_log();
	CHECK(FileAccess::exists(path + ".1"));
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
	CHECK(f->get_length() < 1024 * 1024 + 4096);
	CHECK(!FileAccess::exists(path + ".3"));
	memdelete(r);
}

} // namespace TestServerRuntime
