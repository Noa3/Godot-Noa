/**************************************************************************/
/*  graph_script_reader.cpp                                               */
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

#include "graph_script_reader.h"

#include "core/templates/hash_map.h"

#include "modules/gdscript/gdscript_parser.h"

using GP = GDScriptParser;

int GraphScriptFunction::find_node(int p_id) const {
	if (p_id >= 0 && p_id < nodes.size() && nodes[p_id].id == p_id) {
		return p_id;
	}
	for (int i = 0; i < nodes.size(); i++) {
		if (nodes[i].id == p_id) {
			return i;
		}
	}
	return -1;
}

String GraphScriptReader::get_range_text(const Vector<String> &p_lines, const GraphScriptRange &p_range) {
	if (!p_range.is_valid() || p_range.start_line > p_lines.size()) {
		return String();
	}
	const int last_line = MIN(p_range.end_line, p_lines.size());
	String out;
	for (int line = p_range.start_line; line <= last_line; line++) {
		const String &text = p_lines[line - 1];
		int from = 0;
		int to = text.length();
		if (line == p_range.start_line) {
			from = CLAMP(p_range.start_column - 1, 0, text.length());
		}
		if (line == p_range.end_line) {
			to = CLAMP(p_range.end_column - 1, from, text.length());
		}
		if (line > p_range.start_line) {
			out += "\n";
		}
		out += text.substr(from, to - from);
	}
	return out;
}

namespace {

struct PortRef {
	int node = -1;
	int port = -1;
	bool is_valid() const { return node >= 0; }
};

class Builder {
public:
	Vector<String> lines;
	GraphScriptResult *result = nullptr;
	GraphScriptFunction *fn = nullptr;
	Vector<HashMap<StringName, PortRef>> scopes;
	PortRef last_exec;

	// Node helpers.

	// The parser's ranges of blocks run one column past the last character (they include
	// the line break) and the last function can end at column 1 of the next line.
	// Normalize so that the end always points just behind the last real character.
	GraphScriptRange range_of(const GP::Node *p_node) const {
		GraphScriptRange r;
		if (p_node && p_node->start_line > 0 && p_node->end_line >= p_node->start_line) {
			r.start_line = p_node->start_line;
			r.start_column = p_node->start_column;
			r.end_line = p_node->end_line;
			r.end_column = p_node->end_column;
			if (r.end_column <= 1 && r.end_line > r.start_line) {
				r.end_line--;
				r.end_column = INT32_MAX;
			}
			if (r.end_line >= 1 && r.end_line <= lines.size()) {
				r.end_column = MIN(r.end_column, lines[r.end_line - 1].length() + 1);
			}
		}
		return r;
	}

	String text_of(const GP::Node *p_node) const {
		return GraphScriptReader::get_range_text(lines, range_of(p_node));
	}

	static String shorten(const String &p_text, int p_max = 36) {
		String s = p_text.strip_edges().replace("\t", " ");
		const int nl = s.find_char('\n');
		bool cut = false;
		if (nl >= 0) {
			s = s.substr(0, nl);
			cut = true;
		}
		if (s.length() > p_max) {
			s = s.substr(0, p_max);
			cut = true;
		}
		return cut ? s + "..." : s;
	}

	int add_node(GraphScriptNode::Kind p_kind, const String &p_category, const String &p_title, const GP::Node *p_source) {
		GraphScriptNode n;
		n.id = fn->nodes.size();
		n.kind = p_kind;
		n.category = p_category;
		n.title = p_title;
		n.range = range_of(p_source);
		fn->nodes.push_back(n);
		return n.id;
	}

	int add_input(int p_node, const String &p_name, const String &p_type = String(), bool p_exec = false) {
		GraphScriptPort port;
		port.name = p_name;
		port.type = p_type;
		port.exec = p_exec;
		fn->nodes.write[p_node].inputs.push_back(port);
		return fn->nodes[p_node].inputs.size() - 1;
	}

	int add_output(int p_node, const String &p_name, const String &p_type = String(), bool p_exec = false, bool p_variable = false) {
		GraphScriptPort port;
		port.name = p_name;
		port.type = p_type;
		port.exec = p_exec;
		port.is_variable = p_variable;
		fn->nodes.write[p_node].outputs.push_back(port);
		return fn->nodes[p_node].outputs.size() - 1;
	}

