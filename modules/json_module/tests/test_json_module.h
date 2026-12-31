/**************************************************************************/
/*  test_json_module.h                                                    */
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

#include "../json_file.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

// Written from the documented behaviour of JSONFile (doc_classes/JSONFile.xml), RFC 8259 and the JSON Lines format.
namespace TestJSONModule {

TEST_CASE("[Modules][JSONFile] strip_comments keeps strings, columns of code and line numbers") {
	CHECK(JSONFile::strip_comments("{\"a\": 1 // note\n}").contains("\"a\": 1"));
	CHECK(!JSONFile::strip_comments("{\"a\": 1 // note\n}").contains("note"));
	const String block = JSONFile::strip_comments("{ /* one\ntwo */ \"a\": 2 }");
	CHECK(!block.contains("one"));
	CHECK(!block.contains("two"));
	CHECK(block.count("\n") == 1);
	// comment markers inside strings are text
	const String in_string = "{\"url\": \"http://x/*y*/\", \"q\": \"a\\\" // b\"}";
	CHECK(JSONFile::strip_comments(in_string) == in_string);
	// an unterminated block comment swallows the rest, an unterminated line comment ends at the end
	CHECK(JSONFile::strip_comments("1 /* open").strip_edges() == "1");
	CHECK(JSONFile::strip_comments("1 // open").strip_edges() == "1");
	CHECK(JSONFile::strip_comments("").is_empty());
}

TEST_CASE("[Modules][JSONFile] parse_text reads JSON, JSONC and JSONL") {
	Ref<JSONFile> file;
	file.instantiate();
	CHECK(file->parse_text("{\"a\": [1, 2, {\"b\": true}]}") == OK);
	CHECK(Dictionary(file->get_data()).has("a"));
	CHECK(file->get_raw_text() == "{\"a\": [1, 2, {\"b\": true}]}");

	CHECK(file->parse_text("{\"a\": 1 // c\n}", false) == ERR_PARSE_ERROR);
	CHECK(file->get_error_line() == 1);
	CHECK(file->parse_text("{\n\"a\": 1,\n\"b\": ]\n}") == ERR_PARSE_ERROR);
	CHECK(file->get_error_line() == 3);
	CHECK(!file->get_error_message().is_empty());
	CHECK(file->parse_text("{\"a\": 1 // c\n}", true) == OK);

	CHECK(file->parse_text("{\"n\": 1}\n\n{\"n\": 2}\r\n[3]\n", false, true) == OK);
	const Array records = file->get_data();
	REQUIRE(records.size() == 3);
	CHECK(double(Dictionary(records[1])["n"]) == 2);
	CHECK(Array(records[2]).size() == 1);

	CHECK(file->parse_text("{\"n\": 1}\n{broken}\n", false, true) == ERR_PARSE_ERROR);
	CHECK(file->get_error_line() == 2);

	// a byte order mark in front is ignored
	const String with_bom = String::chr(0xFEFF) + "[1]";
	CHECK(file->parse_text(with_bom) == OK);
}

TEST_CASE("[Modules][JSONFile] a failed parse keeps the data of the last good one") {
	Ref<JSONFile> file;
	file.instantiate();
	REQUIRE(file->parse_text("[1, 2]") == OK);
	CHECK(file->parse_text("[1, 2") != OK);
	CHECK(Array(file->get_data()).size() == 2);
}

TEST_CASE("[Modules][JSONFile] validate_text, format_text and minify_text") {
	Dictionary good = JSONFile::validate_text("{\"a\": 1}");
	CHECK(bool(good["valid"]));
	CHECK(int(good["error_line"]) == 0);
	Dictionary bad = JSONFile::validate_text("{\n\"a\": \n}");
	CHECK(!bool(bad["valid"]));
	CHECK(int(bad["error_line"]) >= 1);
	CHECK(!String(bad["error_message"]).is_empty());
	CHECK(bool(JSONFile::validate_text("{\"a\": 1} // x", true)["valid"]));
	CHECK(!bool(JSONFile::validate_text("{\"a\": 1} // x", false)["valid"]));
	CHECK(bool(JSONFile::validate_text("1\n2\n", false, true)["valid"]));

	CHECK(JSONFile::minify_text("{ \"b\" : [ 1 , 2 ] , \"a\" : \"x\" }") == "{\"b\":[1,2],\"a\":\"x\"}");
	CHECK(JSONFile::minify_text("{broken").is_empty());
	CHECK(JSONFile::format_text("{\"b\":1,\"a\":2}", "  ", true) == "{\n  \"a\": 2,\n  \"b\": 1\n}");
	CHECK(JSONFile::format_text("{\"b\":1} /* c */", "", false, true) == "{\"b\":1}");
	CHECK(JSONFile::format_text("nope").is_empty());
}

TEST_CASE("[Modules][JSONFile] paths: has_path, get_value_at_path, set_value_at_path") {
	Ref<JSONFile> file;
	file.instantiate();
	REQUIRE(file->parse_text("{\"a\": {\"list\": [10, {\"x\": \"y\"}]}, \"t\": true}") == OK);
	CHECK(file->has_path("a.list.0"));
	CHECK(file->has_path("a.list.1.x"));
	CHECK(!file->has_path("a.list.2"));
	CHECK(!file->has_path("a.list.-1"));
	CHECK(!file->has_path("a.list.x"));
	CHECK(!file->has_path("t.deeper"));
	CHECK(!file->has_path("missing"));
	CHECK(double(file->get_value_at_path("a.list.0")) == 10);
	CHECK(file->get_value_at_path("a.list.1.x") == Variant("y"));
	CHECK(double(file->get_value_at_path("missing.thing", Variant(7))) == 7);
	CHECK(file->get_value_at_path("a.list.9").get_type() == Variant::NIL);

	CHECK(file->set_value_at_path("a.new.deep", Variant(1)));
	CHECK(double(file->get_value_at_path("a.new.deep")) == 1);
	CHECK(file->set_value_at_path("a.list.0", Variant("changed")));
	CHECK(file->get_value_at_path("a.list.0") == Variant("changed"));
	CHECK(file->set_value_at_path("a.list.2", Variant("appended")));
	CHECK(Array(file->get_value_at_path("a.list")).size() == 3);
	CHECK(!file->set_value_at_path("a.list.9", Variant(1)));
	CHECK(!file->set_value_at_path("t.inside", Variant(1)));

	Ref<JSONFile> empty;
	empty.instantiate();
	CHECK(empty->set_value_at_path("one.two", Variant(3)));
	CHECK(double(empty->get_value_at_path("one.two")) == 3);
}

TEST_CASE("[Modules][JSONFile] files: load, save, jsonc and jsonl") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("json_module_test");
	DirAccess::make_dir_recursive_absolute(dir);

