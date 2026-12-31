/**************************************************************************/
/*  gdscript_string_obfuscator.cpp                                        */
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

#include "gdscript_string_obfuscator.h"

#include "../gdscript_analyzer.h"
#include "../gdscript_parser.h"
#include "../gdscript_string_codec.h"
#include "../gdscript_tokenizer.h"

#include "core/templates/hash_set.h"

using GDP = GDScriptParser;

namespace {

// A string literal this short gains nothing (and costs a decode at run time).
constexpr int MIN_LENGTH = 3;
constexpr int MAX_ANALYZER_ROUNDS = 6;

struct Position {
	int line = 0;
	int column = 0;
};

bool _before_or_equal(int p_line_a, int p_column_a, int p_line_b, int p_column_b) {
	return p_line_a < p_line_b || (p_line_a == p_line_b && p_column_a <= p_column_b);
}

struct ObfRange {
	int start_line = 0;
	int start_column = 0;
	int end_line = 0;
	int end_column = 0;

	bool valid() const {
		return start_line > 0 && _before_or_equal(start_line, start_column, end_line, end_column);
	}
	bool contains(const ObfRange &p_inner) const {
		return valid() && _before_or_equal(start_line, start_column, p_inner.start_line, p_inner.start_column) && _before_or_equal(p_inner.end_line, p_inner.end_column, end_line, end_column);
	}
};

ObfRange _obf_range_of(const GDP::Node *p_node) {
	return { p_node->start_line, p_node->start_column, p_node->end_line, p_node->end_column };
}

struct ObfForbiddenRange {
	ObfRange range;
	const char *reason = "";
};

// Calls that look something up by a name given as a string. Scrambling those strings would give
// the same value at run time, but they are the strings the engine and the editor read "by value"
// (methods, properties, signals, nodes, translation keys, animations, input actions, groups),
// so they stay readable on purpose. Returns how many of the first arguments are such names
// (0: not a lookup call). Arguments after those are data (`set("hp", "full")`: only "hp" is a name).
// When in doubt, a literal is left alone and reported.
int _name_lookup_arguments(const StringName &p_name) {
	struct Lookup {
		const char *name;
		int arguments;
	};
	static const Lookup lookups[] = {
		{ "call", 1 }, { "callv", 1 }, { "call_deferred", 1 }, { "call_group", 2 }, { "call_group_flags", 3 }, { "notify_group", 1 },
		{ "get", 1 }, { "set", 1 }, { "get_indexed", 1 }, { "set_indexed", 1 }, { "set_deferred", 1 },
		{ "has_method", 1 }, { "has_signal", 1 }, { "has_user_signal", 1 }, { "add_user_signal", 1 }, { "emit_signal", 1 },
		{ "connect", 1 }, { "disconnect", 1 }, { "is_connected", 1 }, { "get_signal_connection_list", 1 },
		{ "get_node", 1 }, { "get_node_or_null", 1 }, { "has_node", 1 }, { "find_child", 2 }, { "find_children", 2 },
		{ "get_node_and_resource", 1 }, { "tr", 2 }, { "tr_n", 2 }, { "atr", 2 }, { "atr_n", 2 },
		{ "play", 1 }, { "play_backwards", 1 }, { "queue", 1 }, { "has_animation", 1 }, { "get_animation", 1 },
		{ "is_action_pressed", 1 }, { "is_action_just_pressed", 1 }, { "is_action_just_released", 1 },
		{ "get_action_strength", 1 }, { "get_action_raw_strength", 1 }, { "get_axis", 2 }, { "get_vector", 4 },
		{ "action_press", 1 }, { "action_release", 1 }, { "has_action", 1 },
		{ "add_to_group", 1 }, { "remove_from_group", 1 }, { "is_in_group", 1 }, { "get_nodes_in_group", 1 },
		{ "get_first_node_in_group", 1 }, { "Callable", 2 }, { "Signal", 2 },
		{ "has_meta", 1 }, { "get_meta", 1 }, { "set_meta", 1 }, { "remove_meta", 1 },
		{ "change_scene_to_file", 1 }, { "has_theme_color", 2 }, { "get_theme_color", 2 }, { "get_theme_font", 2 },
		{ "get_theme_icon", 2 }, { "get_theme_stylebox", 2 }, { "get_theme_constant", 2 }, { "get_theme_font_size", 2 },
		{ "has_theme_stylebox", 2 }, { "has_theme_icon", 2 },
		{ nullptr, 0 }
	};
	const String name = p_name;
	for (int i = 0; lookups[i].name != nullptr; i++) {
		if (name == lookups[i].name) {
			return lookups[i].arguments;
		}
	}
	return 0;
}

String _preview(const String &p_value) {
	String text = p_value.replace("\n", "\\n").replace("\t", "\\t");
	if (text.length() > 40) {
		text = text.left(37) + "...";
	}
	return "\"" + text + "\"";
}

bool _is_string_kind(Variant::Type p_type) {
	return p_type == Variant::STRING || p_type == Variant::STRING_NAME || p_type == Variant::NODE_PATH;
}

// The text at the position the parser reports must tokenize to exactly one literal with exactly
// the value the parser stored. Anything else (a position the parser did not fill in correctly,
// a prefix we did not expect) means: leave this literal alone.
bool _verify_literal(const String &p_line_text, const GDP::LiteralNode *p_literal) {
	if (p_literal->start_line != p_literal->end_line) {
		return false;
	}
	const int start = p_literal->start_column - 1;
	const int len = p_literal->end_column - p_literal->start_column;
	if (start < 0 || len < 2 || start + len > p_line_text.length()) {
		return false;
	}
	const String slice = p_line_text.substr(start, len);

	GDScriptTokenizerText tokenizer;
	tokenizer.set_source_code(slice);
	GDScriptTokenizer::Token token = tokenizer.scan();
	if (token.type != GDScriptTokenizer::Token::LITERAL || token.literal.get_type() != p_literal->value.get_type()) {
		return false;
	}
	if (String(token.literal) != String(p_literal->value)) {
		return false;
	}
	for (int i = 0; i < 4; i++) {
		token = tokenizer.scan();
		if (token.type == GDScriptTokenizer::Token::TK_EOF) {
			return true;
		}
		if (token.type != GDScriptTokenizer::Token::NEWLINE) {
			return false;
		}
	}
	return false;
}

struct Edit {
	int line = 0;
	int start_column = 0;
	int end_column = 0;
	String new_text;
};

struct EditOrder {
	bool operator()(const Edit &p_a, const Edit &p_b) const {
		if (p_a.line != p_b.line) {
			return p_a.line > p_b.line;
		}
		return p_a.start_column > p_b.start_column;
	}
};

String _apply_edits(const Vector<String> &p_lines, Vector<Edit> p_edits) {
	p_edits.sort_custom<EditOrder>();
	Vector<String> lines = p_lines;
	for (const Edit &edit : p_edits) {
		String &line_text = lines.write[edit.line - 1];
		line_text = line_text.substr(0, edit.start_column - 1) + edit.new_text + line_text.substr(edit.end_column - 1);
	}
	return String("\n").join(lines);
}

} // namespace

