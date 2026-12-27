/**************************************************************************/
/*  visual_tree_asset.cpp                                                 */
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

#include "visual_tree_asset.h"

#include "ui_binding.h"
#include "ui_list_view.h"
#include "ui_min_max_slider.h"
#include "ui_style_engine.h"
#include "ui_tree_view.h"

#include "core/io/resource_loader.h"
#include "core/io/xml_parser.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/hash_set.h"
#include "scene/gui/base_button.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/foldable_container.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/progress_bar.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/slider.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tab_container.h"
#include "scene/gui/text_edit.h"
#include "scene/gui/texture_rect.h"

using namespace UITK;

int VisualTreeAsset::instantiate_depth = 0;

String VisualTreeAsset::Node::get_attribute(const String &p_name, const String &p_default) const {
	for (const Pair<String, String> &a : attributes) {
		if (a.first == p_name) {
			return a.second;
		}
	}
	return p_default;
}

bool VisualTreeAsset::Node::has_attribute(const String &p_name) const {
	for (const Pair<String, String> &a : attributes) {
		if (a.first == p_name) {
			return true;
		}
	}
	return false;
}

void VisualTreeAsset::_report(const String &p_message, int p_line) {
	const String where = get_path().is_empty() ? String("UXML") : get_path();
	const String text = vformat("%s:%d: %s", where, p_line, p_message);
	errors.push_back(text);
	WARN_PRINT(text);
}

// `ui:Label`, `engine:Label` and `UnityEngine.UIElements.Label` all become `Label`.
static String _simple_tag(const String &p_tag) {
	String t = p_tag;
	const int colon = t.rfind_char(':');
	if (colon >= 0) {
		t = t.substr(colon + 1);
	}
	const int dot = t.rfind_char('.');
	if (dot >= 0) {
		t = t.substr(dot + 1);
	}
	return t;
}

// Finds the next occurrence of p_byte at or after p_from.
static int _find_byte(const Vector<uint8_t> &p_bytes, int p_from, uint8_t p_byte) {
	for (int i = MAX(p_from, 0); i < p_bytes.size(); i++) {
		if (p_bytes[i] == p_byte) {
			return i;
		}
	}
	return p_bytes.size();
}

static bool _is_space_byte(uint8_t p_byte) {
	return p_byte == ' ' || p_byte == '\t' || p_byte == '\n' || p_byte == '\r';
}

static String _utf8_slice(const Vector<uint8_t> &p_bytes, int p_from, int p_to) {
	p_from = CLAMP(p_from, 0, p_bytes.size());
	p_to = CLAMP(p_to, p_from, p_bytes.size());
	return String::utf8((const char *)p_bytes.ptr() + p_from, p_to - p_from);
}

// Reads the start tag that begins at p_start ('<'): returns the position after its '>' and records where each
// attribute sits. Quotes are respected, so a '>' inside a value does not end the tag.
static int _end_of_start_tag(const Vector<uint8_t> &p_bytes, int p_start, Vector<UXMLSourceAttribute> &r_attributes) {
	const int size = p_bytes.size();
	int i = p_start + 1;
	while (i < size && !_is_space_byte(p_bytes[i]) && p_bytes[i] != '/' && p_bytes[i] != '>') {
		i++;
	}
	while (i < size) {
		while (i < size && _is_space_byte(p_bytes[i])) {
			i++;
		}
		if (i >= size) {
			break;
		}
		if (p_bytes[i] == '>') {
			return i + 1;
		}
		if (p_bytes[i] == '/') {
			i++;
			continue;
		}
		UXMLSourceAttribute attribute;
		attribute.name_start = i;
		while (i < size && p_bytes[i] != '=' && !_is_space_byte(p_bytes[i]) && p_bytes[i] != '>' && p_bytes[i] != '/') {
			i++;
		}
		attribute.name = _utf8_slice(p_bytes, attribute.name_start, i);
		while (i < size && _is_space_byte(p_bytes[i])) {
			i++;
		}
		if (i >= size || p_bytes[i] != '=') {
			continue; // not a well formed attribute; the XML parser reports it
		}
		i++;
		while (i < size && _is_space_byte(p_bytes[i])) {
			i++;
		}
		if (i >= size || (p_bytes[i] != '"' && p_bytes[i] != '\'')) {
			continue;
		}
		const uint8_t quote = p_bytes[i];
		attribute.value_start = i + 1;
		attribute.value_end = _find_byte(p_bytes, attribute.value_start, quote);
		attribute.value = _utf8_slice(p_bytes, attribute.value_start, attribute.value_end).xml_unescape();
		r_attributes.push_back(attribute);
		i = attribute.value_end + 1;
	}
	return size;
}

