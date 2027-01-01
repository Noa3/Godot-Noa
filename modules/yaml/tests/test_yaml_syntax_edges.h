/**************************************************************************/
/*  test_yaml_syntax_edges.h                                              */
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

#pragma once

#include "core/variant/variant.h"
#include "tests/test_macros.h"

#include "modules/yaml/yaml.h"

// Corners of the YAML syntax that real files hit now and then: names with a colon, whitespace-only lines in
// block scalars, flow mappings over several lines, tabs, and properties split over lines.
namespace TestYAMLSyntaxEdges {

static Ref<YAMLParseResult> read(const String &p_text) {
	return YAML::parse_detailed(p_text);
}

static bool reads_as(const String &p_text, const Variant &p_expected) {
	Ref<YAMLParseResult> result = read(p_text);
	INFO(p_text);
	INFO(result->get_error_string());
	return result->is_ok() && result->get_data() == p_expected;
}

static bool is_refused(const String &p_text) {
	return !read(p_text)->is_ok();
}

TEST_CASE("[YAMLSyntaxEdges] Anchor and alias names may contain a colon") {
	Dictionary expected;
	expected["x"] = "k";
	expected["y"] = "k";
	CHECK(reads_as("x: &n: k\ny: *n:\n", expected));

	Array flow;
	flow.push_back("key");
	Dictionary inner;
	inner["key"] = 1;
	flow.push_back(inner);
	CHECK(reads_as("[ &k key, {*k : 1} ]", flow));

	// an alias to a name that was never given is still an error, with or without the colon
	CHECK(is_refused("x: &n k\ny: *n:\n"));
}

TEST_CASE("[YAMLSyntaxEdges] Lines with only spaces after a keep-chomped block scalar are empty lines") {
	Array one;
	one.push_back("\n");
	CHECK(reads_as("- |+\n   \n", one));
	CHECK(reads_as("- |+\n   ", one));

	Array more;
	more.push_back("\n\n");
	CHECK(reads_as("- |+\n   \n\n", more));

	Array two;
	two.push_back("\n");
	two.push_back("next");
	CHECK(reads_as("- |+\n    \n- next\n", two));

	Dictionary kept;
	kept["a"] = "\n\n";
	kept["b"] = 1;
	CHECK(reads_as("a: |+\n\n\nb: 1\n", kept));

	// text keeps its own trailing spaces line, the indentation is the text's
	Dictionary text;
	text["a"] = "x\n \n";
	CHECK(reads_as("a: |+\n  x\n   \n", text));
}

TEST_CASE("[YAMLSyntaxEdges] A flow mapping may put the colon of a key on a later line") {
	Dictionary ab;
	ab["a"] = 1;
	CHECK(reads_as("{\"a\"\n: 1}", ab));
	CHECK(reads_as("{a\n: 1}", ab));
	CHECK(reads_as("{ \"a\" # the key\n :1 }", ab));

	Dictionary outer;
	Dictionary inner;
	inner["k"] = "v";
	outer["m"] = inner;
	CHECK(reads_as("m: {\n k\n :\n v\n }\n", outer));

	// the colon still has to be indented like the rest, and a key in a [ ] list stays on its line
	CHECK(is_refused("m: {a\n: 1}\n"));
	CHECK(is_refused("[ \"a\"\n : 1 ]"));
	CHECK(is_refused("{a\n}x"));
}

TEST_CASE("[YAMLSyntaxEdges] Tabs separate but never indent") {
	Array empty;
	CHECK(reads_as("\t[\n\t]\n", empty));
	CHECK(reads_as("\t{}\n", Dictionary()));

	Dictionary value;
	value["a"] = "b";
	CHECK(reads_as("a:\n \tb\n", value));

	CHECK(is_refused("\ta: 1\n"));
	CHECK(is_refused("a:\n\t[1]\n"));
	CHECK(is_refused("a: 1\n \tb: 2\n"));
	CHECK(is_refused("k:\n \t- b\n"));
	CHECK(is_refused("-\t- x\n"));
	CHECK(is_refused("- \t- x\n"));
	CHECK(is_refused("?\t- x\n"));
	CHECK(is_refused("?\tk: 1\n"));
	CHECK(is_refused(":\tk: 1\n"));
	CHECK(is_refused("- [\n\ta,\n b\n ]\n"));

	// between a key and its value, or inside a line, a tab is just a blank
	Dictionary spaced;
	spaced["a"] = "b";
	CHECK(reads_as("a:\tb\n", spaced));
	Array items;
	items.push_back("x");
	CHECK(reads_as("-\tx\n", items));
}

TEST_CASE("[YAMLSyntaxEdges] Properties on the line above belong to the node, or to its first key") {
	CHECK(reads_as("&a\n!!str\nscalar\n", "scalar"));
	CHECK(reads_as("!!str &a\nscalar\n", "scalar"));

	Dictionary entry;
	entry["key"] = "value";
	CHECK(reads_as("!!map\n&x !!str key: value\n", entry));
	CHECK(reads_as("&m\n!!str k: v\n", Dictionary({ { "k", "v" } })));
	// the properties of a value on the next line must be indented more than its key
	CHECK(is_refused("key: &x\n!!map\n  a: b\n"));
	// two anchors for one node are still refused
	CHECK(is_refused("&a &b x\n"));
}

TEST_CASE("[YAMLSyntaxEdges] A list may start right below the '?' of a complex key") {
	Ref<YAMLParseResult> result = read("?\n- a\n- b\n:\n- c\n- d\n");
	INFO(result->get_error_string());
	REQUIRE(result->is_ok());
	REQUIRE(result->get_data().get_type() == Variant::DICTIONARY);
	CHECK(Dictionary(result->get_data()).size() == 1);

	Ref<YAMLParseResult> nested = read("k:\n  ?\n  - a\n  : v\n");
	INFO(nested->get_error_string());
	CHECK(nested->is_ok());
}

} // namespace TestYAMLSyntaxEdges
