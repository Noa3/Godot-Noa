/**************************************************************************/
/*  yaml_build.cpp                                                        */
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

#include "yaml_parser.h"
#include "yaml_scalar.h"
#include "yaml_syntax.h"

#include "core/crypto/crypto_core.h"
#include "core/io/resource_loader.h"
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
#include "core/string/string_name.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

namespace YAMLImpl {

namespace {

const char *const YAML_TAG_PREFIX = "tag:yaml.org,2002:";

bool read_option_bool(const Dictionary &p_options, const char *p_name, bool &r_value, String &r_error) {
	if (!p_options.has(p_name)) {
		return true;
	}
	const Variant v = p_options[p_name];
	if (v.get_type() == Variant::BOOL) {
		r_value = v;
		return true;
	}
	if (v.get_type() == Variant::INT) {
		r_value = (int64_t)v != 0;
		return true;
	}
	r_error = vformat("the option '%s' must be true or false", p_name);
	return false;
}

int edit_distance(const String &p_a, const String &p_b) {
	const int n = p_a.length();
	const int m = p_b.length();
	Vector<int> previous;
	Vector<int> current;
	previous.resize(m + 1);
	current.resize(m + 1);
	for (int j = 0; j <= m; j++) {
		previous.write[j] = j;
	}
	for (int i = 1; i <= n; i++) {
		current.write[0] = i;
		for (int j = 1; j <= m; j++) {
			const int cost = p_a[i - 1] == p_b[j - 1] ? 0 : 1;
			current.write[j] = MIN(MIN(previous[j] + 1, current[j - 1] + 1), previous[j - 1] + cost);
		}
		SWAP(previous, current);
	}
	return previous[m];
}

bool is_subsequence(const String &p_small, const String &p_big) {
	int i = 0;
	for (int j = 0; j < p_big.length() && i < p_small.length(); j++) {
		if (p_small[i] == p_big[j]) {
			i++;
		}
	}
	return i == p_small.length();
}

class Builder {
	struct Anchor {
		Variant value;
	};

	const SyntaxStream &stream;
	const ParseOptions &options;
	HashMap<String, Anchor> anchors;
	Vector<String> anchor_names;
	Vector<String> in_progress;
	// Values that aliases have expanded to so far in this document.
	int64_t alias_values = 0;
	// How many values an anchor holds, worked out the first time an alias uses it.
	HashMap<String, int64_t> weights;

public:
	bool failed = false;
	String error_message;
	int error_line = 0;
	int error_column = 0;

	Builder(const SyntaxStream &p_stream, const ParseOptions &p_options) :
			stream(p_stream), options(p_options) {}

	void start_document() {
		anchors.clear();
		anchor_names.clear();
		in_progress.clear();
		weights.clear();
		alias_values = 0;
	}

	bool fail(int p_line, int p_column, const String &p_message) {
		if (!failed) {
			failed = true;
			error_message = p_message;
			error_line = p_line;
			error_column = p_column;
		}
		return false;
	}
	bool fail_at(const SyntaxNode &p_node, const String &p_message) { return fail(p_node.line, p_node.column, p_message); }
	bool fail_at_tag(const SyntaxNode &p_node, const String &p_message) { return fail(p_node.tag_line, p_node.tag_column, p_message); }

	static String describe(const SyntaxNode &p_node) {
		switch (p_node.kind) {
			case SyntaxNode::SEQUENCE:
				return "a list";
			case SyntaxNode::MAPPING:
				return "a mapping";
			case SyntaxNode::ALIAS:
				return "an alias";
			default:
				return "a plain value";
		}
	}

	String suggest_alias(const String &p_name) const {
		String best;
		int best_score = 1 << 30;
		for (const String &candidate : anchor_names) {
			int score = -1;
			if (is_subsequence(p_name, candidate) || is_subsequence(candidate, p_name)) {
				score = Math::abs(candidate.length() - p_name.length());
			} else {
				const int d = edit_distance(p_name.to_lower(), candidate.to_lower());
				if (d <= MAX(2, p_name.length() / 3)) {
					score = d;
				}
			}
			if (score >= 0 && score < best_score) {
				best_score = score;
				best = candidate;
			}
		}
		return best;
	}