void GDScriptStringObfuscator::obfuscate(const String &p_path, const String &p_source, Result &r_result, String &r_skip_reason) {
	r_result = Result();
	r_result.source = p_source;
	r_skip_reason = String();

	// The helper names are reserved. (The local-name step makes names like `__gdnoa_l0`; those do not clash.)
	if (p_source.contains("__gdnoa_s") || p_source.contains("__gdnoa_n") || p_source.contains("__gdnoa_p")) {
		r_skip_reason = "the script already uses a reserved helper name (__gdnoa_s, __gdnoa_n or __gdnoa_p)";
		return;
	}

	GDP parser;
	if (parser.parse(p_source, p_path, false) != OK) {
		r_skip_reason = "the script has a parse error";
		return;
	}
	GDScriptAnalyzer analyzer(&parser);
	if (analyzer.analyze() != OK) {
		r_skip_reason = "the script has an analyzer error";
		return;
	}

	// Pass 1, over Godot's own flat node list: every string literal, and what tells us where a
	// literal may or may not be replaced.
	Vector<const GDP::LiteralNode *> literals;
	Vector<ObfRange> body_ranges; // Bodies of ordinary functions and lambdas.
	Vector<ObfRange> native_ranges; // Bodies of `@native` functions.
	Vector<ObfForbiddenRange> forbidden_ranges;
	HashSet<const void *> constant_context; // Literals the compiler needs to see as constants.
	HashSet<const void *> name_lookup; // Literals passed straight to a by-name lookup call.
	HashSet<const void *> bare_statement; // A string used as a statement (a comment).

	for (GDP::Node *node = parser.list; node != nullptr; node = node->next) {
		if (node->start_line == -1) {
			continue;
		}
		switch (node->type) {
			case GDP::Node::LITERAL: {
				const GDP::LiteralNode *literal = static_cast<const GDP::LiteralNode *>(node);
				if (_is_string_kind(literal->value.get_type())) {
					literals.push_back(literal);
				}
			} break;
			case GDP::Node::FUNCTION: {
				const GDP::FunctionNode *function = static_cast<const GDP::FunctionNode *>(node);
				if (function->body != nullptr && function->body->start_line > 0) {
					if (function->is_native_requested) {
						native_ranges.push_back(_obf_range_of(function->body));
					} else {
						body_ranges.push_back(_obf_range_of(function->body));
					}
				}
			} break;
			case GDP::Node::CONSTANT:
				forbidden_ranges.push_back({ _obf_range_of(node), "a constant declaration" });
				break;
			case GDP::Node::ANNOTATION: {
				forbidden_ranges.push_back({ _obf_range_of(node), "an annotation" });
				const GDP::AnnotationNode *annotation = static_cast<const GDP::AnnotationNode *>(node);
				for (const GDP::ExpressionNode *argument : annotation->arguments) {
					constant_context.insert(argument);
				}
			} break;
			case GDP::Node::PATTERN:
				forbidden_ranges.push_back({ _obf_range_of(node), "a match pattern" });
				break;
			case GDP::Node::PRELOAD: {
				forbidden_ranges.push_back({ _obf_range_of(node), "a preload() path" });
				constant_context.insert(static_cast<const GDP::PreloadNode *>(node)->path);
			} break;
			case GDP::Node::DICTIONARY: {
				const GDP::DictionaryNode *dictionary = static_cast<const GDP::DictionaryNode *>(node);
				if (dictionary->style == GDP::DictionaryNode::LUA_TABLE) {
					for (uint32_t i = 0; i < dictionary->elements.size(); i++) {
						constant_context.insert(dictionary->elements[i].key);
					}
				}
			} break;
			case GDP::Node::CALL: {
				const GDP::CallNode *call = static_cast<const GDP::CallNode *>(node);
				const int lookup_arguments = _name_lookup_arguments(call->function_name);
				for (int i = 0; i < lookup_arguments && i < int(call->arguments.size()); i++) {
					name_lookup.insert(call->arguments[i]);
				}
			} break;
			case GDP::Node::SUITE: {
				const GDP::SuiteNode *suite = static_cast<const GDP::SuiteNode *>(node);
				for (const GDP::Node *statement : suite->statements) {
					if (statement != nullptr && statement->type == GDP::Node::LITERAL) {
						bare_statement.insert(statement);
					}
				}
			} break;
			default:
				break;
		}
	}

	r_result.total_count = literals.size();
	r_result.kept_count = r_result.total_count;
	if (literals.is_empty()) {
		return;
	}

	const Vector<String> lines = p_source.split("\n", true);

	struct Candidate {
		Edit edit;
		int index = 0; // Into `literals`.
	};
	Vector<Candidate> candidates;

	auto keep = [&](const GDP::LiteralNode *p_literal, const String &p_reason) {
		r_result.kept_by_reason[p_reason] += 1;
		if (p_literal->value.operator String().length() >= MIN_LENGTH) {
			r_result.kept_report.push_back(vformat("line %d: kept readable (%s): %s", p_literal->start_line, p_reason, _preview(p_literal->value)));
		}
	};

	for (int i = 0; i < literals.size(); i++) {
		const GDP::LiteralNode *literal = literals[i];
		const ObfRange literal_range = _obf_range_of(literal);

		bool in_body = false;
		for (const ObfRange &body : body_ranges) {
			if (body.contains(literal_range)) {
				in_body = true;
				break;
			}
		}
		bool in_native = false;
		for (const ObfRange &native : native_ranges) {
			if (native.contains(literal_range)) {
				in_native = true;
				break;
			}
		}
		const char *forbidden_reason = nullptr;
		for (const ObfForbiddenRange &forbidden : forbidden_ranges) {
			if (forbidden.range.contains(literal_range)) {
				forbidden_reason = forbidden.reason;
				break;
			}
		}

		if (in_native) {
			keep(literal, "inside a @native function");
		} else if (!in_body) {
			keep(literal, "outside a function body (class-level code)");
		} else if (forbidden_reason != nullptr) {
			keep(literal, vformat("inside %s, which needs a constant", forbidden_reason));
		} else if (constant_context.has(literal)) {
			keep(literal, "needs a constant here (annotation, preload, Lua-style key)");
		} else if (bare_statement.has(literal)) {
			keep(literal, "a bare string used as a comment");
		} else if (name_lookup.has(literal)) {
			keep(literal, "passed to a call that looks something up by name");
		} else if (literal->value.operator String().length() < MIN_LENGTH) {
			r_result.kept_by_reason["shorter than 3 characters"] += 1;
		} else if (literal->start_line != literal->end_line) {
			keep(literal, "spans several lines");
		} else if (literal->start_line < 1 || literal->start_line > lines.size() || !_verify_literal(lines[literal->start_line - 1], literal)) {
			keep(literal, "could not be matched to the source text");
		} else {
			const String value = literal->value;
			// The salt only varies the output; derive it from the place so exports are reproducible.
			const uint8_t salt = uint8_t(vformat("%s:%d:%d", p_path, literal->start_line, literal->start_column).hash() & 0xFF);
			const String encoded = GDScriptStringCodec::encode(value, salt);
			String check;
			if (!GDScriptStringCodec::decode(encoded, check) || check != value) {
				keep(literal, "does not survive the round trip (unusual characters)");
				continue;
			}
			const char *helper = literal->value.get_type() == Variant::STRING_NAME ? "__gdnoa_n" : (literal->value.get_type() == Variant::NODE_PATH ? "__gdnoa_p" : "__gdnoa_s");
			Candidate candidate;
			candidate.index = i;
			candidate.edit.line = literal->start_line;
			candidate.edit.start_column = literal->start_column;
			candidate.edit.end_column = literal->end_column;
			candidate.edit.new_text = vformat("%s(\"%s\")", helper, encoded);
			candidates.push_back(candidate);
		}
	}

	// Let the analyzer judge the result. A replacement it rejects (a place that turned out to need
	// a constant, a type that no longer infers) is dropped and the script is checked again.
	String result_source;
	bool accepted = false;
	for (int round = 0; round < MAX_ANALYZER_ROUNDS && !candidates.is_empty(); round++) {
		Vector<Edit> edits;
		for (const Candidate &candidate : candidates) {
			edits.push_back(candidate.edit);
		}
		result_source = _apply_edits(lines, edits);

		GDP check_parser;
		if (check_parser.parse(result_source, p_path, false) == OK) {
			GDScriptAnalyzer check_analyzer(&check_parser);
			if (check_analyzer.analyze() == OK) {
				accepted = true;
				break;
			}
		}

		HashSet<int> bad_lines;
		for (const GDP::ParserError &error : check_parser.get_errors()) {
			for (int line = error.start_line; line <= MAX(error.start_line, error.end_line); line++) {
				bad_lines.insert(line);
			}
		}
		Vector<Candidate> remaining;
		for (const Candidate &candidate : candidates) {
			if (bad_lines.has(candidate.edit.line)) {
				const GDP::LiteralNode *literal = literals[candidate.index];
				keep(literal, "the analyzer did not accept the replacement");
			} else {
				remaining.push_back(candidate);
			}
		}
		if (remaining.size() == candidates.size()) {
			break; // The errors are not on any of our lines: nothing left to drop.
		}
		candidates = remaining;
	}

	if (!accepted) {
		// Either nothing was left to replace, or the analyzer would not take the script even after
		// dropping what it objected to: export the file exactly as it was.
		if (!candidates.is_empty()) {
			r_skip_reason = "the analyzer did not accept the changed script";
			r_result.kept_by_reason.clear();
			r_result.kept_by_reason["script left unchanged (the analyzer did not accept it)"] = r_result.total_count;
			r_result.kept_report.clear();
		}
		r_result.hidden_count = 0;
		r_result.kept_count = r_result.total_count;
		return;
	}

	r_result.source = result_source;
	r_result.hidden_count = candidates.size();
	r_result.kept_count = r_result.total_count - r_result.hidden_count;
}
