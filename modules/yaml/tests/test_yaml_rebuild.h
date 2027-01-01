/**************************************************************************/
/*  test_yaml_rebuild.h                                                   */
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

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/math/vector4.h"
#include "core/math/vector4i.h"
#include "core/string/node_path.h"
#include "core/variant/typed_array.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

#include "modules/yaml/resource_importer_yaml.h"
#include "modules/yaml/yaml.h"
#include "modules/yaml/yaml_emitter.h"
#include "modules/yaml/yaml_parser.h"
#include "modules/yaml/yaml_resource.h"
#include "modules/yaml/yaml_scalar.h"

namespace TestYAMLRebuild {

// ---- helpers ----

static Dictionary profile() {
	Dictionary d;
	d["merge_keys"] = true;
	d["godot_tags"] = true;
	d["allow_duplicate_keys"] = false;
	return d;
}

static Dictionary opt(const String &p_key, const Variant &p_value) {
	Dictionary d;
	d[p_key] = p_value;
	return d;
}

static Ref<YAMLParseResult> detailed(const String &p_text, const Dictionary &p_options = Dictionary()) {
	return YAML::parse_detailed(p_text, p_options);
}

// The first document, with a failure if the text doesn't parse.
static Variant parsed(const String &p_text, const Dictionary &p_options = Dictionary()) {
	Ref<YAMLParseResult> r = detailed(p_text, p_options);
	INFO(p_text, "\n", r->get_error_string());
	REQUIRE(r->is_ok());
	return r->get_data();
}

static Array parsed_all(const String &p_text, const Dictionary &p_options = Dictionary()) {
	Ref<YAMLParseResult> r = detailed(p_text, p_options);
	INFO(p_text, "\n", r->get_error_string());
	REQUIRE(r->is_ok());
	return r->get_documents();
}

// Same types, same values and the same key order.
static bool same(const Variant &p_a, const Variant &p_b) {
	if (p_a.get_type() != p_b.get_type()) {
		return false;
	}
	if (p_a.get_type() == Variant::DICTIONARY) {
		const Dictionary a = p_a;
		const Dictionary b = p_b;
		if (a.size() != b.size()) {
			return false;
		}
		const Array ka = a.keys();
		const Array kb = b.keys();
		for (int i = 0; i < ka.size(); i++) {
			if (!same(ka[i], kb[i]) || !same(a[ka[i]], b[kb[i]])) {
				return false;
			}
		}
		return true;
	}
	if (p_a.get_type() == Variant::ARRAY) {
		const Array a = p_a;
		const Array b = p_b;
		if (a.size() != b.size()) {
			return false;
		}
		for (int i = 0; i < a.size(); i++) {
			if (!same(a[i], b[i])) {
				return false;
			}
		}
		return true;
	}
	if (p_a.get_type() == Variant::FLOAT) {
		const double a = p_a;
		const double b = p_b;
		return (Math::is_nan(a) && Math::is_nan(b)) || (a == b && Math::is_zero_approx(a) == Math::is_zero_approx(b) && std::signbit(a) == std::signbit(b));
	}
	return p_a == p_b;
}

template <typename... Args>
static String lines(Args... p_args) {
	String s;
	for (const char *line : { static_cast<const char *>(p_args)... }) {
		s += String(line) + "\n";
	}
	return s;
}

// A small deterministic random number generator, so a failure can be repeated.
struct Rng {
	uint64_t state;
	explicit Rng(uint64_t p_seed) :
			state(p_seed * 0x9E3779B97F4A7C15ULL + 1) {}
	uint32_t next() {
		state ^= state << 13;
		state ^= state >> 7;
		state ^= state << 17;
		return (uint32_t)(state >> 11);
	}
	int range(int p_n) { return (int)(next() % (uint32_t)p_n); }
	bool chance(int p_percent) { return range(100) < p_percent; }
};

// ---- plain values ----

TEST_CASE("[YAML][Rebuild] Core schema scalars") {
	Dictionary d = parsed(lines("n1: ~", "n2: null", "n3: Null", "n4: NULL", "n5:", "b1: true", "b2: True", "b3: TRUE", "b4: false", "b5: False") + lines("i1: 42", "i2: -17", "i3: +5", "i4: 017", "i5: 0o17", "i6: 0x1F", "i7: 0", "f1: 3.14", "f2: .5", "f3: 1.", "f4: 1e3", "f5: -2.5E-2", "f6: .inf", "f7: -.inf", "f8: .NaN"));
	for (const char *k : { "n1", "n2", "n3", "n4", "n5" }) {
		CHECK_MESSAGE(d[k].get_type() == Variant::NIL, k);
	}
	for (const char *k : { "b1", "b2", "b3" }) {
		CHECK_MESSAGE(d[k] == Variant(true), k);
	}
	for (const char *k : { "b4", "b5" }) {
		CHECK_MESSAGE(d[k] == Variant(false), k);
	}
	CHECK(same(d["i1"], 42));
	CHECK(same(d["i2"], -17));
	CHECK(same(d["i3"], 5));
	CHECK(same(d["i4"], 17));
	CHECK(same(d["i5"], 15));
	CHECK(same(d["i6"], 31));
	CHECK(same(d["i7"], 0));
	CHECK(same(d["f1"], 3.14));
	CHECK(same(d["f2"], 0.5));
	CHECK(same(d["f3"], 1.0));
	CHECK(same(d["f4"], 1000.0));
	CHECK(same(d["f5"], -0.025));
	CHECK(double(d["f6"]) == Math::INF);
	CHECK(double(d["f7"]) == -Math::INF);
	CHECK(Math::is_nan(double(d["f8"])));
}

TEST_CASE("[YAML][Rebuild] Words that other YAML versions treat as other types stay text") {
	Dictionary d = parsed(lines("a: yes", "b: No", "c: on", "d: OFF", "e: y", "f: 2026-12-19", "g: 1_000", "h: 0b101", "i: 1:30", "j: 0x", "k: --1", "l: +", "n: 1.2.3", "o: .", "p: 1e", "q: 0o9"));
	for (const Variant &key : d.keys()) {
		CHECK_MESSAGE(d[key].get_type() == Variant::STRING, String(key));
	}
	CHECK(d["a"] == Variant("yes"));
	CHECK(d["i"] == Variant("1:30"));
	CHECK(d["q"] == Variant("0o9"));
}

TEST_CASE("[YAML][Rebuild] Quoted and block scalars are always text") {
	Dictionary d = parsed(lines("a: \"42\"", "b: '3.5'", "c: \"true\"", "d: 'null'", "e: \"\"", "f: ''", "g: !!str 5", "h: |", "  7", "i: >", "  null"));
	for (const Variant &key : d.keys()) {
		CHECK_MESSAGE(d[key].get_type() == Variant::STRING, String(key));
	}
	CHECK(d["a"] == Variant("42"));
	CHECK(d["g"] == Variant("5"));
	CHECK(d["h"] == Variant("7\n"));
	CHECK(d["i"] == Variant("null\n"));
}

TEST_CASE("[YAML][Rebuild] Integers outside 64 bits are an error, the limits are fine") {
	Dictionary d = parsed("a: 9223372036854775807\nb: -9223372036854775808\nc: 0x7FFFFFFFFFFFFFFF\n");
	CHECK(int64_t(d["a"]) == INT64_MAX);
	CHECK(int64_t(d["b"]) == INT64_MIN);
	CHECK(int64_t(d["c"]) == INT64_MAX);
	for (const char *text : { "a: 9223372036854775808\n", "a: -9223372036854775809\n", "a: 0xFFFFFFFFFFFFFFFF\n", "a: 123456789012345678901234567890\n", "a: !!int 99999999999999999999\n" }) {
		Ref<YAMLParseResult> r = detailed(text);
		CHECK_MESSAGE(!r->is_ok(), text);
		CHECK(r->get_error_line() == 1);
	}
	// Floats may be big.
	CHECK(double(parsed("1e300")) == 1e300);
	CHECK(double(parsed("12345678901234567890.0")) > 1e19);
}

TEST_CASE("[YAML][Rebuild] Plain multi-line scalars fold") {
	CHECK(parsed("a: one\n  two\n   three\n") == Variant(Dictionary{ { "a", "one two three" } }));
	CHECK(parsed("a: one\n\n  two\n\n\n  three\n") == Variant(Dictionary{ { "a", "one\ntwo\n\nthree" } }));
	CHECK(parsed("- one\n  two\n- three\n") == Variant(Array{ "one two", "three" }));
	CHECK(parsed("a: text # comment\nb: x#y\n") == Variant(Dictionary{ { "a", "text" }, { "b", "x#y" } }));
	CHECK(parsed("a: http://example.com:80/x\n") == Variant(Dictionary{ { "a", "http://example.com:80/x" } }));
	CHECK(parsed("a: 'it''s'\nb: \"say \\\"hi\\\"\"\n") == Variant(Dictionary{ { "a", "it's" }, { "b", "say \"hi\"" } }));
}

TEST_CASE("[YAML][Rebuild] Quoted scalars across lines and escapes") {
	CHECK(parsed("a: \"one\n  two\n\n  three\"\n") == Variant(Dictionary{ { "a", "one two\nthree" } }));
	CHECK(parsed("a: 'one\n  two'\n") == Variant(Dictionary{ { "a", "one two" } }));
	CHECK(parsed("a: \"keep \\\n   joined\"\n") == Variant(Dictionary{ { "a", "keep joined" } }));
	CHECK(parsed("a: \"tab\\tnl\\nq\\\"bs\\\\ sl\\/ nb\\_ e\\e\"\n") == Variant(Dictionary{ { "a", String::utf8("tab\tnl\nq\"bs\\ sl/ nb\u00a0 e\x1b") } }));
	CHECK(parsed("a: \"\\x41\\u00e9\\U0001F600\"\n") == Variant(Dictionary{ { "a", String::utf8("A\u00e9\U0001F600") } }));
	CHECK(parsed("a: \"\\N\\L\\P\"\n") == Variant(Dictionary{ { "a", String::utf8("\u0085\u2028\u2029") } }));
	// An escaped space and a trailing space before a line break.
	CHECK(parsed("a: \"x\\ \n  y\"\n") == Variant(Dictionary{ { "a", "x  y" } }));
	for (const char *bad : { "a: \"\\q\"\n", "a: \"\\x4\"\n", "a: \"\\u12\"\n", "a: \"\\U00110000\"\n", "a: \"\\ud800\"\n", "a: \"\\0\"\n", "a: \"\\x00\"\n" }) {
		Ref<YAMLParseResult> r = detailed(bad);
		CHECK_MESSAGE(!r->is_ok(), bad);
	}
}

// ---- block scalars ----

TEST_CASE("[YAML][Rebuild] Block scalars: literal, folded, chomping and indentation indicators") {
	CHECK(parsed("a: |\n  x\n  y\n") == Variant(Dictionary{ { "a", "x\ny\n" } }));
	CHECK(parsed("a: |-\n  x\n  y\n") == Variant(Dictionary{ { "a", "x\ny" } }));
	CHECK(parsed("a: |+\n  x\n\n\nb: 1\n") == Variant(Dictionary{ { "a", "x\n\n\n" }, { "b", 1 } }));
	CHECK(parsed("a: |\n  x\n\n\nb: 1\n") == Variant(Dictionary{ { "a", "x\n" }, { "b", 1 } }));
	CHECK(parsed("a: >\n  one\n  two\n\n  three\n") == Variant(Dictionary{ { "a", "one two\nthree\n" } }));
	CHECK(parsed("a: >-\n  one\n  two\n") == Variant(Dictionary{ { "a", "one two" } }));
	CHECK(parsed("a: >+\n  one\n\n") == Variant(Dictionary{ { "a", "one\n\n" } }));
	CHECK(parsed("a: >\n  one\n    indented\n  two\n") == Variant(Dictionary{ { "a", "one\n  indented\ntwo\n" } }));
	CHECK(parsed("a: |2\n    two spaces kept\n") == Variant(Dictionary{ { "a", "  two spaces kept\n" } }));
	CHECK(parsed("a: |2-\n    x\n") == Variant(Dictionary{ { "a", "  x" } }));
	CHECK(parsed("a: |-2\n    x\n") == Variant(Dictionary{ { "a", "  x" } }));
	CHECK(parsed("a: |  # comment\n  x\n") == Variant(Dictionary{ { "a", "x\n" } }));
	CHECK(parsed("a: |\n  x\n# less indented comment\nb: 1\n") == Variant(Dictionary{ { "a", "x\n" }, { "b", 1 } }));
	CHECK(parsed("a: |\n\n  after blank\n") == Variant(Dictionary{ { "a", "\nafter blank\n" } }));
	CHECK(parsed("- |\n  a\n- >\n  b\n- |\n  c\n") == Variant(Array{ "a\n", "b\n", "c\n" }));
	CHECK(parsed("a: |\n  x: not a key\n  - not a list\n  # not a comment\n") == Variant(Dictionary{ { "a", "x: not a key\n- not a list\n# not a comment\n" } }));
	CHECK(parsed("--- |\n  top level\n") == Variant("top level\n"));
	CHECK(parsed("a: |\n") == Variant(Dictionary{ { "a", "" } }));
	CHECK(parsed("a: |+\n") == Variant(Dictionary{ { "a", "" } }));
	CHECK(parsed("a: |\n  x\n...\n") == Variant(Dictionary{ { "a", "x\n" } }));
	// CRLF files read like LF files.
	CHECK(parsed("a: |\r\n  x\r\n  y\r\nb: 2\r\n") == Variant(Dictionary{ { "a", "x\ny\n" }, { "b", 2 } }));
	for (const char *bad : { "a: |\n   lead\n  less\n", "a: |0\n x\n", "a: |++\n x\n", "a: | x\n  y\n", "a: |12\n x\n" }) {
		Ref<YAMLParseResult> r = detailed(bad);
		CHECK_MESSAGE(!r->is_ok(), bad);
	}
}

// ---- collections ----

TEST_CASE("[YAML][Rebuild] Block mappings and sequences") {
	const String text = lines("name: Emberkit", "moves:", "  - ember", "  - scratch", "stats:", "  hp: 39", "  atk: 52", "list_in_list:", "  -", "    - a", "    - b", "  - - c", "    - d", "empty_list: []", "empty_map: {}", "nothing:");
	Dictionary d = parsed(text);
	CHECK(Variant(d.keys()) == Variant(Array{ "name", "moves", "stats", "list_in_list", "empty_list", "empty_map", "nothing" }));
	CHECK(d["moves"] == Variant(Array{ "ember", "scratch" }));
	CHECK(d["list_in_list"] == Variant(Array{ Array{ "a", "b" }, Array{ "c", "d" } }));
	CHECK(Array(d["empty_list"]).is_empty());
	CHECK(Dictionary(d["empty_map"]).is_empty());
	CHECK(d["nothing"].get_type() == Variant::NIL);

	// A list may sit at the indentation of its key.
	CHECK(parsed("a:\n- x\n- y\nb: 1\n") == Variant(Dictionary{ { "a", Array{ "x", "y" } }, { "b", 1 } }));
	// Mappings in lists.
	CHECK(parsed("- a: 1\n  b: 2\n- c: 3\n") == Variant(Array{ Dictionary{ { "a", 1 }, { "b", 2 } }, Dictionary{ { "c", 3 } } }));
	CHECK(parsed("-\n  a: 1\n-\n  - x\n") == Variant(Array{ Dictionary{ { "a", 1 } }, Array{ "x" } }));
	// Null items.
	CHECK(parsed("- \n- ~\n-\n") == Variant(Array{ Variant(), Variant(), Variant() }));
	// Keys that are not text keep their type.
	Dictionary keys = parsed("1: a\ntrue: b\n~: c\n1.5: d\n\"1\": e\n");
	CHECK(keys.has(1));
	CHECK(keys.has(true));
	CHECK(keys.has(Variant()));
	CHECK(keys.has(1.5));
	CHECK(keys.has("1"));
	// Colon without a space belongs to the text.
	CHECK(parsed("a:b: c\n") == Variant(Dictionary{ { "a:b", "c" } }));
	CHECK(parsed("a: b:c\n") == Variant(Dictionary{ { "a", "b:c" } }));
}

TEST_CASE("[YAML][Rebuild] Explicit keys and complex keys") {
	Dictionary d = parsed("? a\n: 1\n? - x\n  - y\n: 2\n? |\n  block key\n: 3\n? only a key\n");
	const Array keys = d.keys();
	REQUIRE(keys.size() == 4);
	CHECK(keys[0] == Variant("a"));
	CHECK(keys[1] == Variant(Array{ "x", "y" }));
	CHECK(keys[2] == Variant("block key\n"));
	CHECK(keys[3] == Variant("only a key"));
	CHECK(d[keys[3]].get_type() == Variant::NIL);
	CHECK(d[Variant(Array{ "x", "y" })] == Variant(2));
	// An empty key.
	Dictionary empty = parsed(": x\n");
	CHECK(empty.has(Variant()));
}

TEST_CASE("[YAML][Rebuild] Flow collections") {
	CHECK(parsed("[1, two, 3.5, true, ~, [a, b], {c: d}]") == Variant(Array{ 1, "two", 3.5, true, Variant(), Array{ "a", "b" }, Dictionary{ { "c", "d" } } }));
	CHECK(parsed("{a: 1, b: [x, y], c: {d: e}, f, g: }") == Variant(Dictionary{ { "a", 1 }, { "b", Array{ "x", "y" } }, { "c", Dictionary{ { "d", "e" } } }, { "f", Variant() }, { "g", Variant() } }));
	CHECK(parsed("[a, b, ]") == Variant(Array{ "a", "b" }));
	CHECK(parsed("{a: 1, }") == Variant(Dictionary{ { "a", 1 } }));
	CHECK(parsed("[]") == Variant(Array()));
	CHECK(parsed("{}") == Variant(Dictionary()));
	CHECK(parsed("[\n  a,\n  b # comment\n  , c\n]") == Variant(Array{ "a", "b", "c" }));
	CHECK(parsed("{\n  a: 1,\n  b: 2\n}\n") == Variant(Dictionary{ { "a", 1 }, { "b", 2 } }));
	CHECK(parsed("a: [1, 2]\nb: {x: 1}\n") == Variant(Dictionary{ { "a", Array{ 1, 2 } }, { "b", Dictionary{ { "x", 1 } } } }));
	CHECK(parsed("[ \"a\":b ]") == Variant(Array{ Dictionary{ { "a", "b" } } }));
	CHECK(parsed("{ \"a\":b }") == Variant(Dictionary{ { "a", "b" } }));
	CHECK(parsed("[ a: b, c: d ]") == Variant(Array{ Dictionary{ { "a", "b" } }, Dictionary{ { "c", "d" } } }));
	CHECK(parsed("[ ? a : b ]") == Variant(Array{ Dictionary{ { "a", "b" } } }));
	CHECK(parsed("{ ? a : b, ? c }") == Variant(Dictionary{ { "a", "b" }, { "c", Variant() } }));
	CHECK(parsed("[a b, 'c d', \"e f\"]") == Variant(Array{ "a b", "c d", "e f" }));
	CHECK(parsed("[a,b]") == Variant(Array{ "a", "b" }));
	CHECK(parsed("{a: [1, {b: 2}]}") == Variant(Dictionary{ { "a", Array{ 1, Dictionary{ { "b", 2 } } } } }));
	for (const char *bad : { "[1, , 2]", "[1, 2", "{a: 1", "[1 2]x", "{a: 1}x", "[a]: b: c", "a: [b] c\n", "[,]", "{,}", "a: [\n", "a: [x,\nb]\n" }) {
		Ref<YAMLParseResult> r = detailed(bad);
		CHECK_MESSAGE(!r->is_ok(), bad);
		CHECK(r->get_error_line() >= 1);
	}
}

TEST_CASE("[YAML][Rebuild] Documents and directives") {
	CHECK(parsed_all("").is_empty());
	CHECK(parsed_all("# only a comment\n").is_empty());
	CHECK(parsed_all("---\n") == Array{ Variant() });
	CHECK(parsed_all("--- text\n") == Array{ "text" });
	CHECK(parsed_all("--- !!map\na: 1\n") == Array{ Dictionary{ { "a", 1 } } });
	CHECK(parsed_all("a: 1\n---\nb: 2\n...\n---\n- c\n") == Array{ Dictionary{ { "a", 1 } }, Dictionary{ { "b", 2 } }, Array{ "c" } });
	CHECK(parsed_all("---\n---\na\n") == Array{ Variant(), "a" });
	CHECK(parsed_all("a\n...\nb\n") == Array{ "a", "b" });
	CHECK(parsed_all("%YAML 1.2\n---\na: 1\n") == Array{ Dictionary{ { "a", 1 } } });
	CHECK(parsed_all("%FOO bar baz\n---\na\n") == Array{ "a" });
	CHECK(parsed_all(String::utf8("\xEF\xBB\xBF") + "a: 1\n") == Array{ Dictionary{ { "a", 1 } } });
	CHECK(parsed_all("a: 1\r\nb: 2\r\n") == Array{ Dictionary{ { "a", 1 }, { "b", 2 } } });
	CHECK(parsed_all("a: 1\rb: 2\r") == Array{ Dictionary{ { "a", 1 }, { "b", 2 } } });
	CHECK(parsed_all("a: 1\n--- # comment\nb: 2\n") == Array{ Dictionary{ { "a", 1 } }, Dictionary{ { "b", 2 } } });
	for (const char *bad : { "--- a: b\n", "a: 1\nb\n", "%YAML 1.2\na: 1\n", "%YAML 2.0\n---\na\n", "%TAG !x! tag:a,2000:\n%TAG !x! tag:b,2000:\n---\na\n", "a\nb: c\n", "... x\n" }) {
		Ref<YAMLParseResult> r = detailed(bad);
		CHECK_MESSAGE(!r->is_ok(), bad);
	}
	// A document marker inside text is just text.
	CHECK(parsed("a: ---x\nb: ...y\n") == Variant(Dictionary{ { "a", "---x" }, { "b", "...y" } }));
	// parse() returns the first document; parse_all() all of them.
	CHECK(YAML::parse("a\n---\nb\n") == Variant("a"));
	CHECK(YAML::parse_all("a\n---\nb\n") == Array{ "a", "b" });
}

// ---- anchors, tags, merge keys ----

TEST_CASE("[YAML][Rebuild] Anchors and aliases") {
	Dictionary d = parsed("a: &x {k: 1}\nb: *x\nc: &s text\nd: *s\ne: &l [1, 2]\nf: *l\n");
	CHECK(d["b"] == d["a"]);
	CHECK(d["d"] == Variant("text"));
	CHECK(d["f"] == d["e"]);
	// An alias is a copy: changing it does not change the original.
	Dictionary b = d["b"];
	b["k"] = 99;
	CHECK(int(Dictionary(d["a"])["k"]) == 1);
	// The latest definition wins.
	CHECK(parsed("- &a 1\n- *a\n- &a 2\n- *a\n") == Variant(Array{ 1, 1, 2, 2 }));
	// Anchors on keys, on empty nodes, on collections on their own line.
	CHECK(parsed("&k key: *k\n") == Variant(Dictionary{ { "key", "key" } }));
	CHECK(parsed("a: &e\nb: *e\n") == Variant(Dictionary{ { "a", Variant() }, { "b", Variant() } }));
	CHECK(parsed("a: &m\n  x: 1\nb: *m\n") == Variant(Dictionary{ { "a", Dictionary{ { "x", 1 } } }, { "b", Dictionary{ { "x", 1 } } } }));
	CHECK(parsed("- &s\n  - 1\n- *s\n") == Variant(Array{ Array{ 1 }, Array{ 1 } }));
}

TEST_CASE("[YAML][Rebuild] Alias errors") {
	Ref<YAMLParseResult> r = detailed("a: *missing\n");
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_error_line() == 1);
	CHECK(r->get_error_column() == 4);
	CHECK(r->get_error_message().contains("unknown alias '*missing'"));