	bool build(int p_index, Variant &r_value) {
		const SyntaxNode &node = stream.nodes[p_index];
		if (node.kind == SyntaxNode::ALIAS) {
			return build_alias(node, r_value);
		}
		if (node.has_anchor) {
			in_progress.push_back(node.anchor);
		}
		Variant value;
		const bool ok = build_node(node, value);
		if (node.has_anchor) {
			in_progress.resize(in_progress.size() - 1);
		}
		if (!ok) {
			return false;
		}
		if (node.has_anchor) {
			Anchor anchor;
			anchor.value = value;
			if (!anchors.has(node.anchor)) {
				anchor_names.push_back(node.anchor);
			}
			anchors[node.anchor] = anchor;
			weights.erase(node.anchor);
		}
		r_value = value;
		return true;
	}

private:
	static int64_t count_values(const Variant &p_value, int p_depth = 0) {
		if (p_depth > MAX_DEPTH_LIMIT + 8) {
			return 1;
		}
		int64_t total = 1;
		if (p_value.get_type() == Variant::ARRAY) {
			const Array a = p_value;
			for (int i = 0; i < a.size(); i++) {
				total += count_values(a[i], p_depth + 1);
				if (total > (int64_t(1) << 60)) {
					return total;
				}
			}
		} else if (p_value.get_type() == Variant::DICTIONARY) {
			const Dictionary d = p_value;
			const Array keys = d.keys();
			for (int i = 0; i < keys.size(); i++) {
				total += count_values(keys[i], p_depth + 1) + count_values(d[keys[i]], p_depth + 1);
				if (total > (int64_t(1) << 60)) {
					return total;
				}
			}
		}
		return total;
	}

	int64_t weight_of(const String &p_name, const Variant &p_value) {
		const int64_t *known = weights.getptr(p_name);
		if (known) {
			return *known;
		}
		const int64_t w = count_values(p_value);
		weights[p_name] = w;
		return w;
	}

	bool build_alias(const SyntaxNode &p_node, Variant &r_value) {
		if (p_node.has_anchor || !p_node.tag.is_empty()) {
			return fail_at(p_node, "an alias can't have an anchor or a tag of its own");
		}
		for (const String &name : in_progress) {
			if (name == p_node.text) {
				return fail_at(p_node, vformat("the alias '*%s' points at a value that contains it (a value can't contain itself)", p_node.text));
			}
		}
		const Anchor *anchor = anchors.getptr(p_node.text);
		if (!anchor) {
			const String suggestion = suggest_alias(p_node.text);
			if (!suggestion.is_empty()) {
				return fail_at(p_node, vformat("unknown alias '*%s' (did you mean '*%s'?)", p_node.text, suggestion));
			}
			return fail_at(p_node, vformat("unknown alias '*%s' (no value with the anchor '&%s' appears before it)", p_node.text, p_node.text));
		}
		const int64_t weight = weight_of(p_node.text, anchor->value);
		alias_values += weight;
		if (alias_values > options.max_alias_expansion) {
			return fail_at(p_node, vformat("the aliases expand to more than max_alias_expansion (%d) values; this looks like an alias bomb (raise the option if it is intended)", options.max_alias_expansion));
		}
		const Variant::Type type = anchor->value.get_type();
		if (type == Variant::ARRAY || type == Variant::DICTIONARY) {
			r_value = anchor->value.duplicate(true);
		} else {
			r_value = anchor->value;
		}
		return true;
	}

	// ---- scalars ----