	void connect(const PortRef &p_from, int p_to_node, int p_to_port, bool p_exec) {
		if (!p_from.is_valid()) {
			return;
		}
		GraphScriptEdge e;
		e.from_node = p_from.node;
		e.from_port = p_from.port;
		e.to_node = p_to_node;
		e.to_port = p_to_port;
		e.exec = p_exec;
		fn->edges.push_back(e);
	}

	// Reads an expression and connects its value to an input port of a node.
	void feed(const GP::ExpressionNode *p_expr, int p_to_node, int p_to_port) {
		if (p_expr) {
			connect(read_expr(p_expr), p_to_node, p_to_port, false);
			fn->nodes.write[p_to_node].inputs.write[p_to_port].range = range_of(p_expr);
		}
	}

	String type_text(const GP::TypeNode *p_type) const {
		return p_type ? text_of(p_type) : String();
	}

	// Scopes.

	void push_scope() { scopes.push_back(HashMap<StringName, PortRef>()); }
	void pop_scope() { scopes.resize(scopes.size() - 1); }
	void declare(const StringName &p_name, const PortRef &p_ref) {
		if (!scopes.is_empty()) {
			scopes.write[scopes.size() - 1][p_name] = p_ref;
		}
	}
	bool lookup(const StringName &p_name, PortRef &r_ref) const {
		for (int i = scopes.size() - 1; i >= 0; i--) {
			const PortRef *found = scopes[i].getptr(p_name);
			if (found) {
				r_ref = *found;
				return true;
			}
		}
		return false;
	}

	// Expressions. Every expression becomes value nodes without execution ports.

	static const char *binary_op_name(GP::BinaryOpNode::OpType p_op) {
		switch (p_op) {
			case GP::BinaryOpNode::OP_ADDITION:
				return "+";
			case GP::BinaryOpNode::OP_SUBTRACTION:
				return "-";
			case GP::BinaryOpNode::OP_MULTIPLICATION:
				return "*";
			case GP::BinaryOpNode::OP_DIVISION:
				return "/";
			case GP::BinaryOpNode::OP_MODULO:
				return "%";
			case GP::BinaryOpNode::OP_POWER:
				return "**";
			case GP::BinaryOpNode::OP_BIT_LEFT_SHIFT:
				return "<<";
			case GP::BinaryOpNode::OP_BIT_RIGHT_SHIFT:
				return ">>";
			case GP::BinaryOpNode::OP_BIT_AND:
				return "&";
			case GP::BinaryOpNode::OP_BIT_OR:
				return "|";
			case GP::BinaryOpNode::OP_BIT_XOR:
				return "^";
			case GP::BinaryOpNode::OP_LOGIC_AND:
				return "and";
			case GP::BinaryOpNode::OP_LOGIC_OR:
				return "or";
			case GP::BinaryOpNode::OP_CONTENT_TEST:
				return "in";
			case GP::BinaryOpNode::OP_COMP_EQUAL:
				return "==";
			case GP::BinaryOpNode::OP_COMP_NOT_EQUAL:
				return "!=";
			case GP::BinaryOpNode::OP_COMP_LESS:
				return "<";
			case GP::BinaryOpNode::OP_COMP_LESS_EQUAL:
				return "<=";
			case GP::BinaryOpNode::OP_COMP_GREATER:
				return ">";
			case GP::BinaryOpNode::OP_COMP_GREATER_EQUAL:
				return ">=";
		}
		return "?";
	}

	static const char *assign_op_name(GP::AssignmentNode::Operation p_op) {
		switch (p_op) {
			case GP::AssignmentNode::OP_NONE:
				return "=";
			case GP::AssignmentNode::OP_ADDITION:
				return "+=";
			case GP::AssignmentNode::OP_SUBTRACTION:
				return "-=";
			case GP::AssignmentNode::OP_MULTIPLICATION:
				return "*=";
			case GP::AssignmentNode::OP_DIVISION:
				return "/=";
			case GP::AssignmentNode::OP_MODULO:
				return "%=";
			case GP::AssignmentNode::OP_POWER:
				return "**=";
			case GP::AssignmentNode::OP_BIT_SHIFT_LEFT:
				return "<<=";
			case GP::AssignmentNode::OP_BIT_SHIFT_RIGHT:
				return ">>=";
			case GP::AssignmentNode::OP_BIT_AND:
				return "&=";
			case GP::AssignmentNode::OP_BIT_OR:
				return "|=";
			case GP::AssignmentNode::OP_BIT_XOR:
				return "^=";
		}
		return "=";
	}

