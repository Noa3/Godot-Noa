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
// Where an attribute and an element sit in the parsed text (byte offsets).
struct UXMLSourceAttribute {
	String name;
	String value;
	int name_start = 0;
	int value_start = 0;
	int value_end = 0; // position of the closing quote
};

struct UXMLSourceNode {
	String qname; // as written, with prefix
	String tag; // without prefix
	int tag_start = 0;
	int tag_end = 0; // after the '>' of the start tag
	int close_start = -1; // start of the end tag, -1 for <x />
	int end = 0; // after the whole element
	int parent = -1;
	Vector<UXMLSourceAttribute> attributes;
	Vector<int> children;
};

class VisualTreeAsset : public Resource {
	GDCLASS(VisualTreeAsset, Resource);

public:
	struct Node {
		String tag; // without namespace prefix
		Vector<Pair<String, String>> attributes;
		Vector<int> children;
		int parent = -1;
		int line = 0;
		// Index of the node in the text that was parsed, -1 for nodes made after that. Used to write unchanged parts
		// of a file back exactly as they were.
		int origin = -1;

		String get_attribute(const String &p_name, const String &p_default = String()) const;
		bool has_attribute(const String &p_name) const;
	};

private:
	// Where each parsed element sits in the text (byte offsets), so that saving only changes what was edited.
	typedef UXMLSourceAttribute SourceAttribute;
	typedef UXMLSourceNode SourceNode;
	Vector<SourceNode> source_nodes;
	Vector<uint8_t> source_bytes;

	Vector<Node> nodes; // nodes[0] is the UXML root
	HashMap<String, String> templates; // name -> resolved path
	Vector<String> errors;
	String source_text;
	String base_dir;

	static int instantiate_depth;

	void _report(const String &p_message, int p_line);
	void _collect_templates();
#ifdef TOOLS_ENABLED
	void _compact(const Vector<bool> &p_removed);
	int _clone_subtree(int p_index, int p_new_parent, int p_position);
	String _serialize_fresh() const;
	String _slice(int p_from, int p_to) const;
	bool _is_unchanged(int p_index, Vector<int8_t> &r_cache) const;
	void _emit_node(int p_index, String &r_out, const String &p_indent, const String &p_prefix, const String &p_unit, Vector<int8_t> &r_cache) const;
	void _emit_new_node(int p_index, String &r_out, const String &p_indent, const String &p_prefix, const String &p_unit, Vector<int8_t> &r_cache) const;
	String _patched_start_tag(int p_index, bool p_has_children) const;
#endif
	Control *_build_element(int p_index, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root);
	void _build_children(int p_index, Control *p_parent_element, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root);

protected:
	static void _bind_methods();

public:
	Error parse(const String &p_text, const String &p_path = String());

	// A TemplateContainer (a VisualElement) holding everything below the UXML root.
	VisualElement *instantiate();

#ifdef TOOLS_ENABLED
	// Editing, used by the UI Builder window. Indices refer to get_nodes(); node 0 is the UXML root and cannot be removed.
	int add_node(int p_parent, const String &p_tag, int p_position = -1);
	void remove_node(int p_index);
	int duplicate_node(int p_index);
	// Moves a node (with its children) below p_new_parent at p_position (-1 = last). Returns the node's new index or -1.
	int move_node(int p_index, int p_new_parent, int p_position);
	void set_node_attribute(int p_index, const String &p_name, const String &p_value);
	bool is_in_subtree(int p_node, int p_ancestor) const;
	// UXML text of the current content. Parts that were not edited keep their original text (indentation, line breaks,
	// namespaces, comments); only edited elements are written again.
	String serialize() const;
	// Meta keys that tag every built control with its asset and node index (for picking in the viewport).
	static const char *META_ASSET;
	static const char *META_NODE;
#endif

	Error parse_text(const String &p_text);
	PackedStringArray get_errors() const;
	String get_source_text() const { return source_text; }
	int get_node_count() const { return nodes.size(); }
	const Vector<Node> &get_nodes() const { return nodes; }
};