Error VisualTreeAsset::parse(const String &p_text, const String &p_path) {
	nodes.clear();
	templates.clear();
	errors.clear();
	source_nodes.clear();
	source_text = p_text;
	base_dir = p_path.is_empty() ? String() : p_path.get_base_dir();

	Ref<XMLParser> xml;
	xml.instantiate();
	source_bytes = p_text.to_utf8_buffer();
	const Error open_err = xml->open_buffer(source_bytes);
	if (open_err != OK) {
		_report("Cannot read the file as XML", 1);
		return open_err;
	}

	Vector<int> stack;
	Error err;
	while ((err = xml->read()) == OK) {
		const XMLParser::NodeType type = xml->get_node_type();
		if (type == XMLParser::NODE_ELEMENT) {
			Node node;
			node.tag = _simple_tag(xml->get_node_name());
			node.line = xml->get_current_line();
			node.origin = nodes.size();
			SourceNode source;
			source.qname = xml->get_node_name();
			source.tag = node.tag;
			source.tag_start = _find_byte(source_bytes, (int)xml->get_node_offset(), '<');
			source.tag_end = _end_of_start_tag(source_bytes, source.tag_start, source.attributes);
			source.end = source.tag_end;
			node.parent = stack.is_empty() ? -1 : stack[stack.size() - 1];
			for (int i = 0; i < xml->get_attribute_count(); i++) {
				const String name = xml->get_attribute_name(i);
				if (name.begins_with("xmlns") || name.begins_with("xsi:")) {
					continue;
				}
				node.attributes.push_back(Pair<String, String>(name, xml->get_attribute_value(i)));
			}
			const int index = nodes.size();
			if (node.parent >= 0) {
				nodes.write[node.parent].children.push_back(index);
			} else if (!nodes.is_empty()) {
				_report("A UXML file has exactly one root element", node.line);
				return ERR_PARSE_ERROR;
			}
			source.parent = node.parent;
			if (node.parent >= 0) {
				source_nodes.write[node.parent].children.push_back(index);
			}
			nodes.push_back(node);
			source_nodes.push_back(source);
			if (!xml->is_empty()) {
				stack.push_back(index);
			}
		} else if (type == XMLParser::NODE_ELEMENT_END) {
			if (!stack.is_empty()) {
				SourceNode &closed = source_nodes.write[stack[stack.size() - 1]];
				closed.close_start = _find_byte(source_bytes, (int)xml->get_node_offset(), '<');
				closed.end = _find_byte(source_bytes, closed.close_start, '>') + 1;
				stack.remove_at(stack.size() - 1);
			}
		}
	}
	if (err != ERR_FILE_EOF) {
		_report("The XML is not well formed", xml->get_current_line());
		return ERR_PARSE_ERROR;
	}
	if (nodes.is_empty() || nodes[0].tag != "UXML") {
		_report("The root element must be <ui:UXML>", nodes.is_empty() ? 1 : nodes[0].line);
		return ERR_PARSE_ERROR;
	}
	_collect_templates();
	return OK;
}

void VisualTreeAsset::_collect_templates() {
	templates.clear();
	for (int i = 1; i < nodes.size(); i++) {
		const Node &n = nodes[i];
		if (n.tag == "Template") {
			const String name = n.get_attribute("name");
			const String src = n.get_attribute("src");
			if (name.is_empty() || src.is_empty()) {
				_report("<Template> needs 'name' and 'src'", n.line);
			} else {
				templates[name] = resolve_asset_path(src, base_dir);
			}
		}
	}
}

Error VisualTreeAsset::parse_text(const String &p_text) {
	return parse(p_text, get_path());
}

PackedStringArray VisualTreeAsset::get_errors() const {
	PackedStringArray out;
	for (const String &e : errors) {
		out.push_back(e);
	}
	return out;
}

static String _sanitize_node_name(const String &p_name) {
	String out = p_name;
	for (const char *bad : { ".", ":", "/", "\"", "%", "@" }) {
		out = out.replace(bad, "_");
	}
	return out;
}

static bool _attr_bool(const String &p_value, bool p_default) {
	const String v = p_value.strip_edges().to_lower();
	if (v == "true") {
		return true;
	}
	if (v == "false") {
		return false;
	}
	return p_default;
}

static void _hook_states(Control *p_control, VisualElement *p_state_root) {
	Element::set_states_hooked(p_control);
	const ObjectID id = p_control->get_instance_id();
	auto bind = [&](const StringName &p_signal, int p_bit, bool p_on) {
		p_control->connect(p_signal, callable_mp(p_state_root, &VisualElement::_element_state_changed).bind((uint64_t)id, p_bit, p_on));
	};
	bind("mouse_entered", STATE_HOVER, true);
	bind("mouse_exited", STATE_HOVER, false);
	bind("focus_entered", STATE_FOCUS, true);
	bind("focus_exited", STATE_FOCUS, false);
	if (BaseButton *button = Object::cast_to<BaseButton>(p_control)) {
		bind("button_down", STATE_ACTIVE, true);
		bind("button_up", STATE_ACTIVE, false);
		if (button->is_toggle_mode()) {
			button->connect("toggled", callable_mp(p_state_root, &VisualElement::_element_toggled).bind((uint64_t)id));
			if (button->is_pressed()) {
				Element::set_state_bit(p_control, STATE_CHECKED, true);
			}
		}
		if (button->is_disabled()) {
			Element::set_state_bit(p_control, STATE_DISABLED, true);
		}
	}
}

static bool _is_labeled_field(const String &p_tag) {
	for (const char *tag : { "TextField", "Slider", "SliderInt", "MinMaxSlider", "DropdownField", "EnumField", "IntegerField", "LongField", "FloatField", "DoubleField" }) {
		if (p_tag == tag) {
			return true;
		}
	}
	return false;
}