	bool build_plain_scalar(const SyntaxNode &p_node, Variant &r_value) {
		const String &text = p_node.text;
		if (options.schema == SCHEMA_FAILSAFE) {
			r_value = text;
			return true;
		}
		const bool empty_node = text.is_empty();
		ScalarValue v;
		if (options.schema == SCHEMA_JSON) {
			if (empty_node) {
				r_value = Variant();
				return true;
			}
			v = classify_json(text);
			if (v.kind == SCALAR_STRING) {
				return fail_at(p_node, vformat("the plain value '%s' is not allowed by the json schema (only null, true, false and numbers may be written without quotes; put text in quotes)", text.left(40)));
			}
		} else {
			v = classify_core(text);
		}
		switch (v.kind) {
			case SCALAR_NULL:
				r_value = Variant();
				break;
			case SCALAR_BOOL:
				r_value = v.bool_value;
				break;
			case SCALAR_INT:
				if (v.overflow) {
					return fail_at(p_node, vformat("the integer %s doesn't fit into 64 bits (write it in quotes to keep it as text, or as a float with a '.0')", text.left(40)));
				}
				r_value = v.int_value;
				break;
			case SCALAR_FLOAT:
				r_value = v.float_value;
				break;
			default:
				r_value = text;
				break;
		}
		return true;
	}

	bool build_scalar_with_yaml_tag(const SyntaxNode &p_node, const String &p_suffix, Variant &r_value) {
		const String &text = p_node.text;
		if (p_suffix == "str") {
			r_value = text;
			return true;
		}
		if (p_suffix == "timestamp") {
			r_value = text;
			return true;
		}
		if (p_suffix == "int") {
			int64_t value;
			bool overflow;
			if (!read_int(text, value, overflow)) {
				return fail_at_tag(p_node, vformat("'%s' can't be read as !!int", text.left(40)));
			}
			if (overflow) {
				return fail_at_tag(p_node, vformat("the integer %s doesn't fit into 64 bits", text.left(40)));
			}
			r_value = value;
			return true;
		}
		if (p_suffix == "float") {
			double value;
			int64_t int_value;
			bool overflow;
			if (read_float(text, value)) {
				r_value = value;
				return true;
			}
			if (read_int(text, int_value, overflow) && !overflow) {
				r_value = (double)int_value;
				return true;
			}
			return fail_at_tag(p_node, vformat("'%s' can't be read as !!float", text.left(40)));
		}
		if (p_suffix == "bool") {
			bool value;
			if (!read_bool(text, value)) {
				return fail_at_tag(p_node, vformat("'%s' can't be read as !!bool (use true or false)", text.left(40)));
			}
			r_value = value;
			return true;
		}
		if (p_suffix == "null") {
			if (!read_null(text)) {
				return fail_at_tag(p_node, vformat("'%s' can't be read as !!null", text.left(40)));
			}
			r_value = Variant();
			return true;
		}
		if (p_suffix == "binary") {
			String compact;
			for (int i = 0; i < text.length(); i++) {
				const char32_t c = text[i];
				if (c != ' ' && c != '\t' && c != '\n') {
					compact += c;
				}
			}
			while (compact.length() % 4 != 0) {
				compact += '=';
			}
			const CharString ascii = compact.ascii(true);
			if (ascii.length() != compact.length()) {
				return fail_at_tag(p_node, "the !!binary value is not valid base64 (it has characters that base64 doesn't use)");
			}
			PackedByteArray bytes;
			bytes.resize(compact.length() / 4 * 3 + 3);
			size_t written = 0;
			if (compact.length() > 0) {
				const Error err = CryptoCore::b64_decode(bytes.ptrw(), bytes.size(), &written, (const uint8_t *)ascii.get_data(), ascii.length());
				if (err != OK) {
					return fail_at_tag(p_node, "the !!binary value is not valid base64");
				}
			}
			bytes.resize(written);
			r_value = bytes;
			return true;
		}
		return fail_at_tag(p_node, vformat("the tag !!%s needs a %s, not a text value", p_suffix, p_suffix == "seq" || p_suffix == "omap" || p_suffix == "pairs" ? "list" : "mapping"));
	}