	// Source code that has no matching node. Kept as text so it is never lost.
	PortRef code_value(const GP::ExpressionNode *p_expr) {
		const String code = text_of(p_expr);
		const int n = add_node(GraphScriptNode::KIND_VALUE, "Code", shorten(code, 28), p_expr);
		fn->nodes.write[n].is_code_block = true;
		fn->nodes.write[n].detail = code;
		add_output(n, "value");
		return PortRef{ n, 0 };
	}

	static String callee_name(const GP::CallNode *p_call) {
		String name = String(p_call->function_name);
		if (name.is_empty() && p_call->callee) {
			if (p_call->callee->type == GP::Node::IDENTIFIER) {
				name = String(static_cast<const GP::IdentifierNode *>(p_call->callee)->name);
			} else if (p_call->callee->type == GP::Node::SUBSCRIPT) {
				const GP::SubscriptNode *sub = static_cast<const GP::SubscriptNode *>(p_call->callee);
				if (sub->is_attribute && sub->attribute) {
					name = String(sub->attribute->name);
				}
			}
		}
		return name.is_empty() ? String("call") : name;
	}

	// Calls are value nodes when used inside an expression and statement nodes when they
	// stand alone. The inputs after the optional execution port are: target (for
	// `object.method()`), then the arguments.
	int read_call(const GP::CallNode *p_call, bool p_statement) {
		String title = callee_name(p_call) + "()";
		if (p_call->is_super) {
			title = "super." + title;
		}
		const int n = add_node(p_statement ? GraphScriptNode::KIND_STATEMENT : GraphScriptNode::KIND_VALUE, "Call", title, p_call);
		if (p_statement) {
			add_input(n, "In", String(), true);
		}

		const GP::ExpressionNode *target = nullptr;
		if (p_call->callee && p_call->callee->type == GP::Node::SUBSCRIPT) {
			const GP::SubscriptNode *sub = static_cast<const GP::SubscriptNode *>(p_call->callee);
			if (sub->is_attribute) {
				target = sub->base;
			}
		}
		if (target) {
			const int port = add_input(n, "target");
			feed(target, n, port);
		}
		for (uint32_t i = 0; i < p_call->arguments.size(); i++) {
			const int port = add_input(n, "arg" + itos(i));
			feed(p_call->arguments[i], n, port);
		}

		if (p_statement) {
			link_exec(n);
			add_output(n, "Next", String(), true);
			add_output(n, "return");
			last_exec = PortRef{ n, 0 };
		} else {
			add_output(n, "return");
		}
		return n;
	}

