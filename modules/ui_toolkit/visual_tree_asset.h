/**************************************************************************/
/*  visual_tree_asset.h                                                   */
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

#include "visual_element.h"

#include "core/io/resource.h"

// A parsed .uxml file, same role as Unity's VisualTreeAsset. UXML is read as documented: namespaced element names
// (`ui:Label`), `name`, `class` and `style` attributes, `<Style src>` for style sheets, `<Template>` / `<Instance>`
// for nested documents, `<AttributeOverrides>`. instantiate() builds a tree of normal Godot controls.
class VisualTreeAsset : public Resource {
	GDCLASS(VisualTreeAsset, Resource);

public:
	struct Node {
		String tag; // without namespace prefix
		Vector<Pair<String, String>> attributes;
		Vector<int> children;
		int parent = -1;
		int line = 0;

		String get_attribute(const String &p_name, const String &p_default = String()) const;
		bool has_attribute(const String &p_name) const;
	};

private:
	Vector<Node> nodes; // nodes[0] is the UXML root
	HashMap<String, String> templates; // name -> resolved path
	Vector<String> errors;
	String source_text;
	String base_dir;

	static int instantiate_depth;

	void _report(const String &p_message, int p_line);
	Control *_build_element(int p_index, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root);
	void _build_children(int p_index, Control *p_parent_element, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root);

protected:
	static void _bind_methods();

public:
	Error parse(const String &p_text, const String &p_path = String());

	// A TemplateContainer (a VisualElement) holding everything below the UXML root.
	VisualElement *instantiate();

	Error parse_text(const String &p_text);
	PackedStringArray get_errors() const;
	String get_source_text() const { return source_text; }
	int get_node_count() const { return nodes.size(); }
	const Vector<Node> &get_nodes() const { return nodes; }
};