	bool build_scalar(const SyntaxNode &p_node, Variant &r_value) {
		if (p_node.style != SyntaxNode::STYLE_PLAIN) {
			r_value = p_node.text;
			return true;
		}
		if (p_node.tag == "!") {
			r_value = p_node.text;
			return true;
		}
		return build_plain_scalar(p_node, r_value);
	}

	// ---- collections ----

	bool build_sequence(const SyntaxNode &p_node, Variant &r_value) {
		Array array;
		array.resize(p_node.children.size());
		for (uint32_t i = 0; i < p_node.children.size(); i++) {
			Variant item;
			if (!build(p_node.children[i], item)) {
				return false;
			}
			array[i] = item;
		}
		r_value = array;
		return true;
	}

	static String key_text(const Variant &p_key) {
		if (p_key.get_type() == Variant::STRING) {
			return p_key;
		}
		return String(p_key);
	}

	bool is_merge_key(const SyntaxNode &p_key) const {
		return options.merge_keys && p_key.kind == SyntaxNode::SCALAR && p_key.style == SyntaxNode::STYLE_PLAIN && p_key.tag.is_empty() && p_key.text == "<<";
	}

	bool build_mapping(const SyntaxNode &p_node, Variant &r_value) {
		Dictionary own;
		Dictionary first_line;
		Dictionary merged;
		bool has_merge = false;
		for (uint32_t i = 0; i + 1 < p_node.children.size(); i += 2) {
			const SyntaxNode &key_node = stream.nodes[p_node.children[i]];
			const SyntaxNode &value_node = stream.nodes[p_node.children[i + 1]];
			if (is_merge_key(key_node)) {
				Variant source;
				if (!build(p_node.children[i + 1], source)) {
					return false;
				}
				has_merge = true;
				if (source.get_type() == Variant::DICTIONARY) {
					merge_in(merged, source);
				} else if (source.get_type() == Variant::ARRAY) {
					const Array list = source;
					for (int k = 0; k < list.size(); k++) {
						if (list[k].get_type() != Variant::DICTIONARY) {
							return fail_at(value_node, "the merge key '<<' needs a mapping or a list of mappings");
						}
						merge_in(merged, list[k]);
					}
				} else {
					return fail_at(value_node, "the merge key '<<' needs a mapping or a list of mappings");
				}
				continue;
			}
			Variant key;
			if (!build(p_node.children[i], key)) {
				return false;
			}
			if (!options.allow_duplicate_keys) {
				if (own.has(key)) {
					return fail_at(key_node, vformat("duplicate key '%s' (first defined on line %d)", key_text(key), (int)first_line[key]));
				}
				first_line[key] = key_node.line;
			}
			Variant value;
			if (!build(p_node.children[i + 1], value)) {
				return false;
			}
			own[key] = value;
		}
		if (has_merge) {
			const Array keys = own.keys();
			for (int i = 0; i < keys.size(); i++) {
				merged[keys[i]] = own[keys[i]];
			}
			r_value = merged;
		} else {
			r_value = own;
		}
		return true;
	}

	static void merge_in(Dictionary &r_target, const Dictionary &p_source) {
		const Array keys = p_source.keys();
		for (int i = 0; i < keys.size(); i++) {
			if (!r_target.has(keys[i])) {
				r_target[keys[i]] = p_source[keys[i]];
			}
		}
	}

	// ---- tags ----