	r = detailed("base: &rival_defaults 1\nx: *rival\n");
	CHECK(r->get_error_message().contains("did you mean '*rival_defaults'"));
	r = detailed("base: &abc 1\nx: *abd\n");
	CHECK(r->get_error_message().contains("did you mean '*abc'"));
	r = detailed("base: &abc 1\nx: *completely_other\n");
	CHECK_FALSE(r->get_error_message().contains("did you mean"));

	// The anchor has to come before the alias, and an alias can't point at its own parent.
	CHECK_FALSE(detailed("a: *x\nb: &x 1\n")->is_ok());
	CHECK_FALSE(detailed("a: &x [*x]\n")->is_ok());
	CHECK_FALSE(detailed("a: &x {b: *x}\n")->is_ok());
	// Anchors do not carry over into the next document.
	CHECK_FALSE(detailed("a: &x 1\n---\nb: *x\n")->is_ok());
	// An alias can't have its own anchor or tag.
	CHECK_FALSE(detailed("a: &x 1\nb: !!str *x\n")->is_ok());
	CHECK_FALSE(detailed("a: &x 1\nb: &y *x\n")->is_ok());
}

TEST_CASE("[YAML][Rebuild] Alias expansion limit") {
	// Nine levels of nine: 9^9 values if it were expanded.
	String bomb = "a: &a [\"x\",\"x\",\"x\",\"x\",\"x\",\"x\",\"x\",\"x\",\"x\"]\n";
	const char *names = "abcdefghij";
	for (int i = 1; i < 10; i++) {
		const String prev = String::chr(names[i - 1]);
		bomb += vformat("%s: &%s [*%s,*%s,*%s,*%s,*%s,*%s,*%s,*%s,*%s]\n", String::chr(names[i]), String::chr(names[i]), prev, prev, prev, prev, prev, prev, prev, prev, prev);
	}
	Ref<YAMLParseResult> r = detailed(bomb);
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_error_message().contains("max_alias_expansion"));
	// Raising the limit makes small expansions fine; a limit of 0 forbids every alias that holds values.
	const String small = "a: &a [1, 2, 3]\nb: [*a, *a]\n";
	CHECK(detailed(small)->is_ok());
	CHECK_FALSE(detailed(small, opt("max_alias_expansion", 4))->is_ok());
	CHECK(detailed(small, opt("max_alias_expansion", 100))->is_ok());
	CHECK_FALSE(detailed("a: &a 1\nb: *a\n", opt("max_alias_expansion", 0))->is_ok());
	CHECK(detailed("a: 1\nb: 2\n", opt("max_alias_expansion", 0))->is_ok());
}

