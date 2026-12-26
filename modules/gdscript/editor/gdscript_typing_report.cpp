/**************************************************************************/
/*  gdscript_typing_report.cpp                                            */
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

#include "gdscript_typing_report.h"

#include "../gdscript_cache.h"
#include "../gdscript_parser.h"

#include "core/templates/hash_set.h"

using GDP = GDScriptParser;

static double _percent(uint32_t p_part, uint32_t p_total) {
	return p_total == 0 ? 100.0 : 100.0 * p_part / p_total;
}

void GDScriptTypingReport::Stats::add(const Stats &p_other) {
	declarations += p_other.declarations;
	typed_declarations += p_other.typed_declarations;
	functions += p_other.functions;
	typed_returns += p_other.typed_returns;
	expressions += p_other.expressions;
	typed_expressions += p_other.typed_expressions;
	dynamic_calls += p_other.dynamic_calls;
	dynamic_properties += p_other.dynamic_properties;
}

double GDScriptTypingReport::Stats::typed_declaration_percent() const {
	return _percent(typed_declarations + typed_returns, declarations + functions);
}

double GDScriptTypingReport::Stats::typed_expression_percent() const {
	return _percent(typed_expressions, expressions);
}

String GDScriptTypingReport::Stats::to_string() const {
	return vformat("declarations %d/%d typed, returns %d/%d typed (%.1f%%), expressions %d/%d typed (%.1f%%), dynamic calls %d, dynamic property accesses %d",
			typed_declarations, declarations, typed_returns, functions, typed_declaration_percent(),
			typed_expressions, expressions, typed_expression_percent(), dynamic_calls, dynamic_properties);
}

Error GDScriptTypingReport::analyze_file(const String &p_path, Stats &r_stats) {
	Error err = OK;
	Ref<GDScriptParserRef> parser_ref = GDScriptCache::get_parser(p_path, GDScriptParserRef::FULLY_SOLVED, err);
	if (err != OK || parser_ref.is_null()) {
		return err != OK ? err : ERR_PARSE_ERROR;
	}
	GDP *parser = parser_ref->get_parser();
	ERR_FAIL_NULL_V(parser, ERR_BUG);

	// All nodes form a linked list, so we can visit them without walking the tree (the order does not matter).
	// Synthetic nodes (`start_line == -1`) have no counterpart in the source code and are skipped.
	// First pass: remember which subscripts are the callee of a call, so they count as calls and not as property accesses.
	HashSet<const GDP::Node *> callees;
	for (const GDP::Node *node = parser->list; node != nullptr; node = node->next) {
		if (node->start_line != -1 && node->type == GDP::Node::CALL) {
			const GDP::CallNode *call = static_cast<const GDP::CallNode *>(node);
			if (call->callee != nullptr) {
				callees.insert(call->callee);
			}
		}
	}

	Stats stats;
	for (const GDP::Node *node = parser->list; node != nullptr; node = node->next) {
		if (node->start_line == -1) {
			continue;
		}
		switch (node->type) {
			case GDP::Node::VARIABLE:
			case GDP::Node::PARAMETER: {
				const GDP::AssignableNode *assignable = static_cast<const GDP::AssignableNode *>(node);
				stats.declarations++;
				if (assignable->type_constraint.is_hard_type()) {
					stats.typed_declarations++;
				}
			} break;
			case GDP::Node::FUNCTION: {
				const GDP::FunctionNode *function = static_cast<const GDP::FunctionNode *>(node);
				if (function->source_lambda != nullptr) {
					break; // Lambdas are counted through their parameters and body only.
				}
				stats.functions++;
				if (function->return_type_constraint.is_hard_type()) {
					stats.typed_returns++;
				}
			} break;
			case GDP::Node::CALL:
			case GDP::Node::SUBSCRIPT:
			case GDP::Node::BINARY_OPERATOR:
			case GDP::Node::UNARY_OPERATOR:
			case GDP::Node::TERNARY_OPERATOR: {
				const GDP::ExpressionNode *expression = static_cast<const GDP::ExpressionNode *>(node);
				stats.expressions++;
				if (!expression->type_constraint.is_variant()) {
					stats.typed_expressions++;
				}
				if (node->type == GDP::Node::SUBSCRIPT) {
					const GDP::SubscriptNode *subscript = static_cast<const GDP::SubscriptNode *>(node);
					if (subscript->base != nullptr && subscript->base->type_constraint.is_variant()) {
						if (callees.has(node)) {
							stats.dynamic_calls++;
						} else {
							stats.dynamic_properties++;
						}
					}
				}
			} break;
			default:
				break;
		}
	}

	r_stats = stats;
	return OK;
}