// Creates the Godot control for one UXML tag. p_content receives the control that takes the children (usually the
// element itself; for ScrollView and Foldout an inner VisualElement).
static Control *_create_for_tag(const VisualTreeAsset::Node &p_node, const String &p_tag, const HashMap<String, String> &p_attrs, Control *&r_content, Vector<String> &r_warnings, const String &p_base_dir) {
	auto attr = [&](const String &p_name, const String &p_default = String()) {
		HashMap<String, String>::ConstIterator it = p_attrs.find(p_name);
		return it == p_attrs.end() ? p_default : it->value;
	};
	auto has = [&](const String &p_name) { return p_attrs.has(p_name); };

	Control *c = nullptr;
	r_content = nullptr;

	if (p_tag == "VisualElement" || p_tag == "TemplateContainer" || p_tag == "Box" || p_tag == "GroupBox" || p_tag == "Toolbar" || p_tag == "PopupWindow") {
		VisualElement *ve = memnew(VisualElement);
		if (p_tag == "Box") {
			Element::add_class(ve, "unity-box");
		} else if (p_tag == "GroupBox") {
			Element::add_class(ve, "unity-group-box");
		}
		c = ve;
	} else if (p_tag == "Label") {
		Label *l = memnew(Label);
		l->set_text(attr("text"));
		l->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		c = l;
	} else if (p_tag == "Button" || p_tag == "RepeatButton") {
		Button *b = memnew(Button);
		b->set_text(attr("text"));
		b->set_focus_mode(Control::FOCUS_ALL);
		c = b;
	} else if (p_tag == "TextField") {
		if (_attr_bool(attr("multiline"), false)) {
			TextEdit *t = memnew(TextEdit);
			t->set_text(attr("value", attr("text")));
			t->set_editable(!_attr_bool(attr("readonly"), false));
			c = t;
		} else {
			LineEdit *e = memnew(LineEdit);
			e->set_text(attr("value", attr("text")));
			e->set_secret(_attr_bool(attr("password"), false));
			e->set_editable(!_attr_bool(attr("readonly"), false));
			if (has("max-length") && attr("max-length").is_valid_int()) {
				e->set_max_length(MAX(0, attr("max-length").to_int()));
			}
			c = e;
		}
	} else if (p_tag == "Toggle") {
		CheckBox *cb = memnew(CheckBox);
		cb->set_text(attr("label", attr("text")));
		cb->set_pressed_no_signal(_attr_bool(attr("value"), false));
		c = cb;
	} else if (p_tag == "Slider" || p_tag == "SliderInt") {
		Slider *s;
		const bool vertical = attr("direction").to_lower() == "vertical";
		if (vertical) {
			s = memnew(VSlider);
		} else {
			s = memnew(HSlider);
		}
		const bool is_int = p_tag == "SliderInt";
		s->set_min(attr("low-value", "0").to_float());
		s->set_max(attr("high-value", is_int ? "10" : "10").to_float());
		s->set_step(is_int ? 1.0 : 0.0);
		s->set_value_no_signal(attr("value", "0").to_float());
		c = s;
	} else if (p_tag == "MinMaxSlider") {
		MinMaxSlider *mm = memnew(MinMaxSlider);
		const float low = attr("low-limit", "0").to_float();
		const float high = attr("high-limit", "10").to_float();
		mm->set_low_limit(low);
		mm->set_high_limit(high);
		mm->set_value_no_signal(Vector2(attr("min-value", String::num(low)).to_float(), attr("max-value", String::num(high)).to_float()));
		c = mm;
	} else if (p_tag == "ProgressBar") {
		ProgressBar *pb = memnew(ProgressBar);
		pb->set_min(attr("low-value", "0").to_float());
		pb->set_max(attr("high-value", "100").to_float());
		pb->set_value(attr("value", "0").to_float());
		pb->set_show_percentage(false);
		c = pb;
	} else if (p_tag == "DropdownField") {
		OptionButton *ob = memnew(OptionButton);
		for (const String &choice : attr("choices").split(",")) {
			ob->add_item(choice.strip_edges());
		}
		if (attr("index").is_valid_int() && ob->get_item_count() > 0) {
			ob->select(CLAMP(attr("index").to_int(), 0, ob->get_item_count() - 1));
		}
		c = ob;
	} else if (p_tag == "RadioButton") {
		CheckBox *cb = memnew(CheckBox);
		cb->set_text(attr("label", attr("text")));
		cb->set_pressed_no_signal(_attr_bool(attr("value"), false));
		Element::add_class(cb, "unity-radio-button");
		c = cb;
	} else if (p_tag == "RadioButtonGroup") {
		VisualElement *group_element = memnew(VisualElement);
		Element::add_class(group_element, "unity-radio-button-group");
		Ref<ButtonGroup> group;
		group.instantiate();
		group_element->set_meta("_uitk_radio_group", group);
		const int selected = attr("value", "-1").to_int();
		int index = 0;
		if (has("choices")) {
			for (const String &choice : attr("choices").split(",")) {
				CheckBox *cb = memnew(CheckBox);
				cb->set_text(choice.strip_edges());
				cb->set_button_group(group);
				Element::set_type(cb, "RadioButton");
				Element::add_class(cb, "unity-radio-button");
				group_element->add_child(cb);
				cb->set_pressed_no_signal(index == selected);
				index++;
			}
		}
		c = group_element;
	} else if (p_tag == "IntegerField" || p_tag == "LongField" || p_tag == "FloatField" || p_tag == "DoubleField") {
		SpinBox *sb = memnew(SpinBox);
		const bool is_int = p_tag == "IntegerField" || p_tag == "LongField";
		sb->set_min(-1e12);
		sb->set_max(1e12);
		sb->set_step(is_int ? 1.0 : 0.0001);
		sb->set_update_on_text_changed(true);
		sb->set_value_no_signal(attr("value", "0").to_float());
		sb->set_editable(!_attr_bool(attr("readonly"), false));
		c = sb;
	} else if (p_tag == "EnumField") {
		OptionButton *ob = memnew(OptionButton);
		for (const String &choice : attr("choices").split(",", false)) {
			ob->add_item(choice.strip_edges());
		}
		if (has("type") && attr("choices").is_empty()) {
			r_warnings.push_back("EnumField 'type' cannot be resolved from UXML; set the entries with the 'choices' attribute or from code");
		}
		if (attr("index").is_valid_int() && ob->get_item_count() > 0) {
			ob->select(CLAMP(attr("index").to_int(), 0, ob->get_item_count() - 1));
		}
		c = ob;
	} else if (p_tag == "Foldout") {
		FoldableContainer *fc = memnew(FoldableContainer);
		fc->set_title(attr("text"));
		fc->set_folded(!_attr_bool(attr("value"), true));
		VisualElement *content = memnew(VisualElement);
		Element::add_class(content, "unity-foldout__content");
		fc->add_child(content);
		r_content = content;
		c = fc;
	} else if (p_tag == "ScrollView") {
		ScrollContainer *sc = memnew(ScrollContainer);
		const String mode = attr("mode", "vertical").to_lower();
		if (mode == "vertical") {
			sc->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		} else if (mode == "horizontal") {
			sc->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		}
		VisualElement *content = memnew(VisualElement);
		Element::add_class(content, "unity-scroll-view__content-container");
		content->set_h_size_flags(mode == "vertical" ? Control::SIZE_EXPAND_FILL : Control::SIZE_FILL);
		sc->add_child(content);
		r_content = content;
		c = sc;
	} else if (p_tag == "ListView") {
		ListView *lv = memnew(ListView);
		lv->set_fixed_item_height(attr("fixed-item-height", "22").to_float());
		const String selection = attr("selection-type", "Single").to_lower();
		lv->set_selection_type(selection == "none" ? ListView::SELECTION_NONE : (selection == "multiple" ? ListView::SELECTION_MULTIPLE : ListView::SELECTION_SINGLE));
		lv->set_show_alternating_row_backgrounds(attr("show-alternating-row-backgrounds", "None").to_lower() != "none");
		if (has("item-template")) {
			const String path = resolve_asset_path(attr("item-template"), p_base_dir);
			Ref<VisualTreeAsset> item_asset;
			if (ResourceLoader::exists(path)) {
				item_asset = ResourceLoader::load(path, "VisualTreeAsset");
			}
			if (item_asset.is_valid()) {
				lv->set_item_template(item_asset);
			} else {
				r_warnings.push_back(vformat("ListView item-template '%s' not found", path));
			}
		}
		if (attr("virtualization-method", "FixedHeight").to_lower() == "dynamicheight") {
			r_warnings.push_back("ListView virtualization-method DynamicHeight is not supported; rows use fixed-item-height");
		}
		for (const char *unsupported : { "reorderable", "show-add-remove-footer", "show-foldout-header" }) {
			if (has(unsupported) && _attr_bool(attr(unsupported), false)) {
				r_warnings.push_back(vformat("The '%s' attribute of ListView is not supported yet", unsupported));
			}
		}
		c = lv;
	} else if (p_tag == "TreeView") {
		TreeView *tv = memnew(TreeView);
		tv->set_fixed_item_height(attr("fixed-item-height", "22").to_float());
		const String selection = attr("selection-type", "Single").to_lower();
		tv->set_selection_type(selection == "none" ? ListView::SELECTION_NONE : (selection == "multiple" ? ListView::SELECTION_MULTIPLE : ListView::SELECTION_SINGLE));
		tv->set_show_alternating_row_backgrounds(attr("show-alternating-row-backgrounds", "None").to_lower() != "none");
		c = tv;
	} else if (p_tag == "Image") {
		TextureRect *tr = memnew(TextureRect);
		const String source = attr("image", attr("sprite", attr("src")));
		if (!source.is_empty()) {
			const String path = resolve_asset_path(source, String());
			if (ResourceLoader::exists(path)) {
				tr->set_texture(ResourceLoader::load(path));
			} else {
				r_warnings.push_back(vformat("Image '%s' not found", path));
			}
		}
		tr->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
		tr->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
		tr->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		c = tr;
	} else if (p_tag == "TwoPaneSplitView") {
		if (attr("orientation").to_lower() == "vertical") {
			c = memnew(VSplitContainer);
		} else {
			c = memnew(HSplitContainer);
		}
	} else if (p_tag == "TabView") {
		c = memnew(TabContainer);
	} else if (p_tag == "Tab") {
		VisualElement *ve = memnew(VisualElement);
		ve->set_name(_sanitize_node_name(attr("label", attr("name", "Tab"))));
		c = ve;
	} else {
		r_warnings.push_back(vformat("Element <%s> is not supported yet and was replaced by a plain VisualElement", p_tag));
		c = memnew(VisualElement);
	}

	if (r_content == nullptr) {
		r_content = c;
	}
	return c;
}