TEST_CASE("[YAML][Rebuild] Tags and directives") {
	CHECK(parsed("- !!str 5\n- !!int \"77\"\n- !!float 1\n- !!bool true\n- !!null ~\n- !!str\n- !!null\n") == Variant(Array{ "5", 77, 1.0, true, Variant(), "", Variant() }));
	CHECK(parsed("a: !!timestamp 2026-12-19\n") == Variant(Dictionary{ { "a", "2026-12-19" } }));
	CHECK(parsed("a: !<tag:yaml.org,2002:str> 5\n") == Variant(Dictionary{ { "a", "5" } }));
	CHECK(parsed("%TAG !e! tag:example.com,2000:\n---\na: !e!thing 5\n") == Variant(Dictionary{ { "a", 5 } }));
	CHECK(parsed("%TAG !! tag:yaml.org,2002:\n---\na: !!str 5\n") == Variant(Dictionary{ { "a", "5" } }));
	CHECK(parsed("a: ! 5\nb: ! x\n") == Variant(Dictionary{ { "a", "5" }, { "b", "x" } }));
	CHECK(parsed("a: !!python/object:foo 5\n") == Variant(Dictionary{ { "a", 5 } }));
	// !!binary
	Dictionary b = parsed("a: !!binary aGVsbG8=\nb: !!binary |\n  aGVs\n  bG8=\nc: !!binary \"\"\n");
	CHECK(b["a"] == Variant(String("hello").to_utf8_buffer()));
	CHECK(b["b"] == Variant(String("hello").to_utf8_buffer()));
	CHECK(PackedByteArray(b["c"]).is_empty());
	// !!set, !!omap, !!pairs
	Dictionary c = parsed("s: !!set {a, b}\no: !!omap [{x: 1}, {y: 2}]\np: !!pairs [{a: 1}, {a: 2}]\ne: !!set\nf: !!seq\n");
	CHECK(Variant(Dictionary(c["s"]).keys()) == Variant(Array{ "a", "b" }));
	CHECK(Dictionary(c["s"])["a"].get_type() == Variant::NIL);
	CHECK(Array(c["o"]).size() == 2);
	CHECK(Array(c["p"]).size() == 2);
	CHECK(Dictionary(c["e"]).is_empty());
	CHECK(Array(c["f"]).is_empty());
	CHECK(parsed("a: !!seq [1]\nb: !!map {c: 1}\n") == Variant(Dictionary{ { "a", Array{ 1 } }, { "b", Dictionary{ { "c", 1 } } } }));
	for (const char *bad : { "a: !!int x\n", "a: !!float x\n", "a: !!bool yes\n", "a: !!null x\n", "a: !!binary '!!!'\n", "a: !!omap [x]\n", "a: !!omap [{a: 1, b: 2}]\n", "a: !!omap [{a: 1}, {a: 2}]\n", "a: !!set {a: 1}\n", "a: !!seq 5\n", "a: !!map [1]\n", "a: !!str [1]\n", "a: !e!x 1\n", "a: !<tag\n", "a: !!%zz 1\n", "a: !!x!y 1\n", "a: ![1]\n", "a: !!int [1]\n" }) {
		Ref<YAMLParseResult> r = detailed(bad);
		CHECK_MESSAGE(!r->is_ok(), bad);
		CHECK(r->get_error_line() == 1);
	}
}

TEST_CASE("[YAML][Rebuild] Unknown tags follow the unknown_tags option") {
	CHECK(parsed("a: !thing [1, 2]\n") == Variant(Dictionary{ { "a", Array{ 1, 2 } } }));
	CHECK(parsed("a: !thing 5\n", opt("unknown_tags", "ignore")) == Variant(Dictionary{ { "a", 5 } }));
	Dictionary wrapped = parsed("a: !thing 5\nb: !local {x: 1}\n", opt("unknown_tags", "wrap"));
	CHECK(Dictionary(wrapped["a"])["__tag"] == Variant("!thing"));
	CHECK(Dictionary(wrapped["a"])["value"] == Variant(5));
	CHECK(Dictionary(Dictionary(wrapped["b"])["value"])["x"] == Variant(1));
	Ref<YAMLParseResult> r = detailed("x: 1\na: !thing 5\n", opt("unknown_tags", "error"));
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_error_line() == 2);
	CHECK(r->get_error_column() == 4);
	CHECK(r->get_error_message().contains("!thing"));
	// Tags in the yaml.org namespace that are not known are always read as untagged.
	CHECK(detailed("a: !!python/tuple [1]\n", opt("unknown_tags", "error"))->is_ok());
}