	PortRef read_expr(const GP::ExpressionNode *p_expr) {
		if (!p_expr) {
			return PortRef();
		}
		switch (p_expr->type) {
			case GP::Node::LITERAL: {
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Literal", shorten(text_of(p_expr)), p_expr);
				add_output(n, "value");
				return PortRef{ n, 0 };
			}
			case GP::Node::IDENTIFIER: {
				const GP::IdentifierNode *id = static_cast<const GP::IdentifierNode *>(p_expr);
				PortRef found;
				if (lookup(id->name, found)) {
					return found;
				}
				// Member variable, constant, class or singleton.
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Member", String(id->name), p_expr);
				add_output(n, "value");
				return PortRef{ n, 0 };
			}
			case GP::Node::SELF: {
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Member", "self", p_expr);
				add_output(n, "value");
				return PortRef{ n, 0 };
			}
			case GP::Node::BINARY_OPERATOR: {
				const GP::BinaryOpNode *op = static_cast<const GP::BinaryOpNode *>(p_expr);
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Operator", binary_op_name(op->operation), p_expr);
				const int a = add_input(n, "a");
				const int b = add_input(n, "b");
				feed(op->left_operand, n, a);
				feed(op->right_operand, n, b);
				bool is_bool = false;
				switch (op->operation) {
					case GP::BinaryOpNode::OP_LOGIC_AND:
					case GP::BinaryOpNode::OP_LOGIC_OR:
					case GP::BinaryOpNode::OP_CONTENT_TEST:
					case GP::BinaryOpNode::OP_COMP_EQUAL:
					case GP::BinaryOpNode::OP_COMP_NOT_EQUAL:
					case GP::BinaryOpNode::OP_COMP_LESS:
					case GP::BinaryOpNode::OP_COMP_LESS_EQUAL:
					case GP::BinaryOpNode::OP_COMP_GREATER:
					case GP::BinaryOpNode::OP_COMP_GREATER_EQUAL:
						is_bool = true;
						break;
					default:
						break;
				}
				add_output(n, "result", is_bool ? "bool" : "");
				return PortRef{ n, 0 };
			}
			case GP::Node::UNARY_OPERATOR: {
				const GP::UnaryOpNode *op = static_cast<const GP::UnaryOpNode *>(p_expr);
				const char *name = "+";
				switch (op->operation) {
					case GP::UnaryOpNode::OP_POSITIVE:
						name = "+";
						break;
					case GP::UnaryOpNode::OP_NEGATIVE:
						name = "-";
						break;
					case GP::UnaryOpNode::OP_COMPLEMENT:
						name = "~";
						break;
					case GP::UnaryOpNode::OP_LOGIC_NOT:
						name = "not";
						break;
				}
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Operator", name, p_expr);
				const int in = add_input(n, "value");
				feed(op->operand, n, in);
				add_output(n, "result", op->operation == GP::UnaryOpNode::OP_LOGIC_NOT ? "bool" : "");
				return PortRef{ n, 0 };
			}
			case GP::Node::TERNARY_OPERATOR: {
				const GP::TernaryOpNode *op = static_cast<const GP::TernaryOpNode *>(p_expr);
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Operator", "Select (a if c else b)", p_expr);
				const int c = add_input(n, "condition", "bool");
				const int a = add_input(n, "if true");
				const int b = add_input(n, "if false");
				feed(op->condition, n, c);
				feed(op->true_expr, n, a);
				feed(op->false_expr, n, b);
				add_output(n, "result");
				return PortRef{ n, 0 };
			}
			case GP::Node::CAST: {
				const GP::CastNode *op = static_cast<const GP::CastNode *>(p_expr);
				const String type = type_text(op->cast_type);
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Operator", "as " + type, p_expr);
				const int in = add_input(n, "value");
				feed(op->operand, n, in);
				add_output(n, "result", type);
				return PortRef{ n, 0 };
			}
			case GP::Node::TYPE_TEST: {
				const GP::TypeTestNode *op = static_cast<const GP::TypeTestNode *>(p_expr);
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Operator", "is " + type_text(op->test_type), p_expr);
				const int in = add_input(n, "value");
				feed(op->operand, n, in);
				add_output(n, "result", "bool");
				return PortRef{ n, 0 };
			}
			case GP::Node::SUBSCRIPT: {
				const GP::SubscriptNode *sub = static_cast<const GP::SubscriptNode *>(p_expr);
				if (sub->is_attribute && sub->attribute) {
					const int n = add_node(GraphScriptNode::KIND_VALUE, "Property", "." + String(sub->attribute->name), p_expr);
					const int in = add_input(n, "object");
					feed(sub->base, n, in);
					add_output(n, "value");
					return PortRef{ n, 0 };
				}
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Property", "[ ]", p_expr);
				const int obj = add_input(n, "object");
				const int idx = add_input(n, "index");
				feed(sub->base, n, obj);
				feed(sub->index, n, idx);
				add_output(n, "value");
				return PortRef{ n, 0 };
			}
			case GP::Node::CALL: {
				const int n = read_call(static_cast<const GP::CallNode *>(p_expr), false);
				return PortRef{ n, 0 };
			}
			case GP::Node::ARRAY: {
				const GP::ArrayNode *arr = static_cast<const GP::ArrayNode *>(p_expr);
				if (arr->elements.size() > 6) {
					return code_value(p_expr);
				}
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Literal", "Array", p_expr);
				for (uint32_t i = 0; i < arr->elements.size(); i++) {
					const int port = add_input(n, itos(i));
					feed(arr->elements[i], n, port);
				}
				add_output(n, "array", "Array");
				return PortRef{ n, 0 };
			}
			case GP::Node::DICTIONARY: {
				const GP::DictionaryNode *dict = static_cast<const GP::DictionaryNode *>(p_expr);
				if (dict->elements.size() > 4) {
					return code_value(p_expr);
				}
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Literal", "Dictionary", p_expr);
				for (uint32_t i = 0; i < dict->elements.size(); i++) {
					const int k = add_input(n, "key " + itos(i));
					const int v = add_input(n, "value " + itos(i));
					feed(dict->elements[i].key, n, k);
					feed(dict->elements[i].value, n, v);
				}
				add_output(n, "dictionary", "Dictionary");
				return PortRef{ n, 0 };
			}
			case GP::Node::GET_NODE: {
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Node", shorten(text_of(p_expr)), p_expr);
				add_output(n, "node", "Node");
				return PortRef{ n, 0 };
			}
			case GP::Node::PRELOAD: {
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Literal", shorten(text_of(p_expr), 48), p_expr);
				add_output(n, "resource", "Resource");
				return PortRef{ n, 0 };
			}
			case GP::Node::AWAIT: {
				const GP::AwaitNode *aw = static_cast<const GP::AwaitNode *>(p_expr);
				const int n = add_node(GraphScriptNode::KIND_VALUE, "Flow", "await", p_expr);
				const int in = add_input(n, "value");
				feed(aw->to_await, n, in);
				add_output(n, "result");
				return PortRef{ n, 0 };
			}
			default:
				// Lambdas and anything else.
				return code_value(p_expr);
		}
	}

