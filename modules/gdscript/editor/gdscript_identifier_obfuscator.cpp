/**************************************************************************/
/*  gdscript_identifier_obfuscator.cpp                                    */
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

#include "gdscript_identifier_obfuscator.h"

#include "../gdscript_analyzer.h"
#include "../gdscript_parser.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

using GDP = GDScriptParser;

namespace {

struct Occurrence {
	int start_line = 0;
	int start_column = 0;
	int end_line = 0;
	int end_column = 0;
};

struct Declaration {
	String original_name;
	Vector<Occurrence> occurrences;
};

bool _is_name_char(char32_t p_char) {
	return (p_char >= 'a' && p_char <= 'z') || (p_char >= 'A' && p_char <= 'Z') || (p_char >= '0' && p_char <= '9') || p_char == '_';
}

// Every bare word in the source, so a generated name can never collide with anything already
// there (a member, another local, a class, a keyword, even a word inside a string or comment:
// being overly cautious here costs nothing but a few skipped candidate names).
HashSet<String> _collect_existing_words(const String &p_source) {
	HashSet<String> words;
	String current;
	for (int i = 0; i < p_source.length(); i++) {
		char32_t c = p_source[i];
		if (_is_name_char(c)) {
			current += c;
		} else if (!current.is_empty()) {
			words.insert(current);
			current = String();
		}
	}
	if (!current.is_empty()) {
		words.insert(current);
	}
	return words;
}

String _make_unique_name(int &r_counter, const HashSet<String> &p_existing_words) {
	String candidate;
	do {
		candidate = "__gdnoa_l" + itos(r_counter);
		r_counter++;
	} while (p_existing_words.has(candidate));
	return candidate;
}

// Only the four kinds that can never be reached by a string: not local constants (GDScript
// allows `get`/`set` style lookups that a future, less conservative level might need a keep list
// for; this level promises it never needs one), not member variables, not class names.
bool _is_target_source(GDP::IdentifierNode::Source p_source) {
	switch (p_source) {
		case GDP::IdentifierNode::FUNCTION_PARAMETER:
		case GDP::IdentifierNode::LOCAL_VARIABLE:
		case GDP::IdentifierNode::LOCAL_ITERATOR:
		case GDP::IdentifierNode::LOCAL_BIND:
			return true;
		default:
			return false;
	}
}

} // namespace