TEST_CASE("[YAML][Rebuild] Godot tags") {
	Dictionary d = parsed(lines("v2: !Vector2 [1.5, 2]", "v2i: !Vector2i [3, 4]", "v3: !Vector3 [1, 2, 3]", "v3i: !Vector3i [1, 2, 3]", "v4: !Vector4 [1, 2, 3, 4]", "v4i: !Vector4i [1, 2, 3, 4]", "r2: !Rect2 [0, 1, 2, 3]", "r2i: !Rect2i [0, 1, 2, 3]") + lines("c1: !Color \"#e8643c\"", "c2: !Color [0.5, 0.25, 1]", "c3: !Color [0.5, 0.25, 1, 0.5]", "c4: !Color red", "c5: !Color \"#f00a\"", "np: !NodePath \"A/B:c\"", "sn: !StringName rival", "flow: {p: !Vector2 [1, 2], q: [!Vector2i [1, 2]]}"), profile());
	CHECK(d["v2"] == Variant(Vector2(1.5, 2)));
	CHECK(d["v2i"] == Variant(Vector2i(3, 4)));
	CHECK(d["v3"] == Variant(Vector3(1, 2, 3)));
	CHECK(d["v3i"] == Variant(Vector3i(1, 2, 3)));
	CHECK(d["v4"] == Variant(Vector4(1, 2, 3, 4)));
	CHECK(d["v4i"] == Variant(Vector4i(1, 2, 3, 4)));
	CHECK(d["r2"] == Variant(Rect2(0, 1, 2, 3)));
	CHECK(d["r2i"] == Variant(Rect2i(0, 1, 2, 3)));
	CHECK(d["c1"] == Variant(Color::html("#e8643c")));
	CHECK(d["c2"] == Variant(Color(0.5, 0.25, 1)));
	CHECK(d["c3"] == Variant(Color(0.5, 0.25, 1, 0.5)));
	CHECK(d["c4"] == Variant(Color::named("red")));
	CHECK(d["c5"] == Variant(Color::html("#f00a")));
	CHECK(d["np"].get_type() == Variant::NODE_PATH);
	CHECK(d["np"] == Variant(NodePath("A/B:c")));
	CHECK(d["sn"].get_type() == Variant::STRING_NAME);
	CHECK(Dictionary(d["flow"])["p"] == Variant(Vector2(1, 2)));

	const char *bad[] = { "a: !Vector2 [1]\n", "a: !Vector2 [1, 2, 3]\n", "a: !Vector2 1\n", "a: !Vector2 [a, b]\n", "a: !Vector2i [1.5, 2]\n", "a: !Vector3 {x: 1}\n", "a: !Rect2 [1, 2, 3]\n", "a: !Color notacolor\n", "a: !Color [1, 2]\n", "a: !Color [1, 2, 3, 4, 5]\n", "a: !Color [1, 2, x]\n", "a: !NodePath [a]\n", "a: !StringName {a: 1}\n", "a: !Res [x]\n" };
	for (const char *text : bad) {
		Ref<YAMLParseResult> r = detailed(text, profile());
		CHECK_MESSAGE(!r->is_ok(), text);
		CHECK_MESSAGE(r->get_error_line() == 1, text);
		CHECK_MESSAGE(r->get_error_column() == 4, text);
	}
	// Without godot_tags the tags are unknown tags.
	CHECK(parsed("a: !Vector2 [1, 2]\n") == Variant(Dictionary{ { "a", Array{ 1, 2 } } }));
	CHECK_FALSE(detailed("a: !Vector2 [1, 2]\n", opt("unknown_tags", "error"))->is_ok());
}

TEST_CASE("[YAML][Rebuild] Merge keys") {
	const String text = lines("base: &b {x: 1, y: 2}", "other: &c {z: 3, x: 9}", "m:", "  own: 0", "  <<: [*b, *c]", "  y: 5");
	Dictionary d = parsed(text, opt("merge_keys", true));
	Dictionary m = d["m"];
	CHECK(Variant(m.keys()) == Variant(Array{ "x", "y", "z", "own" }));
	CHECK(int(m["x"]) == 1);
	CHECK(int(m["y"]) == 5);
	CHECK(int(m["z"]) == 3);
	// Without the option "<<" is an ordinary key.
	Dictionary plain = parsed(text);
	CHECK(Dictionary(plain["m"]).has("<<"));
	CHECK_FALSE(Dictionary(plain["m"]).has("x"));
	// One mapping, several merge keys, merges at the end and quoted "<<".
	CHECK(parsed("a: &a {p: 1}\nb: &b {q: 2}\nm:\n  <<: *a\n  <<: *b\n  r: 3\n", opt("merge_keys", true)) == Variant(Dictionary{ { "a", Dictionary{ { "p", 1 } } }, { "b", Dictionary{ { "q", 2 } } }, { "m", Dictionary{ { "p", 1 }, { "q", 2 }, { "r", 3 } } } }));
	CHECK(Dictionary(Dictionary(parsed("a: &a {p: 1}\nm:\n  \"<<\": *a\n", opt("merge_keys", true)))["m"]).has("<<"));
	// An inline mapping can be merged.
	CHECK(parsed("m:\n  <<: {p: 1}\n  q: 2\n", opt("merge_keys", true)) == Variant(Dictionary{ { "m", Dictionary{ { "p", 1 }, { "q", 2 } } } }));
	// Merged values are copies.
	Dictionary copies = parsed("a: &a {p: [1]}\nm:\n  <<: *a\n", opt("merge_keys", true));
	Array(Dictionary(copies["m"])["p"]).push_back(2);
	CHECK(Array(Dictionary(copies["a"])["p"]).size() == 1);
	// A merge value must be a mapping or a list of mappings.
	for (const char *bad : { "m:\n  <<: 5\n", "m:\n  <<: [1]\n", "m:\n  <<: text\n", "a: &a [1]\nm:\n  <<: *a\n" }) {
		Ref<YAMLParseResult> r = detailed(bad, opt("merge_keys", true));
		CHECK_MESSAGE(!r->is_ok(), bad);
		CHECK(r->get_error_line() >= 2);
	}
}

TEST_CASE("[YAML][Rebuild] Duplicate keys") {
	CHECK(parsed("a: 1\na: 2\n") == Variant(Dictionary{ { "a", 2 } }));
	Ref<YAMLParseResult> r = detailed("x: 0\na: 1\nb: 2\na: 3\n", opt("allow_duplicate_keys", false));
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_error_line() == 4);
	CHECK(r->get_error_column() == 1);
	CHECK(r->get_error_message() == "duplicate key 'a' (first defined on line 2)");
	r = detailed("{a: 1, a: 2}", opt("allow_duplicate_keys", false));
	CHECK(r->get_error_message() == "duplicate key 'a' (first defined on line 1)");
	CHECK(r->get_error_column() == 8);
	// 1 and "1" are different keys; the same key in different mappings is fine.
	CHECK(detailed("1: a\n\"1\": b\n", opt("allow_duplicate_keys", false))->is_ok());
	CHECK(detailed("a: {x: 1}\nb: {x: 2}\n", opt("allow_duplicate_keys", false))->is_ok());
	CHECK_FALSE(detailed("1: a\n1: b\n", opt("allow_duplicate_keys", false))->is_ok());
	CHECK_FALSE(detailed("[1]: a\n[1]: b\n", opt("allow_duplicate_keys", false))->is_ok());
}

TEST_CASE("[YAML][Rebuild] Schemas") {
	Dictionary json = opt("schema", "json");
	CHECK(parsed("{\"a\": 1, \"b\": 2.5, \"c\": null, \"d\": true, \"e\": \"x\", \"f\": -3, \"g\": 1e2, \"h\": [], \"i\": {}}", json) == Variant(Dictionary{ { "a", 1 }, { "b", 2.5 }, { "c", Variant() }, { "d", true }, { "e", "x" }, { "f", -3 }, { "g", 100.0 }, { "h", Array() }, { "i", Dictionary() } }));
	CHECK(parsed("\"a\":\n\"b\": 5\n", json) == Variant(Dictionary{ { "a", Variant() }, { "b", 5 } }));
	for (const char *bad : { "a: hello\n", "\"a\": yes\n", "\"a\": ~\n", "\"a\": 0x10\n", "\"a\": 010\n", "\"a\": .5\n", "\"a\": True\n", "a: 1\n", "\"a\": +1\n" }) {
		CHECK_MESSAGE(!detailed(bad, json)->is_ok(), bad);
	}
	Dictionary failsafe = opt("schema", "failsafe");
	Dictionary d = parsed("a: 1\nb: true\nc: ~\nd:\ne: [x, 2]\n1: k\n", failsafe);
	CHECK(d["a"] == Variant("1"));
	CHECK(d["b"] == Variant("true"));
	CHECK(d["c"] == Variant("~"));
	CHECK(d["d"] == Variant(""));
	CHECK(Array(d["e"]) == Array{ "x", "2" });
	CHECK(d.has("1"));
	// Explicit tags still work in every schema.
	CHECK(parsed("a: !!int 5\n", failsafe) == Variant(Dictionary{ { "a", 5 } }));
	CHECK_FALSE(detailed("a: 1\n", opt("schema", "other"))->is_ok());
}

// ---- errors ----

TEST_CASE("[YAML][Rebuild] Error positions and messages") {
	struct Case {
		const char *text;
		int line;
		int column;
		const char *contains;
	};
	const Case cases[] = {
		{ "a: 1\n b: 2\n", 2, 3, "mapping" },
		{ "a:\n  - b\n - c\n", 3, 2, "bad indentation" },
		{ "a: 1\nb\n", 2, 1, "':'" },
		{ "a: \"open\nb: 1\n", 2, 1, "closing quote is missing" },
		{ "a: 'open", 1, 4, "closing quote is missing" },
		{ "a: [1, 2", 1, 9, "'['" },
		{ "a: {x: 1", 1, 9, "'{'" },
		{ "\tkey: v\n", 1, 2, "tab" },
		{ "a:\n\t- x\n", 2, 2, "tab" },
		{ "a: @b\n", 1, 4, "reserved" },
		{ "a: `b\n", 1, 4, "reserved" },
		{ "a: %b\n", 1, 4, "%" },
		{ "- a\n - b\nc: d\n", 3, 1, "" },
		{ "a: *\n", 1, 4, "alias" },
		{ "a: &\n", 1, 4, "anchor" },
		{ "a: !<x\n", 1, 4, "verbatim" },
		{ "? a\n b: c\n: d\n", 2, 3, "" },
		{ "a: b\n---\n- c\nd: e\n", 4, 1, "" },
	};
	for (const Case &c : cases) {
		Ref<YAMLParseResult> r = detailed(c.text);
		INFO(c.text);
		CHECK_FALSE(r->is_ok());
		CHECK(r->get_error_line() == c.line);
		CHECK(r->get_error_column() == c.column);
		const bool has_text = c.contains[0] == 0 || r->get_error_message().contains(c.contains);
		CHECK_MESSAGE(has_text, r->get_error_message());
		CHECK(r->get_documents().is_empty());
		CHECK(r->get_data().get_type() == Variant::NIL);
	}
	// The error string carries the path.
	Ref<YAMLParseResult> r = detailed("a: [\n", opt("source_path", "res://x.yaml"));
	CHECK(r->get_error_string().begins_with("res://x.yaml:2:1: "));
	CHECK(r->get_source_path() == "res://x.yaml");
	CHECK(YAMLImpl::format_error("", 0, 0, "msg") == "msg");
	CHECK(YAMLImpl::format_error("f", 0, 0, "msg") == "f: msg");
	CHECK(YAMLImpl::format_error("f", 3, 0, "msg") == "f:3: msg");
	CHECK(YAMLImpl::format_error("", 3, 4, "msg") == "3:4: msg");
}