	// Statements.

	void link_exec(int p_node) {
		connect(last_exec, p_node, 0, true);
	}

	// A statement node with an execution input; the caller adds outputs.
	int add_statement(const String &p_category, const String &p_title, const GP::Node *p_source) {
		const int n = add_node(GraphScriptNode::KIND_STATEMENT, p_category, p_title, p_source);
		add_input(n, "In", String(), true);
		link_exec(n);
		return n;
	}

	int add_simple_statement(const String &p_category, const String &p_title, const GP::Node *p_source) {
		const int n = add_statement(p_category, p_title, p_source);
		add_output(n, "Next", String(), true);
		last_exec = PortRef{ n, 0 };
		return n;
	}

	void read_code_statement(const GP::Node *p_node) {
		const String code = text_of(p_node);
		const int n = add_simple_statement("Code", shorten(code, 28), p_node);
		fn->nodes.write[n].is_code_block = true;
		fn->nodes.write[n].detail = code;
	}

	void read_suite(const GP::SuiteNode *p_suite) {
		if (!p_suite) {
			return;
		}
		push_scope();
		for (uint32_t i = 0; i < p_suite->statements.size(); i++) {
			read_statement(p_suite->statements[i]);
		}
		pop_scope();
	}

	void read_assignment(const GP::AssignmentNode *p_assign) {
		const String op = assign_op_name(p_assign->operation);
		const GP::ExpressionNode *target = p_assign->assignee;
		if (target && target->type == GP::Node::IDENTIFIER) {
			const GP::IdentifierNode *id = static_cast<const GP::IdentifierNode *>(target);
			const int n = add_statement("Variable", "Set " + String(id->name) + " " + op, p_assign);
			const int in = add_input(n, "value");
			feed(p_assign->assigned_value, n, in);
			add_output(n, "Next", String(), true);
			last_exec = PortRef{ n, 0 };
			return;
		}
		if (target && target->type == GP::Node::SUBSCRIPT) {
			const GP::SubscriptNode *sub = static_cast<const GP::SubscriptNode *>(target);
			if (sub->is_attribute && sub->attribute) {
				const int n = add_statement("Property", "Set ." + String(sub->attribute->name) + " " + op, p_assign);
				const int obj = add_input(n, "object");
				const int in = add_input(n, "value");
				feed(sub->base, n, obj);
				feed(p_assign->assigned_value, n, in);
				add_output(n, "Next", String(), true);
				last_exec = PortRef{ n, 0 };
			} else {
				const int n = add_statement("Property", "Set [ ] " + op, p_assign);
				const int obj = add_input(n, "object");
				const int idx = add_input(n, "index");
				const int in = add_input(n, "value");
				feed(sub->base, n, obj);
				feed(sub->index, n, idx);
				feed(p_assign->assigned_value, n, in);
				add_output(n, "Next", String(), true);
				last_exec = PortRef{ n, 0 };
			}
			return;
		}
		read_code_statement(p_assign);
	}