	Ref<JSONFile> file;
	file.instantiate();
	CHECK(file->load_file(dir.path_join("missing.json")) != OK);

	{
		Ref<FileAccess> f = FileAccess::open(dir.path_join("a.jsonc"), FileAccess::WRITE);
		f->store_string("// header\n{\"k\": [1, 2] /* tail */}\n");
	}
	CHECK(file->load_file(dir.path_join("a.jsonc")) == OK);
	CHECK(double(file->get_value_at_path("k.1")) == 2);

	{
		Ref<FileAccess> f = FileAccess::open(dir.path_join("b.json"), FileAccess::WRITE);
		f->store_string("// not allowed in plain json\n{}");
	}
	CHECK(file->load_file(dir.path_join("b.json")) == ERR_PARSE_ERROR);

	REQUIRE(file->parse_text("[{\"id\": 1}, {\"id\": 2}]") == OK);
	CHECK(file->save_file(dir.path_join("c.jsonl")) == OK);
	CHECK(FileAccess::get_file_as_string(dir.path_join("c.jsonl")) == "{\"id\":1}\n{\"id\":2}\n");
	Ref<JSONFile> again;
	again.instantiate();
	CHECK(again->load_file(dir.path_join("c.jsonl")) == OK);
	CHECK(Array(again->get_data()).size() == 2);

	REQUIRE(file->parse_text("{\"b\": 1, \"a\": 2}") == OK);
	CHECK(file->save_file(dir.path_join("d.json"), "  ", true) == OK);
	CHECK(FileAccess::get_file_as_string(dir.path_join("d.json")) == "{\n  \"a\": 2,\n  \"b\": 1\n}");
	CHECK(file->save_file(dir.path_join("no_such_dir/x.json")) != OK);