TEST_CASE("[YAML][Rebuild] Control characters, line breaks and Unicode") {
	const char32_t bad_chars[] = { 0x00, 0x01, 0x07, 0x08, 0x0B, 0x0C, 0x1B, 0x1F, 0x7F, 0x80, 0x84, 0x86, 0x9F, 0xFFFE, 0xFFFF };
	for (const char32_t c : bad_chars) {
		String text = "a: 1\nb: x";
		if (c != 0) {
			text += c;
		}
		text += "y\n";
		Ref<YAMLParseResult> r = detailed(text);
		if (c == 0) {
			continue; // A NUL can't be stored in a String at all.
		}
		CHECK_MESSAGE(!r->is_ok(), vformat("U+%04X was accepted", (int)c));
		CHECK(r->get_error_line() == 2);
		CHECK(r->get_error_column() == 5);
		CHECK(r->get_error_message().contains("control character"));
	}
	// Allowed: tab inside a line, NEL, no-break space, text from many scripts, emoji.
	String text = String::utf8("a:\tx\nb: \"\\x07\\x01\\x9F\"\nc: na\u00efve \U0001F600 \u6771\u4eac \u0645\n");
	text += String("d: nel") + String::chr(0x85) + "end\n";
	Dictionary d = parsed(text);
	CHECK(d["a"] == Variant("x"));
	CHECK(String(d["b"]).length() == 3);
	CHECK(String(d["c"]) == String::utf8("na\u00efve \U0001F600 \u6771\u4eac \u0645"));
	CHECK(String(d["d"]).length() == 7);
	// A byte order mark at the start is skipped and counts for no column.
	Ref<YAMLParseResult> r = detailed(String::chr(0xFEFF) + "a: [\n");
	CHECK(r->get_error_line() == 2);
	// Lone CR and CRLF count as one line break each.
	r = detailed("a: 1\r\nb: [\r\n");
	CHECK(r->get_error_line() == 3);
	r = detailed("a: 1\rb: [\r");
	CHECK(r->get_error_line() == 3);
}

TEST_CASE("[YAML][Rebuild] Limits") {
	for (const String &open : { String("["), String("{a: "), String("- ") }) {
		const int depth = 5000;
		String deep;
		if (open == "- ") {
			for (int i = 0; i < depth; i++) {
				deep += String(" ").repeat(i * 2) + "- \n";
			}
			deep += String(" ").repeat(depth * 2) + "- x\n";
		} else {
			deep = open.repeat(depth);
		}
		Ref<YAMLParseResult> r = detailed(deep);
		CHECK_MESSAGE(!r->is_ok(), open);
		CHECK_MESSAGE(r->get_error_message().contains("max_depth"), open);
	}
	String nested_mappings;
	for (int i = 0; i < 3000; i++) {
		nested_mappings += String(" ").repeat(i) + "a:\n";
	}
	CHECK_FALSE(detailed(nested_mappings)->is_ok());

	// max_depth is honoured exactly.
	CHECK(detailed("[[[1]]]", opt("max_depth", 3))->is_ok());
	CHECK_FALSE(detailed("[[[[1]]]]", opt("max_depth", 3))->is_ok());
	CHECK(detailed("a:\n  b:\n    c: 1\n", opt("max_depth", 3))->is_ok());
	CHECK_FALSE(detailed("a:\n  b:\n    c:\n      d: 1\n", opt("max_depth", 3))->is_ok());
	// Whatever is asked for, it can't run out of stack.
	CHECK_FALSE(detailed(String("[").repeat(100000), opt("max_depth", 1000000))->is_ok());
	// A very long flat file is fine.
	String long_list;
	for (int i = 0; i < 100000; i++) {
		long_list += "- item " + itos(i) + "\n";
	}
	Array items = parsed(long_list);
	CHECK(items.size() == 100000);
	CHECK(items[99999] == Variant("item 99999"));
	String long_map;
	for (int i = 0; i < 50000; i++) {
		long_map += "key" + itos(i) + ": " + itos(i) + "\n";
	}
	CHECK(Dictionary(parsed(long_map)).size() == 50000);
	// A long single line.
	CHECK(String(Dictionary(parsed("a: " + String("x").repeat(1000000) + "\n"))["a"]).length() == 1000000);
	// Keys longer than 1024 characters need the explicit form.
	CHECK_FALSE(detailed(String("k").repeat(2000) + ": 1\n")->is_ok());
	CHECK(detailed("? " + String("k").repeat(2000) + "\n: 1\n")->is_ok());
}

TEST_CASE("[YAML][Rebuild] Options") {
	YAMLImpl::ParseOptions o;
	String error;
	CHECK(o.from_dictionary(Dictionary(), error));
	CHECK(o.schema == YAMLImpl::SCHEMA_CORE);
	CHECK(o.allow_duplicate_keys);
	CHECK_FALSE(o.merge_keys);
	CHECK_FALSE(o.godot_tags);
	CHECK(o.unknown_tags == YAMLImpl::UNKNOWN_TAGS_IGNORE);
	CHECK(o.max_depth == 512);
	CHECK(o.max_alias_expansion == 100000);
	// Unknown keys are ignored (the importer and resources add their own).
	CHECK(o.from_dictionary(opt("multi_document", "all"), error));
	// Round trip through a dictionary.
	Dictionary all = profile();
	all["schema"] = "json";
	all["unknown_tags"] = "wrap";
	all["max_depth"] = 7;
	all["max_alias_expansion"] = 11;
	all["source_path"] = "x.yaml";
	YAMLImpl::ParseOptions p;
	REQUIRE(p.from_dictionary(all, error));
	YAMLImpl::ParseOptions q;
	REQUIRE(q.from_dictionary(p.to_dictionary(), error));
	CHECK(q.schema == YAMLImpl::SCHEMA_JSON);
	CHECK(q.merge_keys);
	CHECK(q.godot_tags);
	CHECK_FALSE(q.allow_duplicate_keys);
	CHECK(q.unknown_tags == YAMLImpl::UNKNOWN_TAGS_WRAP);
	CHECK(q.max_depth == 7);
	CHECK(q.max_alias_expansion == 11);
	CHECK(q.source_path == "x.yaml");
	// Wrong values are reported instead of ignored.
	const Dictionary wrong[] = { opt("schema", "x"), opt("schema", 1), opt("merge_keys", "yes"), opt("godot_tags", Array()), opt("allow_duplicate_keys", "no"), opt("unknown_tags", "x"), opt("max_depth", 0), opt("max_depth", "5"), opt("max_alias_expansion", -1), opt("source_path", 5) };
	for (const Dictionary &w : wrong) {
		YAMLImpl::ParseOptions bad;
		String message;
		CHECK_FALSE(bad.from_dictionary(w, message));
		CHECK_FALSE(message.is_empty());
		Ref<YAMLParseResult> r = detailed("a: 1\n", w);
		CHECK_FALSE(r->is_ok());
		CHECK(r->get_error_message().begins_with("invalid YAML options"));
	}
}

// ---- no crash on any input ----

TEST_CASE("[YAML][Rebuild] Mutated inputs never crash and always report a position") {
	const char *seeds[] = {
		"name: Emberkit\nmoves:\n  - ember\n  - scratch\nstats: {hp: 39, atk: [1, 2]}\n",
		"a: &x [1, 2]\nb: *x\nc: !!set {p, q}\nd: |\n  literal\n  text\ne: >-\n  folded\n  text\n",
		"? [a, b]\n: value\n? |\n  key\n: - x\n  - y\n",
		"%YAML 1.2\n--- !!map\n&a k: !!str v\n...\n---\n- !Vector2 [1, 2]\n- \"quoted \\u00e9\"\n- 'it''s'\n",
		"m:\n  <<: [*a, *b]\n  own: 1\nlist:\n- a\n-\n  - nested\n- {x: y}\n",
	};
	const char *pieces[] = { ":", "- ", "? ", "[", "]", "{", "}", "#", "&a ", "*a", "!", "!!str ", "|", ">", "'", "\"", "\\", "%", "---", "...", "\n", "\t", " ", "  ", ",", ": ", "\r\n", "<<", "\xC3\xA9" };
	int ok_count = 0;
	int error_count = 0;
	Dictionary options = profile();
	options["unknown_tags"] = "wrap";
	for (int round = 0; round < 6000; round++) {
		Rng rng(1000 + round);
		String text = String::utf8(seeds[rng.range(5)]);
		const int edits = 1 + rng.range(4);
		for (int e = 0; e < edits && text.length() > 0; e++) {
			const int at = rng.range(text.length());
			switch (rng.range(4)) {
				case 0:
					text = text.substr(0, at) + text.substr(at + 1 + rng.range(3));
					break;
				case 1:
					text = text.substr(0, at) + String::utf8(pieces[rng.range(29)]) + text.substr(at);
					break;
				case 2:
					text = text.substr(0, at) + String::utf8(pieces[rng.range(29)]) + text.substr(at + 1);
					break;
				default: {
					const int len = MIN(text.length() - at, 1 + rng.range(12));
					text = text.substr(0, at + len) + text.substr(at, len) + text.substr(at + len);
					break;
				}
			}
		}
		Ref<YAMLParseResult> r = detailed(text, options.duplicate());
		if (r->is_ok()) {
			ok_count++;
			// What was read can be written and read back.
			for (const Variant &doc : Array(r->get_documents())) {
				String written;
				String error;
				YAMLImpl::EmitOptions emit_options;
				if (YAMLImpl::emit(doc, emit_options, written, error)) {
					Ref<YAMLParseResult> back = detailed(written, options.duplicate());
					if (!back->is_ok() || !same(back->get_data(), doc)) {
						FAIL_CHECK("round trip failed for:\n", text, "\nwritten:\n", written, "\n", back->get_error_string());
						return;
					}
				}
			}
		} else {
			error_count++;
			if (r->get_error_line() < 1 || r->get_error_column() < 1 || r->get_error_message().is_empty()) {
				FAIL_CHECK("error without position for:\n", text);
				return;
			}
			const int line_count = text.replace("\r\n", "\n").replace("\r", "\n").split("\n").size();
			if (r->get_error_line() > line_count) {
				FAIL_CHECK("error line past the end for:\n", text);
				return;
			}
		}
	}
	// Both outcomes happen, so the mutations are doing something.
	CHECK(ok_count > 300);
	CHECK(error_count > 300);
}