	void read_statement(const GP::Node *p_node) {
		if (!p_node) {
			return;
		}
		switch (p_node->type) {
			case GP::Node::VARIABLE:
			case GP::Node::CONSTANT: {
				const GP::AssignableNode *var = static_cast<const GP::AssignableNode *>(p_node);
				if (!var->identifier) {
					read_code_statement(p_node);
					return;
				}
				const bool is_const = p_node->type == GP::Node::CONSTANT;
				const String name = String(var->identifier->name);
				const int n = add_statement("Variable", (is_const ? "const " : "var ") + name, p_node);
				const int in = add_input(n, "value");
				feed(var->initializer, n, in);
				add_output(n, "Next", String(), true);
				const int out = add_output(n, name, type_text(var->datatype_specifier), false, true);
				last_exec = PortRef{ n, 0 };
				declare(var->identifier->name, PortRef{ n, out });
			} break;
			case GP::Node::ASSIGNMENT: {
				read_assignment(static_cast<const GP::AssignmentNode *>(p_node));
			} break;
			case GP::Node::CALL: {
				read_call(static_cast<const GP::CallNode *>(p_node), true);
			} break;
			case GP::Node::AWAIT: {
				const GP::AwaitNode *aw = static_cast<const GP::AwaitNode *>(p_node);
				const int n = add_statement("Flow", "await", p_node);
				const int in = add_input(n, "value");
				feed(aw->to_await, n, in);
				add_output(n, "Next", String(), true);
				add_output(n, "result");
				last_exec = PortRef{ n, 0 };
			} break;
			case GP::Node::IF: {
				const GP::IfNode *node = static_cast<const GP::IfNode *>(p_node);
				const int n = add_statement("Flow", "If", p_node);
				const int cond = add_input(n, "condition", "bool");
				feed(node->condition, n, cond);
				const int t = add_output(n, "True", String(), true);
				const int f = add_output(n, "False", String(), true);
				const int next = add_output(n, "Next", String(), true);
				last_exec = PortRef{ n, t };
				read_suite(node->true_block);
				last_exec = PortRef{ n, f };
				read_suite(node->false_block);
				last_exec = PortRef{ n, next };
			} break;
			case GP::Node::FOR: {
				const GP::ForNode *node = static_cast<const GP::ForNode *>(p_node);
				const String var_name = node->variable ? String(node->variable->name) : String("item");
				const int n = add_statement("Flow", "For " + var_name + " in", p_node);
				const int list = add_input(n, "list");
				feed(node->list, n, list);
				const int body = add_output(n, "Loop Body", String(), true);
				const int done = add_output(n, "Done", String(), true);
				const int item = add_output(n, var_name, type_text(node->datatype_specifier), false, true);
				last_exec = PortRef{ n, body };
				push_scope();
				if (node->variable) {
					declare(node->variable->name, PortRef{ n, item });
				}
				read_suite(node->loop);
				pop_scope();
				last_exec = PortRef{ n, done };
			} break;
			case GP::Node::WHILE: {
				const GP::WhileNode *node = static_cast<const GP::WhileNode *>(p_node);
				const int n = add_statement("Flow", "While", p_node);
				const int cond = add_input(n, "condition", "bool");
				feed(node->condition, n, cond);
				const int body = add_output(n, "Loop Body", String(), true);
				const int done = add_output(n, "Done", String(), true);
				last_exec = PortRef{ n, body };
				read_suite(node->loop);
				last_exec = PortRef{ n, done };
			} break;
			case GP::Node::RETURN: {
				const GP::ReturnNode *node = static_cast<const GP::ReturnNode *>(p_node);
				const int n = add_statement("Flow", "Return", p_node);
				if (node->return_value) {
					const int in = add_input(n, "value");
					feed(node->return_value, n, in);
				}
				last_exec = PortRef();
			} break;
			case GP::Node::BREAK: {
				add_statement("Flow", "Break", p_node);
				last_exec = PortRef();
			} break;
			case GP::Node::CONTINUE: {
				add_statement("Flow", "Continue", p_node);
				last_exec = PortRef();
			} break;
			case GP::Node::PASS: {
				add_simple_statement("Flow", "Pass", p_node);
			} break;
			case GP::Node::BREAKPOINT: {
				add_simple_statement("Flow", "Breakpoint", p_node);
			} break;
			case GP::Node::ASSERT: {
				const GP::AssertNode *node = static_cast<const GP::AssertNode *>(p_node);
				const int n = add_statement("Flow", "Assert", p_node);
				const int cond = add_input(n, "condition", "bool");
				feed(node->condition, n, cond);
				if (node->message) {
					const int msg = add_input(n, "message", "String");
					feed(node->message, n, msg);
				}
				add_output(n, "Next", String(), true);
				last_exec = PortRef{ n, 0 };
			} break;
			default:
				// match, lambdas in statements, and anything else: keep the text.
				read_code_statement(p_node);
				break;
		}
	}

