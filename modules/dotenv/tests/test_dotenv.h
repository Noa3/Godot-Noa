/**************************************************************************/
/*  test_dotenv.h                                                         */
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

#include "../env.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

// Written from the documented behaviour of ENV (doc_classes/ENV.xml) and the
// common dotenv file conventions.
namespace TestDotEnv {

TEST_CASE("[Modules][ENV] parse reads the usual dotenv syntax") {
	const Dictionary env = ENV::parse_text(
			"# comment\n"
			"\n"
			"PLAIN=value\n"
			"  SPACED = padded value  \n"
			"export EXPORTED=yes\n"
			"QUOTED=\"two words\"\n"
			"SINGLE='no $expansion \\n here'\n"
			"ESCAPED=\"line1\\nline2\\t\\\"q\\\"\"\n"
			"INLINE=abc # trailing comment\n"
			"HASH=abc#notacomment\n"
			"HEX=#ff0000\n"
			"SPACED_COMMENT= # all comment\n"
			"EMPTY=\n"
			"AFTER_QUOTE=\"x\" # comment\n"
			"MULTI=\"first\nsecond\"\n"
			"DUP=1\n"
			"DUP=2\n"
			"CRLF=ok\r\n");
	CHECK(String(env["PLAIN"]) == "value");
	CHECK(String(env["SPACED"]) == "padded value");
	CHECK(String(env["EXPORTED"]) == "yes");
	CHECK(String(env["QUOTED"]) == "two words");
	CHECK(String(env["SINGLE"]) == "no $expansion \\n here");
	CHECK(String(env["ESCAPED"]) == "line1\nline2\t\"q\"");
	CHECK(String(env["INLINE"]) == "abc");
	CHECK(String(env["HASH"]) == "abc#notacomment");
	CHECK(String(env["HEX"]) == "#ff0000");
	CHECK(String(env["SPACED_COMMENT"]).is_empty());
	CHECK(env.has("EMPTY"));
	CHECK(String(env["EMPTY"]).is_empty());
	CHECK(String(env["AFTER_QUOTE"]) == "x");
	CHECK(String(env["MULTI"]) == "first\nsecond");
	CHECK(String(env["DUP"]) == "2");
	CHECK(String(env["CRLF"]) == "ok");
}

TEST_CASE("[Modules][ENV] parse survives bad input") {
	CHECK(ENV::parse_text("").is_empty());
	CHECK(ENV::parse_text("\n\n  \n# only comments\n").is_empty());
	CHECK(ENV::parse_text("no equals sign\nGOOD=1\n").size() == 1);
	CHECK(ENV::parse_text("=novalue\nGOOD=1\n").size() == 1);
	CHECK(ENV::parse_text("BAD KEY=1\nGOOD=1\n").size() == 1);
	// an unterminated quote drops that assignment, later lines still count
	const Dictionary open = ENV::parse_text("OPEN=\"never closed\nGOOD=1\n");
	CHECK(String(open["GOOD"]).is_empty() == false);
	CHECK(!open.has("OPEN"));
	// byte order mark
	CHECK(String(ENV::parse_text(String::utf8("\xEF\xBB\xBF"
											  "A=1"))["A"]) == "1");

	String huge;
	for (int i = 0; i < 20000; i++) {
		huge += vformat("KEY_%d=value %d\n", i, i);
	}
	CHECK(ENV::parse_text(huge).size() == 20000);
}

TEST_CASE("[Modules][ENV] serialize and parse round-trip") {
	Dictionary values;
	values["A"] = "plain";
	values["B"] = "with space";
	values["C"] = "quote \" and \\ slash";
	values["D"] = "line\nbreak";
	values["E"] = "#hash";
	values["F"] = "";
	values["G"] = "  padded  ";
	const Dictionary back = ENV::parse_text(ENV::serialize(values));
	CHECK(back == values);
}

TEST_CASE("[Modules][ENV] cache, typed getters and settings") {
	ENV env;
	env.set_env("NAME", "godot");
	CHECK(env.has_env("NAME"));
	CHECK(String(env.get_env("NAME")) == "godot");
	CHECK(String(env.get_env("MISSING_KEY_FOR_TEST", "fallback")) == "fallback");
	CHECK(!env.has_env("MISSING_KEY_FOR_TEST"));
	env.set_env("EMPTY_KEY_IGNORED", "x");
	ERR_PRINT_OFF;
	env.set_env("", "x");
	ERR_PRINT_ON;
	CHECK(!env.has_env(""));

	env.populate(ENV::parse_text("I=42\nBAD_I=4x\nF=2.5\nB1=TRUE\nB2=off\nB3=maybe\nLIST=a, b ,,c\nV2=1, 2\nV3=(1,2,3)\nV4=1,2,3,4\nBADV=1,2,3\nCOL=#ff0000\nCOL2=0.5,0.25,0\nCOLN=red\nJSON={\"k\": [1, 2]}\nBADJSON={nope\n"));
	CHECK(env.get_env_int("I") == 42);
	CHECK(env.get_env_int("BAD_I", 7) == 7);
	CHECK(env.get_env_int("NOPE_FOR_TEST", 9) == 9);
	CHECK(env.get_env_float("F") == doctest::Approx(2.5));
	CHECK(env.get_env_float("NAME", 1.5) == doctest::Approx(1.5));
	CHECK(env.get_env_bool("B1"));
	CHECK(!env.get_env_bool("B2", true));
	CHECK(env.get_env_bool("B3", true));
	CHECK(!env.get_env_bool("B3", false));

	const TypedArray<String> list = env.get_env_array("LIST");
	REQUIRE(list.size() == 3);
	CHECK(String(list[1]) == "b");
	CHECK(env.get_env_array("LIST", TypedArray<String>(), ";").size() == 1);

	CHECK(env.get_env_vector2("V2") == Vector2(1, 2));
	CHECK(env.get_env_vector3("V3") == Vector3(1, 2, 3));
	CHECK(env.get_env_vector4("V4") == Vector4(1, 2, 3, 4));
	CHECK(env.get_env_vector2("BADV", Vector2(9, 9)) == Vector2(9, 9));
	CHECK(env.get_env_vector3("V2", Vector3(5, 5, 5)) == Vector3(5, 5, 5));

	CHECK(env.get_env_color("COL") == Color(1, 0, 0));
	CHECK(env.get_env_color("COL2").is_equal_approx(Color(0.5, 0.25, 0, 1)));
	CHECK(env.get_env_color("COLN") == Color::named("red"));
	CHECK(env.get_env_color("NAME", Color(0, 1, 0)) == Color(0, 1, 0));

	CHECK(Array(Dictionary(env.get_env_dict("JSON"))["k"]).size() == 2);
	CHECK(env.get_env_dict("BADJSON").is_empty());

	env.set_bool_whitelist(Array({ "ja" }), Array({ "nein" }));
	env.set_env("J", "JA");
	CHECK(env.get_env_bool("J"));
	CHECK(env.get_env_bool("B1", false) == false);
}

TEST_CASE("[Modules][ENV] groups, matching, missing and removal") {
	ENV env;
	env.populate(ENV::parse_text("DB_HOST=h\nDB_PORT=1\nAPP_NAME=x\n"));
	CHECK(env.get_env_group("DB_").size() == 2);
	CHECK(env.get_env_group("").size() == 3);
	CHECK(env.get_envs_matching("^APP_").size() == 1);
	CHECK(env.get_envs_matching("PORT$").size() == 1);
	ERR_PRINT_OFF;
	CHECK(env.get_envs_matching("([").is_empty());
	ERR_PRINT_ON;

	CHECK(env.require_envs(Array({ "DB_HOST", "DB_PORT" })));
	CHECK(!env.require_envs(Array({ "DB_HOST", "NOT_THERE_FOR_TEST" })));
	const TypedArray<String> missing = env.get_missing_envs(Array({ "DB_HOST", "NOT_THERE_FOR_TEST" }));
	REQUIRE(missing.size() == 1);
	CHECK(String(missing[0]) == "NOT_THERE_FOR_TEST");

	env.remove_env("DB_HOST");
	CHECK(!env.has_env("DB_HOST"));
	env.remove_env("never_existed"); // no error
	CHECK(env.get_all_env().size() == 2);
	env.clear();
	CHECK(env.get_all_env().is_empty());
}

TEST_CASE("[Modules][ENV] populate and override rules") {
	ENV env;
	env.set_env("A", "old");
	const Dictionary applied = env.populate(ENV::parse_text("A=new\nB=1\n"), false);
	CHECK(String(env.get_env("A")) == "old");
	CHECK(applied.size() == 1);
	env.populate(ENV::parse_text("A=new\n"), true);
	CHECK(String(env.get_env("A")) == "new");
}

static Variant virtual_resolver(const String &p_key) {
	return p_key == "VIRTUAL_KEY" ? Variant("virtual") : Variant();
}

TEST_CASE("[Modules][ENV] operating system variables and resolver") {
	ENV env;
	const String key = "GODOT_NOA_ENV_TEST_VARIABLE";
	OS::get_singleton()->set_environment(key, "from_os");
	CHECK(env.has_env(key));
	CHECK(String(env.get_env(key)) == "from_os");

	env.set_env(key, "from_cache");
	CHECK(!env.get_prioritize_os_env());
	CHECK(String(env.get_env(key)) == "from_cache");
	env.set_prioritize_os_env(true);
	CHECK(env.get_prioritize_os_env());
	CHECK(String(env.get_env(key)) == "from_os");

	env.set_resolver(callable_mp_static(&virtual_resolver));
	CHECK(String(env.get_env("VIRTUAL_KEY")) == "virtual");
	CHECK(String(env.get_env(key)) == "from_os");
	env.set_resolver(Callable());
	CHECK(!env.has_env("VIRTUAL_KEY"));

	env.set_prioritize_os_env(false);
	env.set_env("PUSHED_BY_TEST", "pushed");
	env.push_to_os_env();
	CHECK(OS::get_singleton()->get_environment("PUSHED_BY_TEST") == "pushed");
	OS::get_singleton()->unset_environment("PUSHED_BY_TEST");
	OS::get_singleton()->unset_environment(key);
}

TEST_CASE("[Modules][ENV] expand_string") {
	ENV env;
	env.populate(ENV::parse_text("HOST=example.org\nPORT=8080\nEMPTY=\n"));
	CHECK(env.expand_string("http://${HOST}:${PORT}/") == "http://example.org:8080/");
	CHECK(env.expand_string("$HOST/path") == "example.org/path");
	CHECK(env.expand_string("${MISSING_FOR_TEST:-fallback}") == "fallback");
	CHECK(env.expand_string("${EMPTY:-fallback}") == "fallback");
	CHECK(env.expand_string("${HOST:-fallback}") == "example.org");
	CHECK(env.expand_string("${MISSING_FOR_TEST}x") == "x");
	CHECK(env.expand_string("cost: \\$5") == "cost: $5");
	CHECK(env.expand_string("unterminated ${HOST") == "unterminated ${HOST");
	CHECK(env.expand_string("lone $ sign and $1") == "lone $ sign and $1");
	CHECK(env.expand_string("").is_empty());
}

TEST_CASE("[Modules][ENV] files, auto_config, refresh, save and exports") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("env_module_test");
	DirAccess::make_dir_recursive_absolute(dir);
	auto write = [&](const String &p_name, const String &p_text) {
		Ref<FileAccess> f = FileAccess::open(dir.path_join(p_name), FileAccess::WRITE);
		f->store_string(p_text);
	};
	write(".env", "A=base\nB=base\n");
	write(".env.local", "B=local\n");
	write(".env.dev", "C=dev\n");