TEST_CASE("[YAML][Rebuild] Random bytes never crash") {
	for (int round = 0; round < 1500; round++) {
		Rng rng(77 + round);
		const char alphabet[] = " \n\n:-?[]{},#&*!|>'\"%@`\\abc01.~\t";
		String text;
		const int length = rng.range(120);
		for (int i = 0; i < length; i++) {
			text += (char32_t)alphabet[rng.range(sizeof(alphabet) - 1)];
		}
		Ref<YAMLParseResult> r = detailed(text, profile());
		CHECK((r->is_ok() || (r->get_error_line() >= 1 && r->get_error_column() >= 1)));
	}
}

// ---- writing ----

TEST_CASE("[YAML][Rebuild] Stringify layout") {
	Dictionary d;
	d["name"] = "Emberkit";
	d["level"] = 5;
	d["ratio"] = 0.25;
	d["tags"] = Array{ "a", "b" };
	d["empty_list"] = Array();
	d["empty_map"] = Dictionary();
	d["nothing"] = Variant();
	d["on"] = true;
	d["nested"] = Dictionary{ { "x", Array{ 1, Dictionary{ { "k", "v" }, { "l", Array{ 2, 3 } } }, Array{ "p", "q" } } } };
	CHECK(YAML::stringify(d) == lines("name: Emberkit", "level: 5", "ratio: 0.25", "tags:", "  - a", "  - b", "empty_list: []", "empty_map: {}", "nothing: null", "\"on\": true", "nested:") + lines("  x:", "    - 1", "    - k: v", "      l:", "        - 2", "        - 3", "    - - p", "      - q"));
	CHECK(YAML::stringify(Array{ 1, 2 }) == "- 1\n- 2\n");
	CHECK(YAML::stringify("text") == "text\n");
	CHECK(YAML::stringify(5) == "5\n");
	CHECK(YAML::stringify(Variant()) == "null\n");
	CHECK(YAML::stringify(Array()) == "[]\n");
	CHECK(YAML::stringify(Dictionary()) == "{}\n");
	CHECK(YAML::stringify(Dictionary{ { "a", Dictionary{ { "b", 1 } } } }, opt("indent", 4)) == "a:\n    b: 1\n");
	CHECK(YAML::stringify(Dictionary{ { "a", Array{ 1 } } }, opt("indent", 4)) == "a:\n    - 1\n");
	CHECK(YAML::stringify_all(Array{ 1, Dictionary{ { "a", 1 } }, Array{ "x" } }) == "---\n1\n---\na: 1\n---\n- x\n");
	CHECK(YAML::stringify_all(Array()).is_empty());
}

TEST_CASE("[YAML][Rebuild] Stringify options") {
	Dictionary d;
	d["b"] = Array{ 1, 2 };
	d["a"] = Dictionary{ { "z", 1 }, { "y", Array{ "p", "q" } } };
	CHECK(YAML::stringify(d, opt("sort_keys", true)) == lines("a:", "  \"y\":", "    - p", "    - q", "  z: 1", "b:", "  - 1", "  - 2"));
	CHECK(YAML::stringify(d, opt("flow_level", 0)) == "{b: [1, 2], a: {z: 1, \"y\": [p, q]}}\n");
	CHECK(YAML::stringify(d, opt("flow_level", 1)) == lines("b: [1, 2]", "a: {z: 1, \"y\": [p, q]}"));
	CHECK(YAML::stringify(d, opt("flow_level", 2)) == lines("b:", "  - 1", "  - 2", "a:", "  z: 1", "  \"y\": [p, q]"));
	Dictionary narrow;
	narrow["flow_level"] = 1;
	narrow["line_width"] = 8;
	CHECK(YAML::stringify(d, narrow) == lines("b:", "  - 1", "  - 2", "a:", "  z: 1", "  \"y\":", "    - p", "    - q"));
	CHECK(YAML::stringify(Dictionary{ { "a", "x" }, { "b", 1 } }, opt("quote_strings", "always")) == "\"a\": \"x\"\n\"b\": 1\n");
	CHECK(YAML::stringify("x", opt("quote_strings", "always")) == "\"x\"\n");
	// Wrong options are errors, not silently ignored.
	ERR_PRINT_OFF;
	CHECK(YAML::stringify(d, opt("indent", 0)).is_empty());
	CHECK(YAML::get_last_error().contains("indent"));
	CHECK(YAML::stringify(d, opt("indent", 10)).is_empty());
	CHECK(YAML::stringify(d, opt("flow_level", "x")).is_empty());
	CHECK(YAML::stringify(d, opt("quote_strings", "never")).is_empty());
	CHECK(YAML::stringify(d, opt("sort_keys", 1)).is_empty());
	CHECK(YAML::stringify(d, opt("line_width", -1)).is_empty());
	ERR_PRINT_ON;
	CHECK(YAML::stringify(d, opt("indent", 3)) == lines("b:", "   - 1", "   - 2", "a:", "   z: 1", "   \"y\":", "      - p", "      - q"));
}

TEST_CASE("[YAML][Rebuild] Stringify strings") {
	struct Case {
		const char *value;
		const char *written;
	};
	const Case cases[] = {
		{ "plain text", "plain text" },
		{ "", "\"\"" },
		{ "42", "\"42\"" },
		{ "-3.5", "\"-3.5\"" },
		{ "1e5", "\"1e5\"" },
		{ "0x1F", "\"0x1F\"" },
		{ ".inf", "\".inf\"" },
		{ "true", "\"true\"" },
		{ "False", "\"False\"" },
		{ "null", "\"null\"" },
		{ "~", "\"~\"" },
		{ "yes", "\"yes\"" },
		{ "Off", "\"Off\"" },
		{ "y", "\"y\"" },
		{ "2026-12-19", "\"2026-12-19\"" },
		{ "1_000", "\"1_000\"" },
		{ "<<", "\"<<\"" },
		{ "- item", "\"- item\"" },
		{ "-x", "\"-x\"" },
		{ "? x", "\"? x\"" },
		{ ": x", "\": x\"" },
		{ "key: value", "\"key: value\"" },
		{ "ends with:", "\"ends with:\"" },
		{ "a #comment", "\"a #comment\"" },
		{ "a#b", "a#b" },
		{ "#start", "\"#start\"" },
		{ "&a", "\"&a\"" },
		{ "*a", "\"*a\"" },
		{ "!tag", "\"!tag\"" },
		{ "|x", "\"|x\"" },
		{ ">x", "\">x\"" },
		{ "'x", "\"'x\"" },
		{ "\"x", "\"\\\"x\"" },
		{ "%x", "\"%x\"" },
		{ "@x", "\"@x\"" },
		{ "`x", "\"`x\"" },
		{ "a, b", "\"a, b\"" },
		{ "[x]", "\"[x]\"" },
		{ "{x}", "\"{x}\"" },
		{ " lead", "\" lead\"" },
		{ "trail ", "\"trail \"" },
		{ "---", "\"---\"" },
		{ "...", "\"...\"" },
		{ "--- x", "\"--- x\"" },
		{ "tab\there", "\"tab\\there\"" },
		{ "back\\slash", "back\\slash" },
		{ "two\nlines", "|-\n  two\n  lines" },
		{ "x\x07y", "\"x\\ay\"" },
	};
	for (const Case &c : cases) {
		const String written = YAML::stringify(Dictionary{ { "k", String::utf8(c.value) } });
		INFO(c.value);
		if (String(c.written).begins_with("|")) {
			CHECK(written == "k: " + String(c.written) + "\n");
		} else {
			CHECK(written == "k: " + String(c.written) + "\n");
		}
		CHECK(same(YAML::parse(written), Dictionary{ { "k", String::utf8(c.value) } }));
	}
	CHECK(YAML::stringify(Array{ "a, b", "c" }, opt("flow_level", 0)) == "[\"a, b\", c]\n");
}

TEST_CASE("[YAML][Rebuild] Stringify multi-line text uses block scalars when it can") {
	CHECK(YAML::stringify(Dictionary{ { "k", "a\nb\n" } }) == "k: |\n  a\n  b\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "a\nb" } }) == "k: |-\n  a\n  b\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "a\nb\n\n" } }) == "k: |+\n  a\n  b\n\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "a\n\nb\n" } }) == "k: |\n  a\n\n  b\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "  lead\nb\n" } }) == "k: |2\n    lead\n  b\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "\nx\n" } }) == "k: |\n\n  x\n");
	CHECK(YAML::stringify(Array{ "a\nb\n" }) == "- |\n  a\n  b\n");
	CHECK(YAML::stringify("a\nb\n") == "|\n  a\n  b\n");
	CHECK(YAML::stringify(Dictionary{ { "k", Dictionary{ { "j", "a\nb\n" } } } }) == "k:\n  j: |\n    a\n    b\n");
	// Text that can't be a block scalar is quoted.
	CHECK(YAML::stringify(Dictionary{ { "k", "a\n \nb\n" } }) == "k: \"a\\n \\nb\\n\"\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "\n\n" } }) == "k: \"\\n\\n\"\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "a\r\nb" } }) == "k: \"a\\r\\nb\"\n");
	CHECK(YAML::stringify(Dictionary{ { "k", "a\nb\n" } }, opt("quote_strings", "always")) == "\"k\": \"a\\nb\\n\"\n");
	CHECK(YAML::stringify(Array{ "a\nb\n" }, opt("flow_level", 0)) == "[\"a\\nb\\n\"]\n");
}