	// Functions and classes.

	String first_line(const GP::Node *p_node) const {
		if (!p_node || p_node->start_line < 1 || p_node->start_line > lines.size()) {
			return String();
		}
		return lines[p_node->start_line - 1].strip_edges();
	}

	void read_function(const GP::FunctionNode *p_func, const String &p_prefix) {
		if (!p_func || !p_func->identifier) {
			return;
		}
		result->functions.push_back(GraphScriptFunction());
		fn = &result->functions.write[result->functions.size() - 1];
		fn->name = p_prefix + String(p_func->identifier->name);
		fn->range = range_of(p_func);

		GraphScriptRange header = fn->range;
		if (p_func->header_end_line > 0) {
			header.end_line = p_func->header_end_line;
			header.end_column = p_func->header_end_column;
		}
		fn->signature = GraphScriptReader::get_range_text(lines, header).strip_edges();
		if (fn->signature.is_empty()) {
			fn->signature = "func " + String(p_func->identifier->name) + "()";
		}

		const int entry = add_node(GraphScriptNode::KIND_ENTRY, "Function", String(p_func->identifier->name), p_func);
		fn->nodes.write[entry].detail = fn->signature;
		add_output(entry, "Start", String(), true);
		scopes.clear();
		push_scope();
		for (uint32_t i = 0; i < p_func->parameters.size(); i++) {
			const GP::ParameterNode *param = p_func->parameters[i];
			if (!param || !param->identifier) {
				continue;
			}
			const int port = add_output(entry, String(param->identifier->name), type_text(param->datatype_specifier), false, true);
			declare(param->identifier->name, PortRef{ entry, port });
		}
		last_exec = PortRef{ entry, 0 };
		read_suite(p_func->body);
		pop_scope();
		fn = nullptr;
	}

	void read_class(const GP::ClassNode *p_class, const String &p_prefix) {
		for (uint32_t i = 0; i < p_class->members.size(); i++) {
			const GP::ClassNode::Member &m = p_class->members[i];
			switch (m.type) {
				case GP::ClassNode::Member::FUNCTION:
					read_function(m.function, p_prefix);
					break;
				case GP::ClassNode::Member::CLASS: {
					add_member(m, p_prefix);
					if (m.m_class) {
						read_class(m.m_class, p_prefix + String(m.m_class->identifier->name) + ".");
					}
				} break;
				case GP::ClassNode::Member::VARIABLE:
				case GP::ClassNode::Member::CONSTANT:
				case GP::ClassNode::Member::SIGNAL:
				case GP::ClassNode::Member::ENUM:
					add_member(m, p_prefix);
					break;
				default:
					break;
			}
		}
	}

	void add_member(const GP::ClassNode::Member &p_member, const String &p_prefix) {
		const GP::Node *source = p_member.get_source_node();
		GraphScriptMember member;
		member.kind = p_member.get_type_name();
		member.name = p_prefix + p_member.get_name();
		member.text = first_line(source);
		member.range = range_of(source);
		result->members.push_back(member);
	}
};

} // namespace