	ENV env;
	env.auto_config(dir, "dev");
	CHECK(String(env.get_env("A")) == "base");
	CHECK(String(env.get_env("B")) == "local");
	CHECK(String(env.get_env("C")) == "dev");
	CHECK(env.get_env_files().size() == 3);
	CHECK(env.has_env_file(dir.path_join(".env")));
	CHECK(!env.has_env_file(dir.path_join(".env.prod")));

	// missing files are not an error
	CHECK(env.config(dir.path_join("missing.env")).is_empty());
	CHECK(env.get_envs_from_file(dir.path_join("missing.env")).is_empty());
	CHECK(env.get_envs_from_file(dir.path_join(".env.dev")).size() == 1);

	// refresh picks up edits; without override it keeps existing values
	write(".env", "A=changed\nNEW=1\n");
	env.refresh(false);
	CHECK(String(env.get_env("A")) == "base");
	CHECK(String(env.get_env("NEW")) == "1");
	env.refresh(true);
	CHECK(String(env.get_env("A")) == "changed");

	env.set_env("SPACED", "two words");
	env.save(dir.path_join("saved.env"));
	ENV other;
	other.config(dir.path_join("saved.env"));
	CHECK(String(other.get_env("SPACED")) == "two words");
	CHECK(other.get_all_env() == env.get_all_env());