TEST_CASE("[YAML][Rebuild] Stringify numbers and Godot types") {
	CHECK(YAML::stringify(1.0) == "1.0\n");
	CHECK(YAML::stringify(-0.5) == "-0.5\n");
	CHECK(YAML::stringify(0.1) == "0.1\n");
	CHECK(YAML::stringify(1e20) == "1e+20\n");
	CHECK(YAML::stringify(1.5e-7) == "1.5e-07\n");
	CHECK(YAML::stringify(Math::INF) == ".inf\n");
	CHECK(YAML::stringify(-Math::INF) == "-.inf\n");
	CHECK(YAML::stringify(Math::NaN) == ".nan\n");
	CHECK(YAML::stringify(INT64_MIN) == "-9223372036854775808\n");
	CHECK(YAML::stringify(Dictionary{ { "v", Vector2(17, 8) } }) == "v: !Vector2 [17.0, 8.0]\n");
	CHECK(YAML::stringify(Dictionary{ { "v", Vector2i(1, -2) } }) == "v: !Vector2i [1, -2]\n");
	CHECK(YAML::stringify(Dictionary{ { "v", Vector3(1, 2.5, 3) } }) == "v: !Vector3 [1.0, 2.5, 3.0]\n");
	CHECK(YAML::stringify(Dictionary{ { "v", Rect2(0, 0, 32, 16) } }) == "v: !Rect2 [0.0, 0.0, 32.0, 16.0]\n");
	CHECK(YAML::stringify(Dictionary{ { "v", Color(1, 0.4, 0.2, 1) } }) == "v: !Color [1.0, 0.4, 0.2, 1.0]\n");
	CHECK(YAML::stringify(Dictionary{ { "v", NodePath("UI/Panel") } }) == "v: !NodePath \"UI/Panel\"\n");
	CHECK(YAML::stringify(Dictionary{ { "v", StringName("rival") } }) == "v: !StringName rival\n");
	CHECK(YAML::stringify(Dictionary{ { "v", String("hello").to_utf8_buffer() } }) == "v: !!binary \"aGVsbG8=\"\n");
	CHECK(YAML::stringify(Dictionary{ { "v", PackedByteArray() } }) == "v: !!binary \"\"\n");
	CHECK(YAML::stringify(Dictionary{ { "v", PackedStringArray({ "a", "b" }) } }) == "v:\n  - a\n  - b\n");
	CHECK(YAML::stringify(Dictionary{ { "v", PackedInt32Array({ 1, 2 }) } }) == "v:\n  - 1\n  - 2\n");
	CHECK(YAML::stringify(Dictionary{ { "v", PackedFloat32Array({ 0.5, 2 }) } }) == "v:\n  - 0.5\n  - 2.0\n");
	// Keys can be any value.
	CHECK(YAML::stringify(Dictionary{ { 1, "a" }, { true, "b" }, { Variant(), "c" }, { 1.5, "d" }, { Vector2i(1, 2), "e" } }) == lines("1: a", "true: b", "null: c", "1.5: d", "!Vector2i [1, 2]: e"));
	CHECK(YAML::stringify(Dictionary{ { Array{ 1, 2 }, "x" } }) == "[1, 2]: x\n");
	// Values that can't be written are errors, not wrong output.
	ERR_PRINT_OFF;
	CHECK(YAML::stringify(Dictionary{ { "v", Callable() } }).is_empty());
	CHECK(YAML::get_last_error().contains("Callable"));
	CHECK(YAML::stringify(Dictionary{ { "v", Transform3D() } }).is_empty());
	Ref<YAMLResource> unsaved;
	unsaved.instantiate();
	CHECK(YAML::stringify(Dictionary{ { "v", unsaved } }).is_empty());
	CHECK(YAML::get_last_error().contains("saved"));
	// A value that contains itself is stopped.
	Array loop;
	loop.push_back(loop);
	CHECK(YAML::stringify(loop).is_empty());
	CHECK(YAML::get_last_error().contains("deeply"));
	ERR_PRINT_ON;
	CHECK(YAML::get_last_error().length() > 0);
	CHECK(YAML::stringify(1).length() > 0);
	CHECK(YAML::get_last_error().is_empty());
}

TEST_CASE("[YAML][Rebuild] Stringify and parse give the same values back (random data)") {
	const char *words[] = { "a", "b c", "", "yes", "42", "-1", "1.5", "~", "null", "true", "key: v", "- x", "#c", "x #c", "[1]", "{a}", "a,b", "\"q\"", "'s'", "tab\t", "nl\nx", "nl\nx\n", " lead", "trail ", "---", "...", "<<", "%d", "@a", "é東京😀", "ctl\x01", "a\\b", "line\r\nx", "?", "-", ":", "0x10", "1_0", "2020-02-02", "!x", "&a", "*a", "|", ">", "=", "\n", "  \n  x\n" };
	const int word_count = sizeof(words) / sizeof(words[0]);
	for (int round = 0; round < 1500; round++) {
		Rng rng(5000 + round);
		struct Maker {
			Rng &rng;
			const char **words;
			int word_count;
			Variant make(int p_depth) {
				const int kind = rng.range(p_depth > 3 ? 9 : 12);
				switch (kind) {
					case 0:
						return Variant();
					case 1:
						return rng.chance(50);
					case 2:
						return (int64_t)((int64_t)rng.next() - (int64_t)rng.next());
					case 3: {
						const double scale = Math::pow(10.0, rng.range(30) - 15);
						return ((double)rng.next() / 4294967296.0 - 0.5) * scale;
					}
					case 4:
						return (double)(rng.range(2000) - 1000);
					case 5:
					case 6:
					case 7:
						return String::utf8(words[rng.range(word_count)]) + (rng.chance(25) ? String::utf8(words[rng.range(word_count)]) : String());
					case 8:
						switch (rng.range(8)) {
							case 0:
								return Vector2(rng.range(100) * 0.25, rng.range(100) * -0.5);
							case 1:
								return Vector2i(rng.range(100) - 50, rng.range(100));
							case 2:
								return Color(rng.range(256) / 255.0, rng.range(256) / 255.0, rng.range(256) / 255.0, rng.range(256) / 255.0);
							case 3:
								return Rect2(1.5, rng.range(9), 3, 4);
							case 4:
								return NodePath(String::utf8(words[rng.range(word_count)]));
							case 5:
								return StringName(String::utf8(words[rng.range(word_count)]));
							case 6:
								return Vector3(rng.range(9), 0.5, rng.range(9) / 3.0);
							default: {
								PackedByteArray b;
								b.resize(rng.range(20));
								for (int i = 0; i < b.size(); i++) {
									b.write[i] = rng.range(256);
								}
								return b;
							}
						}
					case 9:
					case 10: {
						Array a;
						const int n = rng.range(5);
						for (int i = 0; i < n; i++) {
							a.push_back(make(p_depth + 1));
						}
						return a;
					}
					default: {
						Dictionary d;
						const int n = rng.range(5);
						for (int i = 0; i < n; i++) {
							Variant key = rng.chance(75) ? Variant(String::utf8(words[rng.range(word_count)])) : (rng.chance(50) ? Variant((int64_t)rng.range(100)) : make(5));
							d[key] = make(p_depth + 1);
						}
						return d;
					}
				}
			}
		};
		Maker maker{ rng, words, word_count };
		const Variant value = maker.make(0);
		Dictionary options;
		switch (rng.range(6)) {
			case 1:
				options["flow_level"] = rng.range(4);
				break;
			case 2:
				options["sort_keys"] = true;
				break;
			case 3:
				options["quote_strings"] = "always";
				break;
			case 4:
				options["indent"] = 1 + rng.range(9);
				break;
			case 5:
				options["flow_level"] = rng.range(3);
				options["line_width"] = rng.range(40);
				break;
			default:
				break;
		}
		const String written = YAML::stringify(value, options);
		INFO("round ", round, "\n", written);
		REQUIRE_FALSE(written.is_empty());
		Ref<YAMLParseResult> back = detailed(written, profile());
		REQUIRE_MESSAGE(back->is_ok(), back->get_error_string());
		if (options.has("sort_keys")) {
			// Sorting changes the order of keys, so only the content is compared.
			CHECK(back->get_data().get_type() == value.get_type());
			continue;
		}
		const bool equal = same(back->get_data(), value);
		CHECK_MESSAGE(equal, "got:\n", String(back->get_data()), "\nwant:\n", String(value));
		if (!equal) {
			return;
		}
		// Writing what was read gives the same text again.
		CHECK(YAML::stringify(back->get_data(), options) == written);
	}
	// Several documents.
	Array docs = { Dictionary{ { "a", 1 } }, Array{ 1, 2 }, "text", Variant(), 5, "multi\nline\n" };
	CHECK(same(YAML::parse_all(YAML::stringify_all(docs)), docs));
}

static HashMap<StringName, Variant> copy_of(const HashMap<StringName, Variant> &p_map) {
	HashMap<StringName, Variant> copy;
	for (const KeyValue<StringName, Variant> &kv : p_map) {
		copy[kv.key] = kv.value;
	}
	return copy;
}

// ---- classes ----

TEST_CASE("[YAML][Rebuild] YAML class: results, errors and files") {
	Ref<YAMLParseResult> r = YAML::parse_detailed("a: 1\n---\nb: 2\n");
	CHECK(r->is_ok());
	CHECK(r->get_documents().size() == 2);
	CHECK(Dictionary(r->get_data())["a"] == Variant(1));
	CHECK(r->get_error_string().is_empty());
	CHECK(YAML::get_last_error().is_empty());
	r = YAML::parse_detailed("a: [", opt("source_path", "x.yaml"));
	CHECK_FALSE(r->is_ok());
	CHECK(YAML::get_last_error() == r->get_error_string());
	CHECK(r->get_error_string().begins_with("x.yaml:"));
	ERR_PRINT_OFF;
	CHECK(YAML::parse("a: [").get_type() == Variant::NIL);
	CHECK(YAML::get_last_error().contains("never closed"));
	CHECK(YAML::parse_all("a: [").is_empty());
	CHECK(YAML::parse("a: 1\n") == Variant(Dictionary{ { "a", 1 } }));
	CHECK(YAML::get_last_error().is_empty());
	// Files: the path becomes the default source_path.
	const String path = TestUtils::get_temp_path("yaml_rebuild_file.yaml");
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("a: 1\nb: [\n");
	}
	r = YAML::load_file_detailed(path);
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_source_path() == path);
	CHECK(r->get_error_line() == 3);
	CHECK(YAML::load_file(path).get_type() == Variant::NIL);
	r = YAML::load_file_detailed(path, opt("source_path", "other"));
	CHECK(r->get_source_path() == "other");
	DirAccess::remove_absolute(path);
	r = YAML::load_file_detailed(path);
	CHECK_FALSE(r->is_ok());
	CHECK(r->get_error_message().contains("could not open"));
	CHECK(YAML::load_file(path).get_type() == Variant::NIL);
	ERR_PRINT_ON;
}