	DirAccess::remove_file_or_error(dir.path_join("a.jsonc"));
	DirAccess::remove_file_or_error(dir.path_join("b.json"));
	DirAccess::remove_file_or_error(dir.path_join("c.jsonl"));
	DirAccess::remove_file_or_error(dir.path_join("d.json"));
}

TEST_CASE("[Modules][JSONFile] resource loader and saver for .jsonc and .jsonl") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("json_module_test");
	DirAccess::make_dir_recursive_absolute(dir);
	{
		Ref<FileAccess> f = FileAccess::open(dir.path_join("r.jsonc"), FileAccess::WRITE);
		f->store_string("{\"v\": 3} // c");
	}
	ResourceFormatLoaderJSONExtended loader;
	List<String> extensions;
	loader.get_recognized_extensions(&extensions);
	CHECK(extensions.find("jsonc") != nullptr);
	CHECK(extensions.find("jsonl") != nullptr);
	CHECK(loader.get_resource_type("x.jsonc") == "JSON");
	CHECK(loader.get_resource_type("x.json").is_empty());
	CHECK(loader.handles_type("JSON"));

	Error err = FAILED;
	Ref<JSON> json = loader.load(dir.path_join("r.jsonc"), "", &err);
	REQUIRE(err == OK);
	REQUIRE(json.is_valid());
	CHECK(double(Dictionary(json->get_data())["v"]) == 3);

	ResourceFormatSaverJSONExtended saver;
	CHECK(saver.recognize(json));
	CHECK(saver.save(json, dir.path_join("w.jsonl")) == OK);
	CHECK(FileAccess::get_file_as_string(dir.path_join("w.jsonl")) == "{\"v\":3}\n");

	Ref<FileAccess> bad = FileAccess::open(dir.path_join("bad.jsonl"), FileAccess::WRITE);
	bad->store_string("{\n");
	bad.unref();
	ERR_PRINT_OFF;
	Ref<JSON> broken = loader.load(dir.path_join("bad.jsonl"), "", &err);
	ERR_PRINT_ON;
	CHECK(err == ERR_PARSE_ERROR);
	CHECK(broken.is_null());

	DirAccess::remove_file_or_error(dir.path_join("r.jsonc"));
	DirAccess::remove_file_or_error(dir.path_join("w.jsonl"));
	DirAccess::remove_file_or_error(dir.path_join("bad.jsonl"));
}

} //namespace TestJSONModule

TEST_CASE("[Modules][JSONFile] bad and extreme input") {
	Ref<JSONFile> file;
	file.instantiate();

	// very deep nesting must fail cleanly, not overflow the stack
	String deep;
	for (int i = 0; i < 100000; i++) {
		deep += "[";
	}
	CHECK(file->parse_text(deep) == ERR_PARSE_ERROR);

	// unterminated strings, comments and stray bytes
	CHECK(file->parse_text("{\"a\": \"open") == ERR_PARSE_ERROR);
	CHECK(file->parse_text("{\"a\": 1 /* never closed", true) == ERR_PARSE_ERROR);
	CHECK(file->parse_text("") == ERR_PARSE_ERROR);
	CHECK(file->parse_text("{\"a\": 1}}") == ERR_PARSE_ERROR);
	CHECK(file->parse_text("nul") == ERR_PARSE_ERROR);

	// comment markers inside strings are data, not comments
	REQUIRE(file->parse_text("{\"url\": \"http://x/*y*/\"} // c", true) == OK);
	CHECK(String(file->get_value_at_path("url")) == "http://x/*y*/");

	// a failed parse keeps the data of the last good parse
	REQUIRE(file->parse_text("[1]") == OK);
	CHECK(file->parse_text("[") == ERR_PARSE_ERROR);
	CHECK(Array(file->get_data()).size() == 1);

	// writing very deep data stops instead of overflowing
	Array nested;
	for (int i = 0; i < 3000; i++) {
		Array outer;
		outer.push_back(nested);
		nested = outer;
	}
	const String written = JSONFile::write_text(nested, false, "", false);
	CHECK(written.length() > 0);
	CHECK(written.length() < 20000);
}
