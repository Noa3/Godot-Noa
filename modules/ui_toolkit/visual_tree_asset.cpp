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

#include "ui_style_engine.h"

#include "core/io/resource_loader.h"
#include "core/io/xml_parser.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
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

Error VisualTreeAsset::parse(const String &p_text, const String &p_path) {
	nodes.clear();
	templates.clear();
	errors.clear();
	source_text = p_text;
	base_dir = p_path.is_empty() ? String() : p_path.get_base_dir();

	Ref<XMLParser> xml;
	xml.instantiate();
	const Error open_err = xml->open_buffer(p_text.to_utf8_buffer());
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
			nodes.push_back(node);
			if (!xml->is_empty()) {
				stack.push_back(index);
			}
		} else if (type == XMLParser::NODE_ELEMENT_END) {
			if (!stack.is_empty()) {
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
	return OK;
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

// Creates the Godot control for one UXML tag. p_content receives the control that takes the children (usually the
// element itself; for ScrollView and Foldout an inner VisualElement).
static Control *_create_for_tag(const VisualTreeAsset::Node &p_node, const String &p_tag, const HashMap<String, String> &p_attrs, Control *&r_content, Vector<String> &r_warnings) {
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
		if (has("label")) {
			r_warnings.push_back("The 'label' attribute of TextField is not supported yet");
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
		if (has("label")) {
			r_warnings.push_back("The 'label' attribute of Slider is not supported yet");
		}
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
	Control *c = _create_for_tag(node, node.tag, attrs, content, warnings);
	for (const String &w : warnings) {
		_report(w, node.line);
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
	if (attrs.has("binding-path")) {
		c->set_meta("_uitk_binding_path", attrs["binding-path"]);
	}

	p_parent_content->add_child(c);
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