	bool build_collection_with_yaml_tag(const SyntaxNode &p_node, const String &p_suffix, Variant &r_value) {
		if (p_suffix == "seq") {
			if (p_node.kind != SyntaxNode::SEQUENCE) {
				return fail_at_tag(p_node, "the tag !!seq needs a list");
			}
			return build_sequence(p_node, r_value);
		}
		if (p_suffix == "map") {
			if (p_node.kind != SyntaxNode::MAPPING) {
				return fail_at_tag(p_node, "the tag !!map needs a mapping");
			}
			return build_mapping(p_node, r_value);
		}
		if (p_suffix == "set") {
			if (p_node.kind != SyntaxNode::MAPPING) {
				return fail_at_tag(p_node, "the tag !!set needs a mapping of keys (such as {a, b})");
			}
			Variant mapping;
			if (!build_mapping(p_node, mapping)) {
				return false;
			}
			Dictionary set = mapping;
			const Array keys = set.keys();
			for (int i = 0; i < keys.size(); i++) {
				if (set[keys[i]].get_type() != Variant::NIL) {
					return fail_at_tag(p_node, "the entries of a !!set can't have values");
				}
			}
			r_value = set;
			return true;
		}
		if (p_suffix == "omap" || p_suffix == "pairs") {
			if (p_node.kind != SyntaxNode::SEQUENCE) {
				return fail_at_tag(p_node, vformat("the tag !!%s needs a list of one-entry mappings", p_suffix));
			}
			Variant list;
			if (!build_sequence(p_node, list)) {
				return false;
			}
			const Array items = list;
			Dictionary seen;
			for (int i = 0; i < items.size(); i++) {
				if (items[i].get_type() != Variant::DICTIONARY || Dictionary(items[i]).size() != 1) {
					return fail_at(stream.nodes[p_node.children[i]], vformat("each item of a !!%s must be a one-entry mapping such as {key: value}", p_suffix));
				}
				if (p_suffix == "omap") {
					const Variant key = Dictionary(items[i]).keys()[0];
					if (seen.has(key)) {
						return fail_at_tag(p_node, vformat("the key '%s' appears twice in this !!omap", key_text(key)));
					}
					seen[key] = true;
				}
			}
			r_value = items;
			return true;
		}
		return fail_at_tag(p_node, vformat("the tag !!%s needs a text value, not %s", p_suffix, describe(p_node)));
	}

	bool read_numbers(const SyntaxNode &p_node, const String &p_tag, int p_count, bool p_integers, double *r_out) {
		if (p_node.kind != SyntaxNode::SEQUENCE || (int)p_node.children.size() != p_count) {
			return fail_at_tag(p_node, vformat("%s needs a list of %d %s, for example %s [%s]", p_tag, p_count, p_integers ? "integers" : "numbers", p_tag, p_count == 2 ? "1, 2" : (p_count == 3 ? "1, 2, 3" : "1, 2, 3, 4")));
		}
		for (int i = 0; i < p_count; i++) {
			Variant item;
			if (!build(p_node.children[i], item)) {
				return false;
			}
			if (item.get_type() == Variant::INT) {
				r_out[i] = (int64_t)item;
			} else if (item.get_type() == Variant::FLOAT && !p_integers) {
				r_out[i] = (double)item;
			} else {
				return fail_at_tag(p_node, vformat("%s needs %s, but item %d is not one", p_tag, p_integers ? "integers" : "numbers", i + 1));
			}
		}
		return true;
	}

	static bool is_godot_tag(const String &p_tag) {
		static const char *names[] = { "!Vector2", "!Vector2i", "!Vector3", "!Vector3i", "!Vector4", "!Vector4i", "!Rect2", "!Rect2i", "!Color", "!Res", "!NodePath", "!StringName", nullptr };
		for (int i = 0; names[i]; i++) {
			if (p_tag == names[i]) {
				return true;
			}
		}
		return false;
	}

	bool read_text_value(const SyntaxNode &p_node, const String &p_tag, String &r_text) {
		if (p_node.kind != SyntaxNode::SCALAR) {
			return fail_at_tag(p_node, vformat("%s needs a text value, not %s", p_tag, describe(p_node)));
		}
		r_text = p_node.text;
		return true;
	}

