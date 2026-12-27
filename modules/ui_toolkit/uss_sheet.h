/**************************************************************************/
/*  uss_sheet.h                                                           */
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

#include "ui_style.h"

#include "core/io/resource.h"

namespace UITK {

// Element states that USS pseudo-classes test. Stored per element in the metadata `_uitk_state`.
enum ElementState {
	STATE_HOVER = 1 << 0,
	STATE_ACTIVE = 1 << 1,
	STATE_FOCUS = 1 << 2,
	STATE_DISABLED = 1 << 3,
	STATE_CHECKED = 1 << 4,
	STATE_SELECTED = 1 << 5,
	STATE_INACTIVE = 1 << 6,
};

// Pseudo-classes that depend on the position in the tree, not on a stored state.
enum StructuralPseudo {
	STRUCT_ROOT = 1 << 0,
	STRUCT_FIRST_CHILD = 1 << 1,
	STRUCT_LAST_CHILD = 1 << 2,
	STRUCT_ENABLED = 1 << 3,
};

struct SelectorPart {
	bool universal = false;
	String type;
	String name;
	Vector<String> classes;
	uint32_t states = 0; // ElementState bits that must be set
	uint32_t structural = 0; // StructuralPseudo bits that must hold
};

struct Selector {
	Vector<SelectorPart> parts; // left to right
	Vector<char> combinators; // combinators[i] joins parts[i] and parts[i + 1]: ' ' (descendant) or '>' (child)
	int specificity = 0;
};

struct Declaration {
	String property;
	String value;
	bool important = false;
	int line = 0;
};

struct Rule {
	String selector_text; // as written, for tools
	Vector<Selector> selectors;
	Vector<Declaration> declarations;
	int line = 0;
};

} //namespace UITK

// A parsed .uss file. Same role as Unity's StyleSheet asset; the format is the documented USS text format.
class StyleSheet : public Resource {
	GDCLASS(StyleSheet, Resource);

	Vector<UITK::Rule> rules;
	Vector<Ref<StyleSheet>> imports;
	Vector<String> errors;
	String source_text;
	String base_dir;

	void _report(const String &p_message, int p_line);
	bool _parse_selector_list(const String &p_text, int p_line, Vector<UITK::Selector> &r_selectors);
	bool _parse_selector(const String &p_text, int p_line, UITK::Selector &r_selector);
	void _parse_declarations(const String &p_text, int p_line, Vector<UITK::Declaration> &r_declarations);

	static int import_depth;

protected:
	static void _bind_methods();

public:
	// Parses USS text. p_path is only used for relative url(...) paths and for messages. Problems are collected in
	// get_errors() and printed; parsing continues so one bad rule does not drop the whole file.
	Error parse(const String &p_text, const String &p_path = String());

	const Vector<UITK::Rule> &get_rules() const { return rules; }
	const Vector<Ref<StyleSheet>> &get_imports() const { return imports; }
	const String &get_base_dir() const { return base_dir; }

	// Godot-facing API.
	Error parse_text(const String &p_text);
	PackedStringArray get_errors() const;
	int get_rule_count() const { return rules.size(); }
	String get_source_text() const { return source_text; }
};