	env.generate_example(dir.path_join("example.env"));
	const Dictionary example = ENV::parse_text(FileAccess::get_file_as_string(dir.path_join("example.env")));
	CHECK(example.size() == env.get_all_env().size());
	CHECK(String(example["SPACED"]).is_empty());

	env.export_json(dir.path_join("out.json"));
	CHECK(FileAccess::get_file_as_string(dir.path_join("out.json")).contains("\"SPACED\""));

	ERR_PRINT_OFF;
	env.save(dir.path_join("no_such_dir/x.env")); // reports an error, does not crash
	ERR_PRINT_ON;

	// a large file is refused instead of read
	{
		Ref<FileAccess> f = FileAccess::open(dir.path_join("big.env"), FileAccess::WRITE);
		f->resize(17 * 1024 * 1024);
	}
	CHECK(env.config(dir.path_join("big.env")).is_empty());

	DirAccess::remove_file_or_error(dir.path_join(".env"));
	DirAccess::remove_file_or_error(dir.path_join(".env.local"));
	DirAccess::remove_file_or_error(dir.path_join(".env.dev"));
	DirAccess::remove_file_or_error(dir.path_join("saved.env"));
	DirAccess::remove_file_or_error(dir.path_join("example.env"));
	DirAccess::remove_file_or_error(dir.path_join("out.json"));
	DirAccess::remove_file_or_error(dir.path_join("big.env"));
}

TEST_CASE("[Modules][ENV] parse_buffer and bind_env") {
	ENV env;
	const CharString utf8 = String::utf8("A=ä\nB=2\n").utf8();
	PackedByteArray bytes;
	bytes.resize(utf8.length());
	memcpy(bytes.ptrw(), utf8.get_data(), utf8.length());
	const Dictionary parsed = env.parse_buffer(bytes);
	CHECK(String(parsed["A"]) == String::utf8("ä"));
	CHECK(env.parse_buffer(PackedByteArray()).is_empty());

	env.populate(ENV::parse_text("SPEED=2.5\nLABEL=hello\nFLAG=true\nNOPE_PROP=1\n"));
	Ref<Resource> resource;
	resource.instantiate();
	Dictionary map;
	map["LABEL"] = "resource_name";
	map["MISSING_ENV_KEY"] = "resource_name";
	map["NOPE_PROP"] = "no_such_property";
	map["SPEED"] = 5; // not a property name, ignored
	env.bind_env(resource.ptr(), map);
	CHECK(resource->get_name() == "hello");
	ERR_PRINT_OFF;
	env.bind_env(nullptr, map);
	ERR_PRINT_ON;
}

} // namespace TestDotEnv