	bool build_godot_tag(const SyntaxNode &p_node, Variant &r_value) {
		const String &tag = p_node.tag;
		double n[4] = { 0, 0, 0, 0 };
		if (tag == "!Vector2") {
			if (!read_numbers(p_node, tag, 2, false, n)) {
				return false;
			}
			r_value = Vector2(n[0], n[1]);
		} else if (tag == "!Vector2i") {
			if (!read_numbers(p_node, tag, 2, true, n)) {
				return false;
			}
			r_value = Vector2i((int32_t)n[0], (int32_t)n[1]);
		} else if (tag == "!Vector3") {
			if (!read_numbers(p_node, tag, 3, false, n)) {
				return false;
			}
			r_value = Vector3(n[0], n[1], n[2]);
		} else if (tag == "!Vector3i") {
			if (!read_numbers(p_node, tag, 3, true, n)) {
				return false;
			}
			r_value = Vector3i((int32_t)n[0], (int32_t)n[1], (int32_t)n[2]);
		} else if (tag == "!Vector4") {
			if (!read_numbers(p_node, tag, 4, false, n)) {
				return false;
			}
			r_value = Vector4(n[0], n[1], n[2], n[3]);
		} else if (tag == "!Vector4i") {
			if (!read_numbers(p_node, tag, 4, true, n)) {
				return false;
			}
			r_value = Vector4i((int32_t)n[0], (int32_t)n[1], (int32_t)n[2], (int32_t)n[3]);
		} else if (tag == "!Rect2") {
			if (!read_numbers(p_node, tag, 4, false, n)) {
				return false;
			}
			r_value = Rect2(n[0], n[1], n[2], n[3]);
		} else if (tag == "!Rect2i") {
			if (!read_numbers(p_node, tag, 4, true, n)) {
				return false;
			}
			r_value = Rect2i((int32_t)n[0], (int32_t)n[1], (int32_t)n[2], (int32_t)n[3]);
		} else if (tag == "!Color") {
			return build_color(p_node, r_value);
		} else if (tag == "!Res") {
			String path;
			if (!read_text_value(p_node, tag, path)) {
				return false;
			}
			return load_resource(p_node, path, r_value);
		} else if (tag == "!NodePath") {
			String text;
			if (!read_text_value(p_node, tag, text)) {
				return false;
			}
			r_value = NodePath(text);
		} else {
			String text;
			if (!read_text_value(p_node, tag, text)) {
				return false;
			}
			r_value = StringName(text);
		}
		return true;
	}

	bool build_color(const SyntaxNode &p_node, Variant &r_value) {
		if (p_node.kind == SyntaxNode::SEQUENCE) {
			const int count = p_node.children.size();
			if (count != 3 && count != 4) {
				return fail_at_tag(p_node, "!Color needs a list of 3 or 4 numbers (red, green, blue, alpha), a hex text such as \"#e8643c\", or a colour name");
			}
			double n[4] = { 0, 0, 0, 1 };
			if (!read_numbers(p_node, "!Color", count, false, n)) {
				return false;
			}
			r_value = Color(n[0], n[1], n[2], n[3]);
			return true;
		}
		String text;
		if (!read_text_value(p_node, "!Color", text)) {
			return false;
		}
		if (Color::html_is_valid(text)) {
			r_value = Color::html(text);
			return true;
		}
		if (Color::find_named_color(text) >= 0) {
			r_value = Color::named(text);
			return true;
		}
		return fail_at_tag(p_node, vformat("'%s' is not a colour (use a hex text such as \"#e8643c\", a colour name such as red, or [r, g, b, a])", text.left(40)));
	}

	bool load_resource(const SyntaxNode &p_node, const String &p_path, Variant &r_value) {
		bool allowed = p_path.begins_with("res://") || p_path.begins_with("uid://");
		if (allowed) {
			const PackedStringArray parts = p_path.split("/");
			for (const String &part : parts) {
				if (part == "..") {
					allowed = false;
				}
			}
		}
		if (!allowed) {
			return fail_at_tag(p_node, vformat("!Res can only load project resources (paths that start with res:// or uid:// and don't contain '..'), not '%s'", p_path.left(60)));
		}
		Error err = OK;
		Ref<Resource> resource = ResourceLoader::load(p_path, "", ResourceFormatLoader::CACHE_MODE_REUSE, &err);
		if (resource.is_null()) {
			return fail_at_tag(p_node, vformat("could not load the resource '%s'", p_path));
		}
		r_value = resource;
		return true;
	}