void GDScriptIdentifierObfuscator::obfuscate(const String &p_path, const String &p_source, Result &r_result, String &r_skip_reason) {
	r_result = Result();
	r_result.source = p_source;
	r_skip_reason = String();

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

	// Pass 1: every declaration, keyed by the same pointer the analyzer itself uses to resolve a
	// reference back to its declaration (see `GDScriptAnalyzer::reduce_identifier`). A declaration
	// inside a function marked `@native` is left out on purpose: that function's body is translated
	// to native code from the file on disk by a separate step, untouched by this one, so renaming
	// its locals here would only make the two outputs name things differently for no benefit.
	HashMap<const void *, Declaration> declarations;
	Vector<const void *> declaration_order;

	for (GDP::Node *node = parser.list; node != nullptr; node = node->next) {
		if (node->start_line == -1 || node->type != GDP::Node::SUITE) {
			continue;
		}
		const GDP::SuiteNode *suite = static_cast<const GDP::SuiteNode *>(node);
		for (uint32_t i = 0; i < suite->locals.size(); i++) {
			const GDP::SuiteNode::Local &local = suite->locals[i];
			if (local.source_function != nullptr && local.source_function->is_native_requested) {
				continue;
			}

			const void *key = nullptr;
			const GDP::IdentifierNode *decl_id = nullptr;
			switch (local.type) {
				case GDP::SuiteNode::Local::VARIABLE:
					key = local.variable;
					decl_id = local.variable != nullptr ? local.variable->identifier : nullptr;
					break;
				case GDP::SuiteNode::Local::PARAMETER:
					key = local.parameter;
					decl_id = local.parameter != nullptr ? local.parameter->identifier : nullptr;
					break;
				case GDP::SuiteNode::Local::FOR_VARIABLE:
				case GDP::SuiteNode::Local::PATTERN_BIND:
					key = local.bind;
					decl_id = local.bind;
					break;
				default:
					break; // CONSTANT and UNDEFINED are not part of this level.
			}
			if (key == nullptr || decl_id == nullptr || decl_id->start_line == -1) {
				continue;
			}
			if (!declarations.has(key)) {
				Declaration decl;
				decl.original_name = decl_id->name;
				declarations[key] = decl;
				declaration_order.push_back(key);
			}
			declarations[key].occurrences.push_back({ decl_id->start_line, decl_id->start_column, decl_id->end_line, decl_id->end_column });
		}
	}

	if (declarations.is_empty()) {
		return; // Nothing in this file qualifies; leave it exactly as it was.
	}

	// Identifier nodes that are not references to a local, even though the parser (see
	// `GDScriptParser::parse_identifier`) tags every identifier whose name matches a local in scope
	// as that local: the attribute after a dot (`v.x += x`, `v.x` is not the parameter `x`), the
	// callee of `super.name()`, the key of a Lua-style dictionary (`{ name = 1 }` is the string
	// "name"), type names, and declarations (handled through their own declaration entry above).
	// Renaming any of them would change what the game does.
	HashSet<const void *> not_references;
	for (GDP::Node *node = parser.list; node != nullptr; node = node->next) {
		if (node->start_line == -1) {
			continue;
		}
		switch (node->type) {
			case GDP::Node::SUBSCRIPT: {
				const GDP::SubscriptNode *subscript = static_cast<const GDP::SubscriptNode *>(node);
				if (subscript->is_attribute) {
					not_references.insert(subscript->attribute);
				}
			} break;
			case GDP::Node::CALL: {
				const GDP::CallNode *call = static_cast<const GDP::CallNode *>(node);
				if (call->is_super && call->callee != nullptr) {
					not_references.insert(call->callee);
				}
			} break;
			case GDP::Node::DICTIONARY: {
				const GDP::DictionaryNode *dictionary = static_cast<const GDP::DictionaryNode *>(node);
				if (dictionary->style == GDP::DictionaryNode::LUA_TABLE) {
					for (uint32_t i = 0; i < dictionary->elements.size(); i++) {
						not_references.insert(dictionary->elements[i].key);
					}
				}
			} break;
			case GDP::Node::TYPE: {
				const GDP::TypeNode *type = static_cast<const GDP::TypeNode *>(node);
				for (const GDP::IdentifierNode *element : type->type_chain) {
					not_references.insert(element);
				}
			} break;
			case GDP::Node::PARAMETER:
				not_references.insert(static_cast<const GDP::ParameterNode *>(node)->identifier);
				break;
			case GDP::Node::VARIABLE:
				not_references.insert(static_cast<const GDP::VariableNode *>(node)->identifier);
				break;
			case GDP::Node::CONSTANT:
				not_references.insert(static_cast<const GDP::ConstantNode *>(node)->identifier);
				break;
			case GDP::Node::FOR:
				not_references.insert(static_cast<const GDP::ForNode *>(node)->variable);
				break;
			case GDP::Node::PATTERN: {
				const GDP::PatternNode *pattern = static_cast<const GDP::PatternNode *>(node);
				if (pattern->pattern_type == GDP::PatternNode::PT_BIND) {
					not_references.insert(pattern->bind);
				}
			} break;
			case GDP::Node::FUNCTION:
				not_references.insert(static_cast<const GDP::FunctionNode *>(node)->identifier);
				break;
			default:
				break;
		}
	}

	// Pass 2: every reference. A key that pass 1 did not register (an excluded `@native` local, or
	// simply none found) is left alone here too, so neither its declaration nor any of its
	// occurrences gets renamed.
	for (GDP::Node *node = parser.list; node != nullptr; node = node->next) {
		if (node->start_line == -1 || node->type != GDP::Node::IDENTIFIER) {
			continue;
		}
		const GDP::IdentifierNode *id = static_cast<const GDP::IdentifierNode *>(node);
		if (!_is_target_source(id->source) || not_references.has(id)) {
			continue;
		}
		const void *key = nullptr;
		switch (id->source) {
			case GDP::IdentifierNode::FUNCTION_PARAMETER:
				key = id->parameter_source;
				break;
			case GDP::IdentifierNode::LOCAL_VARIABLE:
				key = id->variable_source;
				break;
			case GDP::IdentifierNode::LOCAL_ITERATOR:
			case GDP::IdentifierNode::LOCAL_BIND:
				key = id->bind_source;
				break;
			default:
				break;
		}
		HashMap<const void *, Declaration>::Iterator it = declarations.find(key);
		if (key == nullptr || it == declarations.end()) {
			continue;
		}
		it->value.occurrences.push_back({ id->start_line, id->start_column, id->end_line, id->end_column });
	}

	// Verify every occurrence of a declaration against the real text before trusting any of them:
	// if even one position does not hold exactly the name the parser says is there, the whole
	// declaration is left unrenamed rather than risk renaming only some of its occurrences.
	Vector<String> lines = p_source.split("\n", true);
	HashSet<String> existing_words = _collect_existing_words(p_source);
	int name_counter = 0;

	// (position, new name) pairs, applied from the end of the file backwards so that earlier,
	// not-yet-applied positions are never shifted by a replacement of different length.
	struct Edit {
		int line = 0;
		int start_column = 0;
		int end_column = 0;
		String new_name;
	};
	struct EditOrder {
		bool operator()(const Edit &p_a, const Edit &p_b) const {
			if (p_a.line != p_b.line) {
				return p_a.line > p_b.line;
			}
			return p_a.start_column > p_b.start_column;
		}
	};
	Vector<Edit> edits;

	for (const void *key : declaration_order) {
		Declaration &decl = declarations[key];

		// A `match` branch with a `when` guard registers its pattern binds in both the guard's own
		// scope and the branch block's scope (see `GDScriptParser::parse_match_pattern_branch`), so
		// the same declaration position can otherwise be collected twice here.
		Vector<Occurrence> unique_occurrences;
		for (const Occurrence &occ : decl.occurrences) {
			bool duplicate = false;
			for (const Occurrence &seen : unique_occurrences) {
				if (seen.start_line == occ.start_line && seen.start_column == occ.start_column && seen.end_line == occ.end_line && seen.end_column == occ.end_column) {
					duplicate = true;
					break;
				}
			}
			if (!duplicate) {
				unique_occurrences.push_back(occ);
			}
		}
		decl.occurrences = unique_occurrences;

		bool all_verified = true;
		for (const Occurrence &occ : decl.occurrences) {
			if (occ.start_line != occ.end_line || occ.start_line < 1 || occ.start_line > lines.size()) {
				all_verified = false;
				break;
			}
			const String &line_text = lines[occ.start_line - 1];
			int start = occ.start_column - 1;
			int len = occ.end_column - occ.start_column;
			if (start < 0 || len <= 0 || start + len > line_text.length() || line_text.substr(start, len) != decl.original_name) {
				all_verified = false;
				break;
			}
		}
		if (!all_verified) {
			r_result.skipped_count++;
			continue;
		}

		String new_name = _make_unique_name(name_counter, existing_words);
		existing_words.insert(new_name); // Never hand out the same generated name twice.
		for (const Occurrence &occ : decl.occurrences) {
			Edit edit;
			edit.line = occ.start_line;
			edit.start_column = occ.start_column;
			edit.end_column = occ.end_column;
			edit.new_name = new_name;
			edits.push_back(edit);
		}
		r_result.renamed_count++;
		r_result.mapping.push_back(vformat("%s -> %s (line %d)", decl.original_name, new_name, decl.occurrences[0].start_line));
	}

	if (edits.is_empty()) {
		return; // Everything found failed verification; export the file unchanged.
	}

	edits.sort_custom<EditOrder>();

	for (const Edit &edit : edits) {
		String &line_text = lines.write[edit.line - 1];
		int start = edit.start_column - 1;
		int len = edit.end_column - edit.start_column;
		line_text = line_text.substr(0, start) + edit.new_name + line_text.substr(start + len);
	}

	r_result.source = String("\n").join(lines);
}
