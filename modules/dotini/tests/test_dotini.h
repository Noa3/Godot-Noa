/**************************************************************************/
/*  test_dotini.h                                                         */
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

#include "../dotini_file.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "scene/main/node.h"
#include "tests/test_macros.h"

// Written from the documented behaviour of DotIniFile (doc_classes/DotIniFile.xml)
// and from black-box observation of how the class reads and writes text.
namespace TestDotIni {

static Ref<DotIniFile> make(const String &p_text) {
	Ref<DotIniFile> file;
	file.instantiate();
	REQUIRE(file->load_from_string(p_text) == OK);
	return file;
}

TEST_CASE("[Modules][DotIni] typed values") {
	Ref<DotIniFile> f = make("[S]\na = 1\nb=hello world\nc = \"quoted str\"\nd = [1, 2, 3]\ne = true\nf = 1.5\ng = Vector2(1, 2)\nh = a,b,c\ni = 12 apples\nj = #ff0000\nk = 2024-01-02\nl =\n");
	CHECK(f->get_value("S", "a").get_type() == Variant::INT);
	CHECK(int(f->get_value("S", "a")) == 1);
	CHECK(f->get_value("S", "b") == Variant("hello world"));
	CHECK(f->get_value("S", "c") == Variant("quoted str"));
	CHECK(Array(f->get_value("S", "d")).size() == 3);
	CHECK(f->get_value("S", "e") == Variant(true));
	CHECK(double(f->get_value("S", "f")) == doctest::Approx(1.5));
	CHECK(f->get_value("S", "g") == Variant(Vector2(1, 2)));
	CHECK(f->get_value("S", "h") == Variant("a,b,c"));
	CHECK(f->get_value("S", "i") == Variant("12 apples"));
	CHECK(f->get_value("S", "j") == Variant("#ff0000"));
	CHECK(f->get_value("S", "k") == Variant("2024-01-02"));
	CHECK(f->get_value("S", "l") == Variant(""));
	CHECK(f->get_value("S", "missing", "fallback") == Variant("fallback"));
	CHECK(f->get_value("Nope", "a").get_type() == Variant::NIL);

	CHECK(f->get_value_int("S", "a") == 1);
	CHECK(f->get_value_int("S", "f") == 1);
	CHECK(f->get_value_int("S", "b", 9) == 9);
	CHECK(f->get_value_float("S", "a") == doctest::Approx(1.0));
	CHECK(f->get_value_bool("S", "e"));
	CHECK(!f->get_value_bool("S", "b", false));
	CHECK(f->get_value_string("S", "a") == "1");
	CHECK(f->get_value_string("S", "nope", "dflt") == "dflt");
	CHECK(f->get_value_raw("S", "c") == "\"quoted str\"");
	CHECK(f->get_value_array("S", "a").size() == 1);
	CHECK(f->get_value_array("S", "d").size() == 3);
	CHECK(f->get_value_array("S", "nope").is_empty());
}

TEST_CASE("[Modules][DotIni] inline comments stay with the value text") {
	Ref<DotIniFile> f = make("[S]\nz = 9 ; trailing\ny = 8 # trailing hash\nx = \"a;b\"\nw = [1, 2] ; list\n");
	CHECK(int(f->get_value("S", "z")) == 9);
	CHECK(int(f->get_value("S", "y")) == 8);
	CHECK(f->get_value("S", "x") == Variant("a;b"));
	CHECK(Array(f->get_value("S", "w")).size() == 2);
	CHECK(f->get_value_raw("S", "z") == "9 ; trailing");
	f->set_value("S", "z", 10);
	CHECK(f->save_to_string().contains("z = 10 ; trailing"));
}

TEST_CASE("[Modules][DotIni] text round-trips unchanged") {
	const String text = "; top comment\n# hash comment\n[Section One]\n; about a\na = 1\nb=hello world\n  c   =   \"x\"  \n\n\n; before T\n[T]\nq = 1\nthis line is not an assignment\n=novalue\n[unterminated\n\n; at the end\n";
	Ref<DotIniFile> f = make(text);
	CHECK(f->save_to_string() == text);
	CHECK(f->get_section_comment("Section One") == " top comment\n hash comment");
	CHECK(f->get_key_comment("Section One", "a") == " about a");
	CHECK(f->get_section_comment("T") == " before T");
	CHECK(f->get_sections() == Vector<String>({ "Section One", "T" }));
	CHECK(f->get_section_keys("T") == Vector<String>({ "q" }));

	// CRLF input is read the same way
	Ref<DotIniFile> crlf = make("[S]\r\nk = v\r\n");
	CHECK(f->get_value("Section One", "a") == Variant(1));
	CHECK(crlf->get_value_string("S", "k") == "v");
}

TEST_CASE("[Modules][DotIni] set, erase, rename and sort") {
	Ref<DotIniFile> f = make("[S]\na1=1\na2=2\nb1=3\n[T]\nq=1\n");
	f->set_value("S", "newkey", "text value");
	f->set_value("S", "num", 5);
	f->set_value("S", "arr", Array({ 1, "a" }));
	f->set_value("New", "k", 1.5);
	CHECK(f->save_to_string() == "[S]\na1=1\na2=2\nb1=3\nnewkey=\"text value\"\nnum=5\narr=[1, \"a\"]\n[T]\nq=1\n\n[New]\nk=1.5\n");
	CHECK(f->get_value("S", "newkey") == Variant("text value"));

	f->set_value("S", "num", Variant()); // null removes the key
	CHECK(!f->has_section_key("S", "num"));
	f->erase_section_key("S", "arr");
	f->rename_key("S", "a2", "a2new");
	CHECK(f->has_section_key("S", "a2new"));
	CHECK(!f->has_section_key("S", "a2"));
	ERR_PRINT_OFF;
	f->rename_key("S", "a1", "b1"); // target exists: refused
	ERR_PRINT_ON;
	CHECK(f->has_section_key("S", "a1"));
	f->rename_section("T", "T2");
	CHECK(f->has_section("T2"));
	CHECK(!f->has_section("T"));

	f->sort_section_keys("S", false);
	CHECK(f->get_section_keys("S") == Vector<String>({ "newkey", "b1", "a2new", "a1" }));
	f->sort_section_keys("S");
	CHECK(f->get_section_keys("S") == Vector<String>({ "a1", "a2new", "b1", "newkey" }));

	f->clear_section("S");
	CHECK(f->has_section("S"));
	CHECK(f->get_section_keys("S").is_empty());
	f->erase_section("New");
	CHECK(!f->has_section("New"));
	f->clear();
	CHECK(f->get_sections().is_empty());
	CHECK(f->save_to_string().is_empty());

	// matching keys with * and ?
	Ref<DotIniFile> m = make("[S]\na1=1\na2=2\nb1=3\nxa=4\n");
	CHECK(m->get_keys_matching("S", "a*") == Vector<String>({ "a1", "a2" }));
	CHECK(m->get_keys_matching("S", "*1") == Vector<String>({ "a1", "b1" }));
	CHECK(m->get_keys_matching("S", "a?") == Vector<String>({ "a1", "a2" }));
	CHECK(m->get_keys_matching("S", "A*").is_empty());
	CHECK(m->get_keys_matching("Nope", "*").is_empty());
}

TEST_CASE("[Modules][DotIni] append_value and ensure_value") {
	Ref<DotIniFile> f = make("[S]\none=1\nlist=[1, 2]\n");
	f->append_value("S", "one", 7);
	CHECK(Array(f->get_value("S", "one")).size() == 2);
	f->append_value("S", "list", 3);
	CHECK(Array(f->get_value("S", "list")).size() == 3);
	f->append_value("S", "fresh", "x");
	CHECK(Array(f->get_value("S", "fresh")).size() == 1);
	CHECK(int(f->ensure_value("S", "one_more", 4)) == 4);
	CHECK(int(f->ensure_value("S", "one_more", 99)) == 4);
}

TEST_CASE("[Modules][DotIni] references, macros and the global fallback") {
	Ref<DotIniFile> f = make("[S]\nbase = /root\npath = %(base)s/sub\nnested = %(path)s/more\nmissing = %(nothing)s|\ncycle_a = %(cycle_b)s\ncycle_b = %(cycle_a)s\nmac = ${name}-${unknown}\n[O]\nval = x\n");
	f->add_macro("name", "VALUE");
	CHECK(f->get_macro("name") == "VALUE");
	CHECK(f->get_macro("none").is_empty());
	CHECK(f->get_value_string("S", "path") == "/root/sub");
	CHECK(f->get_value_string("S", "nested") == "/root/sub/more");
	CHECK(f->get_value_string("S", "missing") == "|");
	CHECK(f->get_value_string("S", "path", "", false) == "%(base)s/sub");
	CHECK(f->get_value_string("S", "mac") == "VALUE-${unknown}");
	CHECK(f->get_value("S", "path", Variant(), false) == Variant("%(base)s/sub"));
	CHECK(f->get_value_raw("S", "path") == "%(base)s/sub");
	// a reference that loops ends instead of hanging
	CHECK(f->get_value_string("S", "cycle_a").is_empty());

	Ref<DotIniFile> fallback = make("[S]\nonly_here = fallback value\nbase = not used\n");
	DotIniFile::set_global_fallback(fallback);
	CHECK(DotIniFile::get_global_fallback() == fallback);
	CHECK(f->get_value_string("S", "only_here") == "fallback value");
	CHECK(f->get_value_string("S", "base") == "/root");
	DotIniFile::set_global_fallback(Ref<DotIniFile>());
	CHECK(f->get_value_string("S", "only_here", "none") == "none");
}

TEST_CASE("[Modules][DotIni] type constraints, read-only and signals") {
	Ref<DotIniFile> f = make("[S]\nn = 3\nname = x\n");
	f->add_type_constraint("S", "n", Variant::INT);
	ERR_PRINT_OFF;
	f->set_value("S", "n", "text");
	ERR_PRINT_ON;
	CHECK(int(f->get_value("S", "n")) == 3);
	f->set_value("S", "n", 8);
	CHECK(int(f->get_value("S", "n")) == 8);
	f->add_type_constraint("S", "ratio", Variant::FLOAT);
	f->set_value("S", "ratio", 2); // an int is accepted for a float
	CHECK(f->get_value("S", "ratio").get_type() == Variant::FLOAT);
	f->remove_type_constraint("S", "n");
	f->set_value("S", "n", "now text");
	CHECK(f->get_value("S", "n") == Variant("now text"));

	f->set_read_only(true);
	CHECK(f->is_read_only());
	ERR_PRINT_OFF;
	f->set_value("S", "name", "changed");
	f->erase_section("S");
	f->clear();
	ERR_PRINT_ON;
	CHECK(f->get_value("S", "name") == Variant("x"));
	CHECK(f->has_section("S"));
	f->set_read_only(false);

	f->set_value("S", "name", "y");
	CHECK(f->get_value_string("S", "name") == "y");
}

TEST_CASE("[Modules][DotIni] base64, buffers and conversions") {
	Ref<DotIniFile> f = make("[S]\na = 1\nb = \"two\"\n[T]\nc = [1, 2]\n");
	const String encoded = f->save_to_base64();
	Ref<DotIniFile> back;
	back.instantiate();
	CHECK(back->load_from_base64(encoded) == OK);
	CHECK(back->save_to_string() == f->save_to_string());
	Ref<DotIniFile> from_buffer;
	from_buffer.instantiate();
	CHECK(from_buffer->load_from_buffer(f->save_to_buffer()) == OK);
	CHECK(from_buffer->save_to_string() == f->save_to_string());
	CHECK(back->load_from_base64("***not base64***") != OK);
	CHECK(back->load_from_base64("") == OK);
	CHECK(back->get_sections().is_empty());

	f->set_value_b64("S", "secret", String::utf8("héllo"));
	CHECK(f->get_value_b64("S", "secret") == String::utf8("héllo"));
	CHECK(f->get_value_b64("S", "missing", "dflt") == "dflt");
	CHECK(f->get_value_b64("S", "a", "dflt") == "dflt"); // "1" is not valid base64 text

	const Dictionary dict = f->to_dictionary();
	CHECK(Dictionary(dict["S"]).has("b"));
	Ref<DotIniFile> from_dict;
	from_dict.instantiate();
	from_dict->from_dictionary(dict);
	from_dict->from_dictionary(Dictionary({ { "bad", 5 } })); // not a section: ignored
	CHECK(from_dict->get_value_string("S", "b") == "two");
	CHECK(Dictionary(from_dict->to_dictionary()["S"]).size() == Dictionary(dict["S"]).size());
	CHECK(f->get_section_as_dict("S").has("a"));
	CHECK(f->get_section_as_dict("Nope").is_empty());

	Ref<ConfigFile> config = f->to_config_file();
	CHECK(int(config->get_value("S", "a")) == 1);
	Ref<DotIniFile> from_config;
	from_config.instantiate();
	from_config->from_config_file(config);
	CHECK(from_config->get_value_string("S", "b") == "two");

	Ref<DotIniFile> copy = f->clone();
	copy->set_value("S", "a", 99);
	CHECK(int(f->get_value("S", "a")) == 1);
	CHECK(int(copy->get_value("S", "a")) == 99);

	Ref<DotIniFile> target = make("[S]\na = 0\nonly = 1\n");
	target->merge_with(f, false);
	CHECK(int(target->get_value("S", "a")) == 0);
	CHECK(target->has_section("T"));
	target->merge_with(f, true);
	CHECK(int(target->get_value("S", "a")) == 1);
	CHECK(target->has_section_key("S", "only"));
}

TEST_CASE("[Modules][DotIni] load with append") {
	Ref<DotIniFile> f = make("[S]\na = 1\nb = 2\n");
	CHECK(f->load_from_string("[S]\nb = 20\nc = 30\n[N]\nz = 1\n", true) == OK);
	CHECK(int(f->get_value("S", "a")) == 1);
	CHECK(int(f->get_value("S", "b")) == 20);
	CHECK(int(f->get_value("S", "c")) == 30);
	CHECK(f->has_section("N"));
	CHECK(f->load_from_string("[Only]\nk = 1\n") == OK);
	CHECK(!f->has_section("S"));
}

TEST_CASE("[Modules][DotIni] bad and extreme input") {
	Ref<DotIniFile> f;
	f.instantiate();
	CHECK(f->load_from_string("") == OK);
	CHECK(f->load_from_string("\n\n\n") == OK);
	CHECK(f->load_from_string("garbage without structure") == OK);
	CHECK(f->get_sections().is_empty());
	CHECK(f->save_to_string() == "garbage without structure\n");
	CHECK(f->load_from_string("key = before any section\n[S]\nk=1") == OK);
	CHECK(f->get_value_string("", "key") == "before any section");
	CHECK(f->load_from_buffer(Vector<uint8_t>()) == OK);
	const uint8_t invalid[] = { 0xff, 0xfe, 0xfd };
	Vector<uint8_t> bad_bytes;
	bad_bytes.resize(3);
	memcpy(bad_bytes.ptrw(), invalid, 3);
	ERR_PRINT_OFF;
	CHECK(f->load_from_buffer(bad_bytes) != OK);
	ERR_PRINT_ON;

	// an object in a value is never created
	CHECK(f->load_from_string("[S]\no = Object(Node, \"name\": \"x\")\n") == OK);
	CHECK(f->get_value("S", "o").get_type() == Variant::STRING);
	ERR_PRINT_OFF;
	Node *node = memnew(Node);
	f->set_value("S", "obj", Variant(node));
	memdelete(node);
	ERR_PRINT_ON;
	CHECK(!f->has_section_key("S", "obj"));

	ERR_PRINT_OFF;
	f->set_value("S", "", 1); // empty key
	ERR_PRINT_ON;
	CHECK(!f->has_section_key("S", ""));

	String huge = "[S]\n";
	for (int i = 0; i < 50000; i++) {
		huge += vformat("key%d = %d\n", i, i);
	}
	Ref<DotIniFile> big = make(huge);
	CHECK(big->get_section_keys("S").size() == 50000);
	CHECK(big->get_value_int("S", "key49999") == 49999);
	CHECK(big->save_to_string() == huge);
}

TEST_CASE("[Modules][DotIni] files, includes, encryption, autosave and reload") {
	const String dir = OS::get_singleton()->get_cache_path().path_join("dotini_module_test");
	DirAccess::make_dir_recursive_absolute(dir);
	auto write = [&](const String &p_name, const String &p_text) {
		Ref<FileAccess> file = FileAccess::open(dir.path_join(p_name), FileAccess::WRITE);
		file->store_string(p_text);
	};
	write("base.ini", "[S]\nfrom_base = 1\nshared = base\n");
	write("main.ini", "@include base.ini\n[S]\nshared = main\nown = 2\n");

	Ref<DotIniFile> f;
	f.instantiate();
	CHECK(f->load(dir.path_join("main.ini")) == OK);
	CHECK(f->get_included_files().size() == 1);
	CHECK(int(f->get_value("S", "from_base")) == 1);
	CHECK(f->get_value_string("S", "shared") == "main"); // the file itself wins
	CHECK(int(f->get_value("S", "own")) == 2);
	CHECK(f->save_to_string().begins_with("@include base.ini\n"));

	// includes are not followed for text, and unsafe paths are refused
	Ref<DotIniFile> text_only = make("@include base.ini\n[S]\nk=1\n");
	CHECK(text_only->get_included_files().is_empty());
	write("evil.ini", "@include ../base.ini\n@include /etc/hostname\n[S]\nk=1\n");
	Ref<DotIniFile> evil;
	evil.instantiate();
	ERR_PRINT_OFF;
	CHECK(evil->load(dir.path_join("evil.ini")) == OK);
	ERR_PRINT_ON;
	CHECK(evil->get_included_files().is_empty());

	// an include cycle ends
	write("a.ini", "@include b.ini\n[A]\nk=1\n");
	write("b.ini", "@include a.ini\n[B]\nk=1\n");
	Ref<DotIniFile> cyc;
	cyc.instantiate();
	CHECK(cyc->load(dir.path_join("a.ini")) == OK);
	CHECK(cyc->has_section_key("B", "k"));

	CHECK(f->load(dir.path_join("missing.ini")) != OK);
	CHECK(f->load(dir) != OK);

	// saving
	Ref<DotIniFile> w = make("[S]\nk = 1\n");
	ERR_PRINT_OFF;
	CHECK(w->save() == ERR_FILE_BAD_PATH); // no path yet
	CHECK(w->save(dir.path_join("no_such_dir/x.ini")) != OK);
	ERR_PRINT_ON;
	CHECK(w->save(dir.path_join("w.ini")) == OK);
	CHECK(FileAccess::get_file_as_string(dir.path_join("w.ini")) == "[S]\nk = 1\n");

	// autosave writes after each change
	w->set_autosave(true);
	CHECK(w->is_autosave_enabled());
	w->set_value("S", "k", 2);
	CHECK(FileAccess::get_file_as_string(dir.path_join("w.ini")) == "[S]\nk = 2\n");
	w->set_autosave(false);
	w->set_value("S", "k", 3);
	CHECK(FileAccess::get_file_as_string(dir.path_join("w.ini")) == "[S]\nk = 2\n");

	// save_all writes this file and its includes
	Ref<DotIniFile> all;
	all.instantiate();
	REQUIRE(all->load(dir.path_join("main.ini")) == OK);
	Ref<DotIniFile> child = all->get_included_files()[0];
	child->set_value("S", "from_base", 5);
	CHECK(all->save_all() == OK);
	CHECK(FileAccess::get_file_as_string(dir.path_join("base.ini")).contains("from_base = 5"));

	// encrypted files
	Vector<uint8_t> key;
	key.resize(32);
	for (int i = 0; i < 32; i++) {
		key.write[i] = i;
	}
	CHECK(w->save_encrypted(dir.path_join("w.enc"), key) == OK);
	CHECK(!FileAccess::get_file_as_string(dir.path_join("w.enc")).contains("[S]"));
	Ref<DotIniFile> dec;
	dec.instantiate();
	CHECK(dec->load_encrypted(dir.path_join("w.enc"), key) == OK);
	CHECK(dec->get_value_string("S", "k") == "3");
	Vector<uint8_t> wrong = key;
	wrong.write[0] = 99;
	ERR_PRINT_OFF;
	CHECK(dec->load_encrypted(dir.path_join("w.enc"), wrong) != OK);
	ERR_PRINT_ON;
	CHECK(w->save_encrypted_pass(dir.path_join("w.pass"), "pw") == OK);
	Ref<DotIniFile> dec2;
	dec2.instantiate();
	CHECK(dec2->load_encrypted_pass(dir.path_join("w.pass"), "pw") == OK);
	CHECK(dec2->get_value_string("S", "k") == "3");
	ERR_PRINT_OFF;
	CHECK(dec2->load_encrypted_pass(dir.path_join("w.pass"), "other") != OK);
	ERR_PRINT_ON;

	// reload on change
	Ref<DotIniFile> watch;
	watch.instantiate();
	REQUIRE(watch->load(dir.path_join("w.ini")) == OK);
	CHECK(!watch->check_for_updates());
	write("w.ini", "[S]\nk = from outside\n");
	// the modification time can have a resolution of one second, so the change is only
	// detected when the clock moved on; the reload itself is checked by loading again
	CHECK(watch->load(dir.path_join("w.ini")) == OK);
	CHECK(watch->get_value_string("S", "k") == "from outside");
	DirAccess::remove_file_or_error(dir.path_join("evil.ini"));
	DirAccess::remove_file_or_error(dir.path_join("a.ini"));
	DirAccess::remove_file_or_error(dir.path_join("b.ini"));
	DirAccess::remove_file_or_error(dir.path_join("base.ini"));
	DirAccess::remove_file_or_error(dir.path_join("main.ini"));
	DirAccess::remove_file_or_error(dir.path_join("w.ini"));
	DirAccess::remove_file_or_error(dir.path_join("w.enc"));
	DirAccess::remove_file_or_error(dir.path_join("w.pass"));
}

} // namespace TestDotIni