Control *VisualTreeAsset::_build_element(int p_index, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root) {
	const Node &node = nodes[p_index];

	HashMap<String, String> attrs;
	for (const Pair<String, String> &a : node.attributes) {
		attrs[a.first] = a.second;
	}
	{
		HashMap<String, HashMap<String, String>>::ConstIterator it = p_overrides.find(attrs.has("name") ? attrs["name"] : String());
		if (it != p_overrides.end() && attrs.has("name")) {
			for (const KeyValue<String, String> &kv : it->value) {
				attrs[kv.key] = kv.value;
			}
		}
	}

	Control *content = nullptr;
	Vector<String> warnings;
	Control *c = _create_for_tag(node, node.tag, attrs, content, warnings, base_dir);
	for (const String &w : warnings) {
		_report(w, node.line);
	}

	for (const char *unsupported : { "tabindex", "delegates-focus", "language-direction", "usage-hints", "data-source-type" }) {
		if (attrs.has(unsupported)) {
			_report(vformat("The '%s' attribute of <%s> is not supported and was ignored", unsupported, node.tag), node.line);
		}
	}

	Element::set_type(c, node.tag == "TemplateContainer" ? String("TemplateContainer") : node.tag);
	if (attrs.has("name")) {
		Element::set_name(c, attrs["name"]);
		if (!(Object::cast_to<VisualElement>(c) && node.tag == "Tab")) {
			c->set_name(_sanitize_node_name(attrs["name"]));
		}
	}
	if (attrs.has("class")) {
		PackedStringArray classes;
		for (const String &cls : attrs["class"].split(" ", false)) {
			classes.push_back(cls);
		}
		Element::set_classes(c, classes);
	}
	if (attrs.has("style")) {
		Element::set_inline_style(c, attrs["style"], get_path());
	}
	if (attrs.has("tooltip")) {
		c->set_tooltip_text(attrs["tooltip"]);
	}
	if (attrs.has("focusable")) {
		c->set_focus_mode(_attr_bool(attrs["focusable"], true) ? Control::FOCUS_ALL : Control::FOCUS_NONE);
	}
	if (attrs.has("picking-mode") && attrs["picking-mode"].to_lower() == "ignore") {
		c->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	}
	if (attrs.has("enabled") && !_attr_bool(attrs["enabled"], true)) {
		if (BaseButton *b = Object::cast_to<BaseButton>(c)) {
			b->set_disabled(true);
		}
		Element::set_state_bit(c, STATE_DISABLED, true);
	}
	if (attrs.has("data-source-path")) {
		Binding::set_data_source_path(c, attrs["data-source-path"]);
	}
	if (attrs.has("data-source")) {
		const String source_path = resolve_asset_path(attrs["data-source"], base_dir);
		Ref<Resource> source_resource;
		if (ResourceLoader::exists(source_path)) {
			source_resource = ResourceLoader::load(source_path);
		}
		if (source_resource.is_valid()) {
			Binding::set_data_source(c, source_resource);
		} else {
			_report(vformat("data-source '%s' not found", source_path), node.line);
		}
	}
	if (attrs.has("binding-path")) {
		c->set_meta("_uitk_binding_path", attrs["binding-path"]);
	}

#ifdef TOOLS_ENABLED
	c->set_meta(META_ASSET, (uint64_t)get_instance_id());
	c->set_meta(META_NODE, p_index);
#endif
	// A `label` puts a Label in front of the field, like Unity's BaseField. The field control keeps its name, classes and
	// style, so Q<TextField>("x") still returns the input; a plain row VisualElement (type BaseField) holds both.
	Control *host = p_parent_content;
	if (attrs.has("label") && !attrs["label"].is_empty() && _is_labeled_field(node.tag)) {
		VisualElement *row = memnew(VisualElement);
		Element::set_type(row, "BaseField");
		Element::add_class(row, "unity-base-field");
		Label *caption = memnew(Label);
		caption->set_text(attrs["label"]);
		caption->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		Element::set_type(caption, "Label");
		Element::add_class(caption, "unity-base-field__label");
		row->add_child(caption);
		Element::add_class(c, "unity-base-field__input");
		p_parent_content->add_child(row);
		_hook_states(row, p_state_root);
		host = row;
	} else if (node.tag == "RadioButton" && p_parent_content->has_meta("_uitk_radio_group")) {
		if (CheckBox *radio = Object::cast_to<CheckBox>(c)) {
			radio->set_button_group(Ref<ButtonGroup>(p_parent_content->get_meta("_uitk_radio_group")));
		}
	}
	host->add_child(c);
	_hook_states(c, p_state_root);
	_build_children(p_index, c, content, p_overrides, p_state_root);
	return c;
}