	static String suffix_of_yaml_tag(const String &p_tag) {
		return p_tag.substr(String(YAML_TAG_PREFIX).length());
	}

	bool build_node(const SyntaxNode &p_node, Variant &r_value) {
		const String &tag = p_node.tag;
		bool wrap = false;
		if (!tag.is_empty() && tag != "!") {
			if (tag.begins_with(YAML_TAG_PREFIX)) {
				const String suffix = suffix_of_yaml_tag(tag);
				const bool scalar_tag = suffix == "str" || suffix == "int" || suffix == "float" || suffix == "bool" || suffix == "null" || suffix == "binary" || suffix == "timestamp";
				const bool collection_tag = suffix == "seq" || suffix == "map" || suffix == "set" || suffix == "omap" || suffix == "pairs";
				if (scalar_tag) {
					if (p_node.kind != SyntaxNode::SCALAR) {
						return fail_at_tag(p_node, vformat("the tag !!%s needs a text value, not %s", suffix, describe(p_node)));
					}
					return build_scalar_with_yaml_tag(p_node, suffix, r_value);
				}
				if (collection_tag) {
					if (p_node.kind == SyntaxNode::SCALAR) {
						// An empty node stands for an empty collection.
						if (p_node.text.is_empty() && p_node.style == SyntaxNode::STYLE_PLAIN) {
							if (suffix == "set" || suffix == "map") {
								r_value = Dictionary();
							} else {
								r_value = Array();
							}
							return true;
						}
						return fail_at_tag(p_node, vformat("the tag !!%s needs a %s, not a text value", suffix, suffix == "seq" || suffix == "omap" || suffix == "pairs" ? "list" : "mapping"));
					}
					return build_collection_with_yaml_tag(p_node, suffix, r_value);
				}
				// Other tags in the yaml.org namespace (such as !!python/...) are read as if untagged.
			} else if (options.godot_tags && is_godot_tag(tag)) {
				return build_godot_tag(p_node, r_value);
			} else {
				switch (options.unknown_tags) {
					case UNKNOWN_TAGS_ERROR:
						return fail_at_tag(p_node, vformat("unknown tag '%s' (turn on godot_tags for Godot types, or set unknown_tags to ignore or wrap)", tag));
					case UNKNOWN_TAGS_WRAP:
						wrap = true;
						break;
					default:
						break;
				}
			}
		}
		Variant value;
		switch (p_node.kind) {
			case SyntaxNode::SCALAR:
				if (!build_scalar(p_node, value)) {
					return false;
				}
				break;
			case SyntaxNode::SEQUENCE:
				if (!build_sequence(p_node, value)) {
					return false;
				}
				break;
			default:
				if (!build_mapping(p_node, value)) {
					return false;
				}
				break;
		}
		if (wrap) {
			Dictionary wrapped;
			wrapped["__tag"] = tag;
			wrapped["value"] = value;
			r_value = wrapped;
		} else {
			r_value = value;
		}
		return true;
	}
};

} // namespace

bool ParseOptions::from_dictionary(const Dictionary &p_options, String &r_error) {
	if (p_options.has("schema")) {
		const Variant v = p_options["schema"];
		const String name = v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String();
		if (name == "core") {
			schema = SCHEMA_CORE;
		} else if (name == "json") {
			schema = SCHEMA_JSON;
		} else if (name == "failsafe") {
			schema = SCHEMA_FAILSAFE;
		} else {
			r_error = "the option 'schema' must be \"core\", \"json\" or \"failsafe\"";
			return false;
		}
	}
	if (!read_option_bool(p_options, "allow_duplicate_keys", allow_duplicate_keys, r_error) ||
			!read_option_bool(p_options, "merge_keys", merge_keys, r_error) ||
			!read_option_bool(p_options, "godot_tags", godot_tags, r_error)) {
		return false;
	}
	if (p_options.has("unknown_tags")) {
		const Variant v = p_options["unknown_tags"];
		const String name = v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String();
		if (name == "ignore") {
			unknown_tags = UNKNOWN_TAGS_IGNORE;
		} else if (name == "wrap") {
			unknown_tags = UNKNOWN_TAGS_WRAP;
		} else if (name == "error") {
			unknown_tags = UNKNOWN_TAGS_ERROR;
		} else {
			r_error = "the option 'unknown_tags' must be \"ignore\", \"wrap\" or \"error\"";
			return false;
		}
	}
	if (p_options.has("max_depth")) {
		const Variant v = p_options["max_depth"];
		if (v.get_type() != Variant::INT || (int64_t)v < 1) {
			r_error = "the option 'max_depth' must be an integer of at least 1";
			return false;
		}
		max_depth = (int)MIN((int64_t)v, (int64_t)MAX_DEPTH_LIMIT);
	}
	if (p_options.has("max_alias_expansion")) {
		const Variant v = p_options["max_alias_expansion"];
		if (v.get_type() != Variant::INT || (int64_t)v < 0) {
			r_error = "the option 'max_alias_expansion' must be an integer of at least 0";
			return false;
		}
		max_alias_expansion = v;
	}
	if (p_options.has("source_path")) {
		const Variant v = p_options["source_path"];
		if (v.get_type() != Variant::STRING && v.get_type() != Variant::STRING_NAME) {
			r_error = "the option 'source_path' must be a String";
			return false;
		}
		source_path = v;
	}
	return true;
}

Dictionary ParseOptions::to_dictionary() const {
	Dictionary d;
	d["schema"] = schema == SCHEMA_CORE ? "core" : (schema == SCHEMA_JSON ? "json" : "failsafe");
	d["allow_duplicate_keys"] = allow_duplicate_keys;
	d["merge_keys"] = merge_keys;
	d["godot_tags"] = godot_tags;
	d["unknown_tags"] = unknown_tags == UNKNOWN_TAGS_IGNORE ? "ignore" : (unknown_tags == UNKNOWN_TAGS_WRAP ? "wrap" : "error");
	d["max_depth"] = max_depth;
	d["max_alias_expansion"] = max_alias_expansion;
	if (!source_path.is_empty()) {
		d["source_path"] = source_path;
	}
	return d;
}

String format_error(const String &p_source_path, int p_line, int p_column, const String &p_message) {
	String prefix;
	if (!p_source_path.is_empty()) {
		prefix = p_source_path + ":";
	}
	if (p_line > 0) {
		prefix += itos(p_line) + ":";
		if (p_column > 0) {
			prefix += itos(p_column) + ":";
		}
	}
	if (prefix.is_empty()) {
		return p_message;
	}
	return prefix + " " + p_message;
}

void parse(const String &p_text, const ParseOptions &p_options, ParseOutput &r_output) {
	r_output = ParseOutput();
	ParseOptions options = p_options;
	options.max_depth = CLAMP(options.max_depth, 1, MAX_DEPTH_LIMIT);

	SyntaxStream stream;
	SyntaxError syntax_error;
	if (!parse_syntax(p_text, options.max_depth, stream, syntax_error)) {
		r_output.ok = false;
		r_output.error_message = syntax_error.message;
		r_output.error_line = syntax_error.line;
		r_output.error_column = syntax_error.column;
		return;
	}
	Builder builder(stream, options);
	for (uint32_t i = 0; i < stream.roots.size(); i++) {
		builder.start_document();
		Variant value;
		if (!builder.build(stream.roots[i], value)) {
			r_output.ok = false;
			r_output.documents = Array();
			r_output.error_message = builder.error_message;
			r_output.error_line = builder.error_line;
			r_output.error_column = builder.error_column;
			return;
		}
		r_output.documents.push_back(value);
	}
}

} // namespace YAMLImpl