Error GraphScriptReader::read(const String &p_source, const String &p_path, GraphScriptResult &r_result) {
	r_result = GraphScriptResult();

	GP parser;
	const Error err = parser.parse(p_source, p_path, false);

	for (const GP::ParserError &e : parser.get_errors()) {
		r_result.errors.push_back(itos(e.start_line) + ":" + itos(e.start_column) + ": " + e.message);
	}

	const GP::ClassNode *root = parser.get_tree();
	if (!root) {
		return err != OK ? err : ERR_PARSE_ERROR;
	}

	Builder builder;
	builder.lines = p_source.replace("\r\n", "\n").split("\n", true);
	builder.result = &r_result;

	String extends_class;
	for (int i = 0; i < root->extends.size(); i++) {
		extends_class += (i > 0 ? "." : "") + String(root->extends[i]->name);
	}
	if (extends_class.is_empty()) {
		extends_class = root->extends_path.is_empty() ? String("RefCounted") : root->extends_path;
	}
	r_result.extends_class = extends_class;

	builder.read_class(root, String());

	for (int i = 0; i < r_result.functions.size(); i++) {
		auto_layout(r_result.functions.write[i]);
	}
	return err;
}

void GraphScriptReader::auto_layout(GraphScriptFunction &r_function) {
	const int count = r_function.nodes.size();
	if (count == 0) {
		return;
	}

	// How tall the value tree feeding each node is. Statements get more room before
	// them when their inputs are built from several nested value nodes.
	Vector<int> value_depth;
	value_depth.resize(count);
	for (int i = 0; i < count; i++) {
		value_depth.write[i] = 0;
	}
	for (int pass = 0; pass < count + 1; pass++) {
		bool changed = false;
		for (const GraphScriptEdge &e : r_function.edges) {
			if (!e.exec && r_function.nodes[e.from_node].kind == GraphScriptNode::KIND_VALUE && value_depth[e.to_node] < value_depth[e.from_node] + 1) {
				value_depth.write[e.to_node] = value_depth[e.from_node] + 1;
				changed = true;
			}
		}
		if (!changed) {
			break;
		}
	}

	// Longest path layering. Execution edges are longer so value nodes fit between statements.
	Vector<int> column;
	column.resize(count);
	for (int i = 0; i < count; i++) {
		column.write[i] = 0;
	}
	for (int pass = 0; pass < count + 1; pass++) {
		bool changed = false;
		for (const GraphScriptEdge &e : r_function.edges) {
			const int weight = e.exec ? 1 + value_depth[e.to_node] : 1;
			if (column[e.to_node] < column[e.from_node] + weight) {
				column.write[e.to_node] = column[e.from_node] + weight;
				changed = true;
			}
		}
		if (!changed) {
			break;
		}
	}
	// Pull value nodes right, next to the node that uses them.
	for (int pass = 0; pass < count + 1; pass++) {
		bool changed = false;
		for (int i = 0; i < count; i++) {
			if (r_function.nodes[i].kind != GraphScriptNode::KIND_VALUE) {
				continue;
			}
			int best = INT32_MAX;
			for (const GraphScriptEdge &e : r_function.edges) {
				if (e.from_node == i) {
					best = MIN(best, column[e.to_node] - 1);
				}
			}
			if (best != INT32_MAX && best > column[i]) {
				column.write[i] = best;
				changed = true;
			}
		}
		if (!changed) {
			break;
		}
	}

	int max_column = 0;
	for (int i = 0; i < count; i++) {
		max_column = MAX(max_column, column[i]);
	}

	const float column_width = 280.0f;
	const float row_gap = 24.0f;
	Vector<float> y;
	y.resize(count);
	for (int c = 0; c <= max_column; c++) {
		float cursor = 0.0f;
		for (int i = 0; i < count; i++) {
			if (column[i] != c) {
				continue;
			}
			GraphScriptNode &node = r_function.nodes.write[i];
			// Prefer the height of the nodes this one gets its input from.
			float wanted = cursor;
			float sum = 0.0f;
			int preds = 0;
			for (const GraphScriptEdge &e : r_function.edges) {
				if (e.to_node == i && column[e.from_node] < c) {
					sum += y[e.from_node];
					preds++;
				}
			}
			if (preds > 0) {
				wanted = MAX(cursor, sum / preds);
			}
			y.write[i] = wanted;
			const int rows = MAX(node.inputs.size(), node.outputs.size());
			int detail_lines = 0;
			if (node.is_code_block) {
				detail_lines = MIN(node.detail.split("\n").size(), 12);
			}
			const float height = 40.0f + rows * 26.0f + detail_lines * 18.0f;
			node.position = Vector2(c * column_width, wanted);
			cursor = wanted + height + row_gap;
		}
	}
}