void VisualTreeAsset::_build_children(int p_index, Control *p_parent_element, Control *p_parent_content, const HashMap<String, HashMap<String, String>> &p_overrides, VisualElement *p_state_root) {
	for (int child : nodes[p_index].children) {
		const Node &n = nodes[child];
		if (n.tag == "Style") {
			const String src = n.get_attribute("src");
			const String path = resolve_asset_path(src, base_dir);
			if (path.is_empty() || !ResourceLoader::exists(path)) {
				_report(vformat("Style sheet '%s' not found (resolved to '%s')", src, path), n.line);
				continue;
			}
			Ref<StyleSheet> sheet = ResourceLoader::load(path, "StyleSheet");
			if (sheet.is_null()) {
				_report(vformat("Cannot load style sheet '%s'", path), n.line);
				continue;
			}
			Element::add_style_sheet(p_parent_element, sheet);
		} else if (n.tag == "Template" || n.tag == "AttributeOverrides") {
			continue;
		} else if (n.tag == "Bindings") {
			for (int binding_index : n.children) {
				const Node &b = nodes[binding_index];
				if (b.tag != "DataBinding") {
					_report(vformat("Element <%s> inside <Bindings> is not supported", b.tag), b.line);
					continue;
				}
				const String property = b.get_attribute("property");
				if (property.is_empty()) {
					_report("<DataBinding> needs a 'property' attribute", b.line);
					continue;
				}
				if (!b.get_attribute("source-to-ui-converters").is_empty() || !b.get_attribute("ui-to-source-converters").is_empty()) {
					_report("Binding converters in UXML are not supported; use UIBinding.add_binding with callables", b.line);
				}
				Binding::add_binding(p_parent_element, property, b.get_attribute("data-source-path"), Binding::mode_from_string(b.get_attribute("binding-mode")));
			}
			continue;
		} else if (n.tag == "Instance") {
			const String template_name = n.get_attribute("template");
			if (!templates.has(template_name)) {
				_report(vformat("Template '%s' is not declared with <Template>", template_name), n.line);
				continue;
			}
			const String path = templates[template_name];
			if (instantiate_depth >= 16) {
				_report("Templates are nested too deep (is a template using itself?)", n.line);
				continue;
			}
			if (!ResourceLoader::exists(path)) {
				_report(vformat("Template file '%s' not found", path), n.line);
				continue;
			}
			Ref<VisualTreeAsset> other = ResourceLoader::load(path, "VisualTreeAsset");
			if (other.is_null()) {
				_report(vformat("Cannot load template '%s'", path), n.line);
				continue;
			}
			instantiate_depth++;
			VisualElement *inst = other->instantiate();
			instantiate_depth--;
			if (inst == nullptr) {
				continue;
			}
			// Attribute overrides: <ui:AttributeOverrides element-name="x" text="..."/> below the instance.
			// They are applied on the instantiated tree by element name.
			for (int o : n.children) {
				const Node &ov = nodes[o];
				if (ov.tag != "AttributeOverrides") {
					continue;
				}
				Control *target = StyleEngine::query(inst, "#" + ov.get_attribute("element-name"));
				if (target == nullptr) {
					_report(vformat("AttributeOverrides: no element named '%s' in template '%s'", ov.get_attribute("element-name"), template_name), ov.line);
					continue;
				}
				for (const Pair<String, String> &a : ov.attributes) {
					if (a.first == "element-name") {
						continue;
					}
					if (a.first == "text") {
						if (Label *l = Object::cast_to<Label>(target)) {
							l->set_text(a.second);
						} else if (Button *b = Object::cast_to<Button>(target)) {
							b->set_text(a.second);
						}
					} else if (a.first == "class") {
						PackedStringArray classes;
						for (const String &cls : a.second.split(" ", false)) {
							classes.push_back(cls);
						}
						Element::set_classes(target, classes);
					} else if (a.first == "style") {
						Element::set_inline_style(target, a.second, path);
					} else if (a.first == "tooltip") {
						target->set_tooltip_text(a.second);
					} else {
						_report(vformat("AttributeOverrides: attribute '%s' is not supported yet", a.first), ov.line);
					}
				}
			}
			if (n.has_attribute("name")) {
				Element::set_name(inst, n.get_attribute("name"));
				inst->set_name(_sanitize_node_name(n.get_attribute("name")));
			}
			if (n.has_attribute("class")) {
				PackedStringArray classes;
				for (const String &cls : n.get_attribute("class").split(" ", false)) {
					classes.push_back(cls);
				}
				Element::set_classes(inst, classes);
			}
			if (n.has_attribute("style")) {
				Element::set_inline_style(inst, n.get_attribute("style"), get_path());
			}
#ifdef TOOLS_ENABLED
			inst->set_meta(META_ASSET, (uint64_t)get_instance_id());
			inst->set_meta(META_NODE, child);
#endif
			p_parent_content->add_child(inst);
			_hook_states(inst, p_state_root);
		} else {
			_build_element(child, p_parent_content, p_overrides, p_state_root);
		}
	}
}