TEST_CASE("[YAML][Rebuild] YAMLResource") {
	Ref<YAMLResource> res;
	res.instantiate();
	CHECK_FALSE(res->is_text_storage());
	CHECK(res->get_data().get_type() == Variant::NIL);
	// Text storage parses with its options.
	res->set_parse_options(opt("merge_keys", true));
	res->set_source_text("a: &x {p: 1}\nm:\n  <<: *x\n  q: 2\n");
	CHECK(res->is_text_storage());
	CHECK(res->get_last_error().is_empty());
	CHECK(Dictionary(Dictionary(res->get_data())["m"]).has("p"));
	CHECK(res->get_documents().is_empty());
	// parse_text keeps the text, reports errors and fills documents on request.
	Dictionary all = opt("multi_document", "all");
	CHECK(res->parse_text("a: 1\n---\nb: 2\n", all) == OK);
	CHECK(res->get_documents().size() == 2);
	CHECK(Dictionary(res->get_data())["a"] == Variant(1));
	CHECK(res->get_source_text() == "a: 1\n---\nb: 2\n");
	CHECK(res->parse_text("a: [\n", all) == ERR_PARSE_ERROR);
	CHECK(res->get_last_error().begins_with("2:1: "));
	CHECK(res->get_data().get_type() == Variant::NIL);
	CHECK(res->parse_text("a: 1\n", opt("source_path", "res://x.yaml")) == OK);
	CHECK(res->get_last_error().is_empty());
	CHECK(res->parse_text("a: [\n", opt("source_path", "res://x.yaml")) == ERR_PARSE_ERROR);
	CHECK(res->get_last_error().begins_with("res://x.yaml:2:1: "));
	CHECK(res->parse_text("a: 1\n", opt("schema", "nope")) == ERR_PARSE_ERROR);
	CHECK(res->get_last_error().contains("schema"));
	// Setting data drops the text.
	res->set_data(Dictionary{ { "x", 1 } });
	CHECK_FALSE(res->is_text_storage());
	CHECK(res->get_source_text().is_empty());
	CHECK(res->get_data() == Variant(Dictionary{ { "x", 1 } }));
	// The property list follows the storage mode.
	Ref<YAMLResource> text_res;
	text_res.instantiate();
	text_res->parse_text("a: 1\n");
	Ref<YAMLResource> baked;
	baked.instantiate();
	baked->set_data(1);
	auto stored = [](const Ref<YAMLResource> &p_res) {
		Vector<String> names;
		List<PropertyInfo> list;
		p_res->get_property_list(&list);
		for (const PropertyInfo &pi : list) {
			if (pi.usage & PROPERTY_USAGE_STORAGE) {
				names.push_back(pi.name);
			}
		}
		return names;
	};
	const Vector<String> text_names = stored(text_res);
	const Vector<String> baked_names = stored(baked);
	CHECK(text_names.has("source_text"));
	CHECK(text_names.has("parse_options"));
	CHECK_FALSE(text_names.has("data"));
	CHECK_FALSE(text_names.has("documents"));
	CHECK(baked_names.has("data"));
	CHECK(baked_names.has("documents"));
	CHECK_FALSE(baked_names.has("source_text"));
	CHECK_FALSE(baked_names.has("parse_options"));
}

TEST_CASE("[YAML][Rebuild] Resource files: saver, loader and binary resources") {
	const String yaml_path = TestUtils::get_temp_path("yaml_rebuild_saver.yaml");
	// A resource that holds data is written with the emitter, one with text writes the text unchanged.
	Ref<YAMLResource> res;
	res.instantiate();
	res->set_data(Dictionary{ { "scene", "intro" }, { "lines", Array{ "a", "b" } } });
	REQUIRE(ResourceSaver::save(res, yaml_path) == OK);
	CHECK(FileAccess::get_file_as_string(yaml_path) == "scene: intro\nlines:\n  - a\n  - b\n");
	Ref<YAMLResource> with_text;
	with_text.instantiate();
	with_text->parse_text("# keep my comment\nscene:   intro\n");
	REQUIRE(ResourceSaver::save(with_text, yaml_path) == OK);
	CHECK(FileAccess::get_file_as_string(yaml_path) == "# keep my comment\nscene:   intro\n");
	Ref<YAMLResource> multi;
	multi.instantiate();
	multi->set_documents(Array{ 1, Dictionary{ { "a", 2 } } });
	REQUIRE(ResourceSaver::save(multi, yaml_path) == OK);
	CHECK(FileAccess::get_file_as_string(yaml_path) == "---\n1\n---\na: 2\n");
	// Loading a plain file gives a text resource with every document.
	Ref<YAMLResource> loaded = ResourceLoader::load(yaml_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->is_text_storage());
	CHECK(loaded->get_documents().size() == 2);
	CHECK(loaded->get_data() == Variant(1));
	// A broken file fails to load.
	{
		Ref<FileAccess> f = FileAccess::open(yaml_path, FileAccess::WRITE);
		f->store_string("a: [\n");
	}
	ERR_PRINT_OFF;
	Ref<Resource> broken = ResourceLoader::load(yaml_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	ERR_PRINT_ON;
	CHECK(broken.is_null());
	DirAccess::remove_absolute(yaml_path);
	// The saver can't write what the emitter can't write.
	Ref<YAMLResource> bad;
	bad.instantiate();
	bad->set_data(Callable());
	ERR_PRINT_OFF;
	CHECK(ResourceSaver::save(bad, yaml_path) != OK);
	ERR_PRINT_ON;
	const bool wrote_something = FileAccess::exists(yaml_path) && FileAccess::get_file_as_string(yaml_path).length() > 0;
	CHECK_FALSE(wrote_something);
	DirAccess::remove_absolute(yaml_path);
}

TEST_CASE("[YAML][Rebuild] Importer") {
	const String source = TestUtils::get_temp_path("yaml_importer_source.yaml");
	const String save = TestUtils::get_temp_path("yaml_importer_save");
	const String text = lines("base: &b {x: 1}", "m:", "  <<: *b", "  y: 2", "pos: !Vector2 [1, 2]", "---", "second: 2");
	{
		Ref<FileAccess> f = FileAccess::open(source, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(text);
	}
	Ref<ResourceImporterYAML> importer;
	importer.instantiate();
	CHECK(importer->get_importer_name() == "yaml");
	CHECK(importer->get_resource_type() == "YAMLResource");
	CHECK(importer->get_save_extension() == "res");
	List<String> extensions;
	importer->get_recognized_extensions(&extensions);
	CHECK(extensions.size() == 2);
	List<ResourceImporter::ImportOption> options;
	importer->get_import_options(source, &options);
	HashMap<StringName, Variant> defaults;
	for (const ResourceImporter::ImportOption &option : options) {
		defaults[option.option.name] = option.default_value;
	}
	for (const char *name : { "schema", "multi_document", "storage", "merge_keys", "godot_tags", "allow_duplicate_keys", "unknown_tags" }) {
		CHECK_MESSAGE(defaults.has(name), name);
	}
	CHECK(defaults["schema"] == Variant("core"));
	CHECK(defaults["multi_document"] == Variant("first"));
	CHECK(defaults["storage"] == Variant("project_default"));

	// Project settings exist and have their documented defaults.
	CHECK(ResourceImporterYAML::get_project_setting("use_binary_resources") == Variant(false));
	CHECK(ResourceImporterYAML::get_project_setting("merge_keys") == Variant(false));
	CHECK(ResourceImporterYAML::get_project_setting("godot_tags") == Variant(false));
	CHECK(ResourceImporterYAML::get_project_setting("allow_duplicate_keys") == Variant(true));
	CHECK(ResourceImporterYAML::get_project_setting("unknown_tags") == Variant("ignore"));
	CHECK(ResourceImporterYAML::resolve_binary_storage("binary"));
	CHECK_FALSE(ResourceImporterYAML::resolve_binary_storage("text"));
	CHECK_FALSE(ResourceImporterYAML::resolve_binary_storage("project_default"));
	CHECK(ResourceImporterYAML::PROJECT_SETTING_COUNT == 5);

	auto run = [&](const HashMap<StringName, Variant> &p_options, Variant *r_meta = nullptr) {
		List<String> variants;
		return importer->import(ResourceUID::INVALID_ID, source, save, p_options, &variants, nullptr, r_meta);
	};

	// Text storage (the default): keeps the text and parses it again on load.
	HashMap<StringName, Variant> o = copy_of(defaults);
	o["merge_keys"] = "on";
	o["godot_tags"] = "on";
	Variant meta;
	REQUIRE(run(o, &meta) == OK);
	Ref<YAMLResource> imported = ResourceLoader::load(save + ".res", "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(imported.is_valid());
	CHECK(imported->is_text_storage());
	Dictionary data = imported->get_data();
	CHECK(Dictionary(data["m"]).has("x"));
	CHECK(data["pos"] == Variant(Vector2(1, 2)));
	CHECK(imported->get_documents().is_empty());
	// The project defaults this file followed are recorded; the ones set in the file are not.
	Dictionary followed = Dictionary(meta)["followed_settings"];
	CHECK(followed.has("use_binary_resources"));
	CHECK(followed.has("unknown_tags"));
	CHECK_FALSE(followed.has("merge_keys"));
	CHECK_FALSE(followed.has("godot_tags"));
	CHECK(importer->are_import_settings_valid(source, Dictionary(meta)));
	Dictionary stale = meta;
	Dictionary changed = followed.duplicate();
	changed["use_binary_resources"] = true;
	stale["followed_settings"] = changed;
	CHECK_FALSE(importer->are_import_settings_valid(source, stale));
	CHECK(importer->are_import_settings_valid(source, Dictionary()));

	// Binary storage with every document.
	o = copy_of(defaults);
	o["storage"] = "binary";
	o["multi_document"] = "all";
	REQUIRE(run(o) == OK);
	imported = ResourceLoader::load(save + ".res", "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(imported.is_valid());
	CHECK_FALSE(imported->is_text_storage());
	CHECK(imported->get_documents().size() == 2);
	CHECK(Dictionary(imported->get_documents()[1])["second"] == Variant(2));
	// Without merge keys and Godot tags, "<<" and the tag are plain data.
	data = imported->get_data();
	CHECK(Dictionary(data["m"]).has("<<"));
	CHECK(data["pos"].get_type() == Variant::ARRAY);

	// Strict duplicates fail the import with a parse error.
	{
		Ref<FileAccess> f = FileAccess::open(source, FileAccess::WRITE);
		f->store_string("a: 1\na: 2\n");
	}
	o = copy_of(defaults);
	o["allow_duplicate_keys"] = "off";
	ERR_PRINT_OFF;
	CHECK(run(o) == ERR_PARSE_ERROR);
	ERR_PRINT_ON;
	o["allow_duplicate_keys"] = "on";
	CHECK(run(o) == OK);
	// A missing file fails.
	DirAccess::remove_absolute(source);
	ERR_PRINT_OFF;
	CHECK(run(copy_of(defaults)) != OK);
	ERR_PRINT_ON;
	DirAccess::remove_absolute(save + ".res");
}

} // namespace TestYAMLRebuild