VisualElement *VisualTreeAsset::instantiate() {
	ERR_FAIL_COND_V_MSG(nodes.is_empty(), nullptr, "The UXML file has no content (parse errors?).");
	VisualElement *root = memnew(VisualElement);
	Element::set_type(root, "TemplateContainer");
	root->set_name("TemplateContainer");
	root->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	root->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	HashMap<String, HashMap<String, String>> overrides;
	_build_children(0, root, root, overrides, root);
	return root;
}

void VisualTreeAsset::_bind_methods() {
	ClassDB::bind_method(D_METHOD("parse_text", "text"), &VisualTreeAsset::parse_text);
	ClassDB::bind_method(D_METHOD("instantiate"), &VisualTreeAsset::instantiate);
	ClassDB::bind_method(D_METHOD("get_errors"), &VisualTreeAsset::get_errors);
	ClassDB::bind_method(D_METHOD("get_source_text"), &VisualTreeAsset::get_source_text);
}

#ifdef TOOLS_ENABLED

const char *VisualTreeAsset::META_ASSET = "_uitk_asset";
const char *VisualTreeAsset::META_NODE = "_uitk_node";

bool VisualTreeAsset::is_in_subtree(int p_node, int p_ancestor) const {
	for (int n = p_node; n >= 0 && n < nodes.size(); n = nodes[n].parent) {
		if (n == p_ancestor) {
			return true;
		}
	}
	return false;
}

int VisualTreeAsset::add_node(int p_parent, const String &p_tag, int p_position) {
	ERR_FAIL_INDEX_V(p_parent, nodes.size(), -1);
	Node node;
	node.tag = p_tag;
	node.parent = p_parent;
	const int index = nodes.size();
	nodes.push_back(node);
	Vector<int> &siblings = nodes.write[p_parent].children;
	if (p_position < 0 || p_position > siblings.size()) {
		siblings.push_back(index);
	} else {
		siblings.insert(p_position, index);
	}
	return index;
}

void VisualTreeAsset::_compact(const Vector<bool> &p_removed) {
	Vector<int> remap;
	remap.resize(nodes.size());
	int next = 0;
	for (int i = 0; i < nodes.size(); i++) {
		remap.write[i] = p_removed[i] ? -1 : next++;
	}
	Vector<Node> out;
	for (int i = 0; i < nodes.size(); i++) {
		if (p_removed[i]) {
			continue;
		}
		Node n = nodes[i];
		n.parent = n.parent >= 0 ? remap[n.parent] : -1;
		Vector<int> kids;
		for (int c : n.children) {
			if (remap[c] >= 0) {
				kids.push_back(remap[c]);
			}
		}
		n.children = kids;
		out.push_back(n);
	}
	nodes = out;
}

void VisualTreeAsset::remove_node(int p_index) {
	ERR_FAIL_INDEX(p_index, nodes.size());
	ERR_FAIL_COND_MSG(p_index == 0, "The UXML root cannot be removed.");
	Vector<bool> removed;
	removed.resize(nodes.size());
	for (int i = 0; i < nodes.size(); i++) {
		removed.write[i] = is_in_subtree(i, p_index);
	}
	_compact(removed);
	_collect_templates();
}

int VisualTreeAsset::_clone_subtree(int p_index, int p_new_parent, int p_position) {
	const Node source = nodes[p_index];
	const int copy = add_node(p_new_parent, source.tag, p_position);
	nodes.write[copy].attributes = source.attributes;
	for (int child : source.children) {
		_clone_subtree(child, copy, -1);
	}
	return copy;
}

int VisualTreeAsset::duplicate_node(int p_index) {
	ERR_FAIL_INDEX_V(p_index, nodes.size(), -1);
	ERR_FAIL_COND_V(p_index == 0, -1);
	const int parent = nodes[p_index].parent;
	const int position = nodes[parent].children.find(p_index) + 1;
	const int copy = _clone_subtree(p_index, parent, position);
	_collect_templates();
	return copy;
}

int VisualTreeAsset::move_node(int p_index, int p_new_parent, int p_position) {
	ERR_FAIL_INDEX_V(p_index, nodes.size(), -1);
	ERR_FAIL_INDEX_V(p_new_parent, nodes.size(), -1);
	ERR_FAIL_COND_V(p_index == 0, -1);
	ERR_FAIL_COND_V_MSG(is_in_subtree(p_new_parent, p_index), -1, "A node cannot be moved into itself.");
	const int old_parent = nodes[p_index].parent;
	Vector<int> &old_siblings = nodes.write[old_parent].children;
	const int old_position = old_siblings.find(p_index);
	old_siblings.remove_at(old_position);
	int position = p_position;
	if (old_parent == p_new_parent && position > old_position) {
		position--;
	}
	Vector<int> &siblings = nodes.write[p_new_parent].children;
	if (position < 0 || position > siblings.size()) {
		siblings.push_back(p_index);
	} else {
		siblings.insert(position, p_index);
	}
	nodes.write[p_index].parent = p_new_parent;
	return p_index;
}

void VisualTreeAsset::set_node_attribute(int p_index, const String &p_name, const String &p_value) {
	ERR_FAIL_INDEX(p_index, nodes.size());
	Vector<Pair<String, String>> &attrs = nodes.write[p_index].attributes;
	for (int i = 0; i < attrs.size(); i++) {
		if (attrs[i].first == p_name) {
			if (p_value.is_empty()) {
				attrs.remove_at(i);
			} else {
				attrs.write[i].second = p_value;
			}
			_collect_templates();
			return;
		}
	}
	if (!p_value.is_empty()) {
		attrs.push_back(Pair<String, String>(p_name, p_value));
	}
	_collect_templates();
}

static String _xml_escape(const String &p_text) {
	return p_text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;");
}

String VisualTreeAsset::_serialize_fresh() const {
	String out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
	if (nodes.is_empty()) {
		return out + "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\" />\n";
	}
	// Written iteratively with an explicit stack: (node, depth, closing).
	struct Entry {
		int node;
		int depth;
		bool closing;
	};
	Vector<Entry> stack;
	stack.push_back({ 0, 0, false });
	while (!stack.is_empty()) {
		const Entry e = stack[stack.size() - 1];
		stack.remove_at(stack.size() - 1);
		const Node &n = nodes[e.node];
		const String indent = String("    ").repeat(e.depth);
		if (e.closing) {
			out += indent + "</ui:" + n.tag + ">\n";
			continue;
		}
		String line = indent + "<ui:" + n.tag;
		if (e.node == 0) {
			line += " xmlns:ui=\"UnityEngine.UIElements\" xmlns:uie=\"UnityEditor.UIElements\"";
		}
		for (const Pair<String, String> &a : n.attributes) {
			line += " " + a.first + "=\"" + _xml_escape(a.second) + "\"";
		}
		if (n.children.is_empty()) {
			out += line + " />\n";
		} else {
			out += line + ">\n";
			stack.push_back({ e.node, e.depth, true });
			for (int i = n.children.size() - 1; i >= 0; i--) {
				stack.push_back({ n.children[i], e.depth + 1, false });
			}
		}
	}
	return out;
}

String VisualTreeAsset::_slice(int p_from, int p_to) const {
	return _utf8_slice(source_bytes, p_from, p_to);
}

static bool _is_declared_attribute(const String &p_name) {
	return !(p_name.begins_with("xmlns") || p_name.begins_with("xsi:"));
}

// True when the element and everything below it is the same as in the parsed text.
bool VisualTreeAsset::_is_unchanged(int p_index, Vector<int8_t> &r_cache) const {
	if (r_cache[p_index] >= 0) {
		return r_cache[p_index] == 1;
	}
	bool same = false;
	const Node &n = nodes[p_index];
	if (n.origin >= 0 && n.origin < source_nodes.size()) {
		const SourceNode &so = source_nodes[n.origin];
		same = n.tag == so.tag && n.children.size() == so.children.size();
		int attribute = 0;
		for (int i = 0; same && i < so.attributes.size(); i++) {
			if (!_is_declared_attribute(so.attributes[i].name)) {
				continue;
			}
			same = attribute < n.attributes.size() && n.attributes[attribute].first == so.attributes[i].name && n.attributes[attribute].second == so.attributes[i].value;
			attribute++;
		}
		same = same && attribute == n.attributes.size();
		for (int i = 0; same && i < n.children.size(); i++) {
			same = nodes[n.children[i]].origin == so.children[i] && _is_unchanged(n.children[i], r_cache);
		}
	}
	r_cache.write[p_index] = same ? 1 : 0;
	return same;
}

// The start tag of an element that was parsed, with the edited attributes changed in place.
String VisualTreeAsset::_patched_start_tag(int p_index, bool p_has_children) const {
	const Node &n = nodes[p_index];
	const SourceNode &so = source_nodes[n.origin];
	String out;
	int pos = so.tag_start;
	HashSet<String> seen;
	for (const SourceAttribute &a : so.attributes) {
		if (!_is_declared_attribute(a.name)) {
			continue;
		}
		seen.insert(a.name);
		int current = -1;
		for (int i = 0; i < n.attributes.size(); i++) {
			if (n.attributes[i].first == a.name) {
				current = i;
				break;
			}
		}
		if (current >= 0 && n.attributes[current].second == a.value) {
			continue;
		}
		if (current >= 0) {
			out += _slice(pos, a.value_start) + _xml_escape(n.attributes[current].second);
			pos = a.value_end;
		} else {
			int from = a.name_start;
			while (from > pos && _is_space_byte(source_bytes[from - 1])) {
				from--;
			}
			out += _slice(pos, from);
			pos = a.value_end + 1;
		}
	}
	// New attributes go in front of the end of the tag ("/>" or ">"), after the whitespace that belongs to the last attribute.
	int tail = so.tag_end - 1;
	if (so.close_start < 0) {
		tail--; // the '/'
	}
	while (tail > so.tag_start && _is_space_byte(source_bytes[tail - 1])) {
		tail--;
	}
	tail = MAX(tail, pos);
	out += _slice(pos, tail);
	for (const Pair<String, String> &a : n.attributes) {
		if (!seen.has(a.first)) {
			out += " " + a.first + "=\"" + _xml_escape(a.second) + "\"";
		}
	}
	if (so.close_start < 0 && p_has_children) {
		out += ">"; // <x /> becomes <x> ... </x>
	} else if (so.close_start >= 0 && !p_has_children && !so.children.is_empty()) {
		out += " />"; // all children were removed
	} else {
		out += _slice(tail, so.tag_end);
	}
	return out;
}

// An element that does not exist in the parsed text (added, duplicated), written in the style of the file.
void VisualTreeAsset::_emit_new_node(int p_index, String &r_out, const String &p_indent, const String &p_prefix, const String &p_unit, Vector<int8_t> &r_cache) const {
	const Node &n = nodes[p_index];
	String line = "<" + p_prefix + n.tag;
	for (const Pair<String, String> &a : n.attributes) {
		line += " " + a.first + "=\"" + _xml_escape(a.second) + "\"";
	}
	if (n.children.is_empty()) {
		r_out += line + " />";
		return;
	}
	r_out += line + ">";
	const String child_indent = p_indent + p_unit;
	for (int child : n.children) {
		r_out += "\n" + child_indent;
		_emit_node(child, r_out, child_indent, p_prefix, p_unit, r_cache);
	}
	r_out += "\n" + p_indent + "</" + p_prefix + n.tag + ">";
}

void VisualTreeAsset::_emit_node(int p_index, String &r_out, const String &p_indent, const String &p_prefix, const String &p_unit, Vector<int8_t> &r_cache) const {
	const Node &n = nodes[p_index];
	if (n.origin < 0 || n.origin >= source_nodes.size()) {
		_emit_new_node(p_index, r_out, p_indent, p_prefix, p_unit, r_cache);
		return;
	}
	const SourceNode &so = source_nodes[n.origin];
	if (_is_unchanged(p_index, r_cache)) {
		r_out += _slice(so.tag_start, so.end);
		return;
	}
	r_out += _patched_start_tag(p_index, !n.children.is_empty());
	if (n.children.is_empty()) {
		if (so.close_start >= 0 && so.children.is_empty()) {
			r_out += _slice(so.tag_end, so.end); // <x></x> with whatever was between
		}
		return;
	}
	// Whitespace in front of the children: the original gap where a child stays where it was, a new line otherwise.
	String child_indent = p_indent + p_unit;
	if (!so.children.is_empty()) {
		const String gap = _slice(so.tag_end, source_nodes[so.children[0]].tag_start);
		const int newline = gap.rfind_char('\n');
		if (newline >= 0) {
			child_indent = gap.substr(newline + 1);
		}
	}
	for (int child : n.children) {
		const Node &c = nodes[child];
		String gap;
		bool found = false;
		if (c.origin >= 0 && c.origin < source_nodes.size() && source_nodes[c.origin].parent == n.origin && n.origin >= 0) {
			const int position = so.children.find(c.origin);
			if (position >= 0) {
				const int from = position == 0 ? so.tag_end : source_nodes[so.children[position - 1]].end;
				gap = _slice(from, source_nodes[c.origin].tag_start);
				found = true;
			}
		}
		if (!found) {
			gap = "\n" + child_indent;
		}
		r_out += gap;
		const int newline = gap.rfind_char('\n');
		_emit_node(child, r_out, newline >= 0 ? gap.substr(newline + 1) : child_indent, p_prefix, p_unit, r_cache);
	}
	if (so.close_start >= 0) {
		const int last = so.children.is_empty() ? so.tag_end : source_nodes[so.children[so.children.size() - 1]].end;
		r_out += so.children.is_empty() ? "\n" + p_indent : _slice(last, so.close_start);
		r_out += _slice(so.close_start, so.end);
	} else {
		r_out += "\n" + p_indent + "</" + so.qname + ">";
	}
}

String VisualTreeAsset::serialize() const {
	if (nodes.is_empty() || source_nodes.is_empty() || nodes[0].origin != 0) {
		return _serialize_fresh();
	}
	const SourceNode &root = source_nodes[0];
	const int colon = root.qname.find_char(':');
	const String prefix = colon >= 0 ? root.qname.substr(0, colon + 1) : String();
	const String unit = _slice(0, source_bytes.size()).contains("\n\t") ? String("\t") : String("    ");
	Vector<int8_t> cache;
	cache.resize(nodes.size());
	cache.fill(-1);
	String out = _slice(0, root.tag_start);
	// The indentation of the root line: whatever stands between the last line break and the tag.
	const String before = out;
	const int newline = before.rfind_char('\n');
	const String root_indent = newline >= 0 && before.substr(newline + 1).strip_edges().is_empty() ? before.substr(newline + 1) : String();
	_emit_node(0, out, root_indent, prefix, unit, cache);
	out += _slice(root.end, source_bytes.size());
	return out;
}

#endif // TOOLS_ENABLED
