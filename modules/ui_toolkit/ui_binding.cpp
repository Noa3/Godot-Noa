/**************************************************************************/
/*  ui_binding.cpp                                                        */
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

#include "ui_binding.h"

#include "ui_elements.h"
#include "ui_style_engine.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/base_button.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/range.h"
#include "scene/gui/text_edit.h"
#include "scene/main/scene_tree.h"

namespace UITK {
namespace Binding {

static const char *META_SOURCE = "_uitk_data_source";
static const char *META_PATH = "_uitk_data_source_path";

struct Entry {
	ObjectID target;
	String property;
	String path;
	Mode mode = MODE_TWO_WAY;
	Callable to_target;
	Callable to_source;
	bool initialized = false;
	bool finished = false;
	bool warned = false;
	uint32_t source_hash = 0;
	uint32_t target_hash = 0;
};

static LocalVector<Entry> entries;
static bool in_update = false;

Mode mode_from_string(const String &p_mode) {
	const String m = p_mode.to_lower();
	if (m == "totarget") {
		return MODE_TO_TARGET;
	}
	if (m == "tosource") {
		return MODE_TO_SOURCE;
	}
	if (m == "totargetonce") {
		return MODE_TO_TARGET_ONCE;
	}
	return MODE_TWO_WAY;
}

void set_data_source(Control *p_element, const Variant &p_source) {
	ERR_FAIL_NULL(p_element);
	if (p_source.get_type() == Variant::NIL) {
		if (p_element->has_meta(META_SOURCE)) {
			p_element->remove_meta(META_SOURCE);
		}
		return;
	}
	p_element->set_meta(META_SOURCE, p_source);
}

Variant get_data_source(const Control *p_element) {
	ERR_FAIL_NULL_V(p_element, Variant());
	return p_element->get_meta(META_SOURCE, Variant());
}

bool has_data_source(const Control *p_element) {
	return p_element->has_meta(META_SOURCE);
}

void set_data_source_path(Control *p_element, const String &p_path) {
	ERR_FAIL_NULL(p_element);
	if (p_path.is_empty()) {
		if (p_element->has_meta(META_PATH)) {
			p_element->remove_meta(META_PATH);
		}
		return;
	}
	p_element->set_meta(META_PATH, p_path);
}

String get_data_source_path(const Control *p_element) {
	ERR_FAIL_NULL_V(p_element, String());
	return p_element->get_meta(META_PATH, String());
}

// ---- Paths ---------------------------------------------------------------------------------------------------------

struct Segment {
	String name;
	int index = -1; // >= 0 for [n]
};

static bool _split_path(const String &p_path, Vector<Segment> &r_segments) {
	String current;
	for (int i = 0; i < p_path.length(); i++) {
		const char32_t c = p_path[i];
		if (c == '.') {
			if (!current.is_empty()) {
				Segment s;
				s.name = current;
				r_segments.push_back(s);
				current = String();
			}
		} else if (c == '[') {
			if (!current.is_empty()) {
				Segment s;
				s.name = current;
				r_segments.push_back(s);
				current = String();
			}
			const int close = p_path.find_char(']', i);
			if (close < 0) {
				return false;
			}
			const String number = p_path.substr(i + 1, close - i - 1);
			if (!number.is_valid_int()) {
				return false;
			}
			Segment s;
			s.index = number.to_int();
			r_segments.push_back(s);
			i = close;
		} else {
			current += c;
		}
	}
	if (!current.is_empty()) {
		Segment s;
		s.name = current;
		r_segments.push_back(s);
	}
	return true;
}

static bool _get_segment(const Variant &p_from, const Segment &p_segment, Variant &r_value) {
	if (p_segment.index >= 0) {
		if (p_from.get_type() == Variant::ARRAY) {
			const Array a = p_from;
			if (p_segment.index < a.size()) {
				r_value = a[p_segment.index];
				return true;
			}
		}
		return false;
	}
	switch (p_from.get_type()) {
		case Variant::DICTIONARY: {
			const Dictionary d = p_from;
			if (d.has(p_segment.name)) {
				r_value = d[p_segment.name];
				return true;
			}
			if (d.has(StringName(p_segment.name))) {
				r_value = d[StringName(p_segment.name)];
				return true;
			}
			return false;
		}
		case Variant::OBJECT: {
			Object *o = p_from.get_validated_object();
			if (o == nullptr) {
				return false;
			}
			bool valid = false;
			r_value = o->get(StringName(p_segment.name), &valid);
			return valid;
		}
		default:
			return false;
	}
}

bool get_path_value(const Variant &p_root, const String &p_path, Variant &r_value) {
	Vector<Segment> segments;
	if (!_split_path(p_path, segments)) {
		return false;
	}
	Variant current = p_root;
	for (const Segment &s : segments) {
		Variant next;
		if (!_get_segment(current, s, next)) {
			return false;
		}
		current = next;
	}
	r_value = current;
	return true;
}

bool set_path_value(const Variant &p_root, const String &p_path, const Variant &p_value) {
	Vector<Segment> segments;
	if (!_split_path(p_path, segments) || segments.is_empty()) {
		return false;
	}
	Variant parent = p_root;
	for (int i = 0; i < segments.size() - 1; i++) {
		Variant next;
		if (!_get_segment(parent, segments[i], next)) {
			return false;
		}
		parent = next;
	}
	const Segment &last = segments[segments.size() - 1];
	if (last.index >= 0) {
		if (parent.get_type() == Variant::ARRAY) {
			Array a = parent;
			if (last.index < a.size()) {
				a[last.index] = p_value;
				return true;
			}
		}
		return false;
	}
	switch (parent.get_type()) {
		case Variant::DICTIONARY: {
			Dictionary d = parent;
			d[last.name] = p_value;
			return true;
		}
		case Variant::OBJECT: {
			Object *o = parent.get_validated_object();
			if (o == nullptr) {
				return false;
			}
			bool valid = false;
			o->set(StringName(last.name), p_value, &valid);
			return valid;
		}
		default:
			return false;
	}
}

// Finds the data source for p_element and the full path inside it.
static bool _resolve(const Control *p_element, const String &p_binding_path, Variant &r_source, String &r_path) {
	Vector<String> parts;
	if (!p_binding_path.is_empty()) {
		parts.push_back(p_binding_path);
	}
	bool found = false;
	for (const Control *c = p_element; c != nullptr; c = Object::cast_to<Control>(c->get_parent())) {
		const String own = get_data_source_path(c);
		if (!own.is_empty()) {
			parts.push_back(own);
		}
		if (has_data_source(c)) {
			r_source = get_data_source(c);
			found = true;
			break;
		}
	}
	if (!found) {
		return false;
	}
	String path;
	for (int i = parts.size() - 1; i >= 0; i--) {
		if (!path.is_empty()) {
			path += ".";
		}
		path += parts[i];
	}
	r_path = path;
	return true;
}

// ---- Target properties -----------------------------------------------------------------------------------------------

static String _snake(const String &p_name) {
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		if (c >= 'A' && c <= 'Z') {
			if (i > 0) {
				out += "_";
			}
			out += String::chr(c + 32);
		} else {
			out += c;
		}
	}
	return out;
}

static bool _has_property(Object *p_object, const StringName &p_name) {
	List<PropertyInfo> list;
	p_object->get_property_list(&list);
	for (const PropertyInfo &pi : list) {
		if (pi.name == p_name) {
			return true;
		}
	}
	return false;
}

// Maps a Unity style property name to the property of the Godot control.
static StringName _target_property(Control *p_target, const String &p_property) {
	if (p_property == "value") {
		if (Object::cast_to<Range>(p_target)) {
			return "value";
		}
		if (Object::cast_to<BaseButton>(p_target)) {
			return "button_pressed";
		}
		if (Object::cast_to<LineEdit>(p_target) || Object::cast_to<TextEdit>(p_target)) {
			return "text";
		}
		if (Object::cast_to<OptionButton>(p_target)) {
			return "selected";
		}
	}
	if (p_property == "enabledSelf") {
		return "enabled";
	}
	if (_has_property(p_target, p_property)) {
		return p_property;
	}
	const String snake = _snake(p_property);
	if (_has_property(p_target, snake)) {
		return snake;
	}
	return StringName();
}

static bool _target_get(Control *p_target, const String &p_property, Variant &r_value) {
	if (p_property.begins_with("style.")) {
		return false; // style values are write-only
	}
	if (p_property == "enabledSelf" || p_property == "enabled") {
		r_value = !(Object::cast_to<BaseButton>(p_target) && Object::cast_to<BaseButton>(p_target)->is_disabled());
		return true;
	}
	const StringName name = _target_property(p_target, p_property);
	if (name == StringName()) {
		return false;
	}
	bool valid = false;
	r_value = p_target->get(name, &valid);
	return valid;
}

static Variant _convert_to_type(const Variant &p_value, Variant::Type p_type) {
	if (p_type == Variant::NIL || p_value.get_type() == p_type || !Variant::can_convert(p_value.get_type(), p_type)) {
		return p_value;
	}
	Variant out;
	Callable::CallError ce;
	const Variant *args[1] = { &p_value };
	Variant::construct(p_type, out, args, 1, ce);
	return ce.error == Callable::CallError::CALL_OK ? out : p_value;
}

static bool _target_set(Control *p_target, const String &p_property, const Variant &p_value) {
	if (p_property.begins_with("style.")) {
		String name = p_property.substr(6);
		// Unity writes style properties in camelCase (style.backgroundColor); USS uses dashes.
		String dashed;
		for (int i = 0; i < name.length(); i++) {
			const char32_t c = name[i];
			if (c >= 'A' && c <= 'Z') {
				dashed += "-";
				dashed += String::chr(c + 32);
			} else {
				dashed += c;
			}
		}
		Element::set_inline_property(p_target, dashed, p_value.get_type() == Variant::COLOR ? "#" + Color(p_value).to_html() : String(p_value));
		StyleEngine::restyle(p_target);
		return true;
	}
	if (p_property == "enabledSelf" || p_property == "enabled") {
		UIElements::set_enabled(p_target, (bool)p_value);
		return true;
	}
	const StringName name = _target_property(p_target, p_property);
	if (name == StringName()) {
		return false;
	}
	Variant current = p_target->get(name);
	Variant value = _convert_to_type(p_value, current.get_type());
	bool valid = false;
	p_target->set(name, value, &valid);
	if (valid && p_property == "text") {
		p_target->update_minimum_size();
	}
	return valid;
}

// ---- Update --------------------------------------------------------------------------------------------------------

static uint32_t _hash(const Variant &p_value) {
	return p_value.hash() ^ ((uint32_t)p_value.get_type() << 24);
}

static Variant _call_converter(const Callable &p_converter, const Variant &p_value) {
	if (!p_converter.is_valid()) {
		return p_value;
	}
	const Variant *args[1] = { &p_value };
	Variant result;
	Callable::CallError ce;
	p_converter.callp(args, 1, result, ce);
	return ce.error == Callable::CallError::CALL_OK ? result : p_value;
}

static void _update_entry(Entry &e, Control *p_target) {
	Variant source_root;
	String path;
	if (!_resolve(p_target, e.path, source_root, path)) {
		return; // no data source yet
	}
	Variant source;
	const bool source_ok = get_path_value(source_root, path, source);
	if (!source_ok && !e.warned && e.initialized) {
		e.warned = true;
		WARN_PRINT(vformat("UI binding: path '%s' of '%s' was not found in the data source.", path, e.property));
	}
	Variant target;
	const bool target_ok = _target_get(p_target, e.property, target);

	const bool push_to_target_allowed = e.mode == MODE_TWO_WAY || e.mode == MODE_TO_TARGET || e.mode == MODE_TO_TARGET_ONCE;
	const bool push_to_source_allowed = e.mode == MODE_TWO_WAY || e.mode == MODE_TO_SOURCE;

	auto push_to_target = [&]() {
		if (!source_ok) {
			return;
		}
		_target_set(p_target, e.property, _call_converter(e.to_target, source));
		Variant after;
		if (_target_get(p_target, e.property, after)) {
			e.target_hash = _hash(after);
		}
		e.source_hash = _hash(source);
	};

	if (!e.initialized) {
		e.initialized = true;
		if (push_to_target_allowed) {
			push_to_target();
		} else {
			e.source_hash = source_ok ? _hash(source) : 0;
			e.target_hash = target_ok ? _hash(target) : 0;
		}
		if (e.mode == MODE_TO_TARGET_ONCE && source_ok) {
			e.finished = true;
		}
		return;
	}

	const bool target_changed = target_ok && _hash(target) != e.target_hash;
	const bool source_changed = source_ok && _hash(source) != e.source_hash;

	// An array or dictionary shared by source and target changes on both sides at once; the target must follow.
	const bool shared_container = source_changed && (source.get_type() == Variant::ARRAY || source.get_type() == Variant::DICTIONARY);
	if (target_changed && push_to_source_allowed && !shared_container) {
		Variant current;
		const bool had_current = get_path_value(source_root, path, current);
		Variant value = _call_converter(e.to_source, target);
		if (had_current) {
			value = _convert_to_type(value, current.get_type());
		}
		if (set_path_value(source_root, path, value)) {
			Variant after;
			if (get_path_value(source_root, path, after)) {
				e.source_hash = _hash(after);
			}
		}
		e.target_hash = _hash(target);
	} else if (source_changed && push_to_target_allowed) {
		push_to_target();
	} else {
		// A change that this mode does not forward is only noted.
		if (target_changed) {
			e.target_hash = _hash(target);
		}
		if (source_changed) {
			e.source_hash = _hash(source);
		}
	}
}

static void _process_frame() {
	update(nullptr);
}

static void _connect_process() {
	SceneTree *tree = SceneTree::get_singleton();
	if (tree == nullptr) {
		return;
	}
	// Checked every time: a test run creates a new SceneTree for each test case.
	const Callable callable = callable_mp_static(&_process_frame);
	if (!tree->is_connected("process_frame", callable)) {
		tree->connect("process_frame", callable);
	}
}

void update(Control *p_root) {
	if (in_update) {
		return;
	}
	in_update = true;
	for (uint32_t i = 0; i < entries.size();) {
		Entry &e = entries[i];
		Control *target = Object::cast_to<Control>(ObjectDB::get_instance(e.target));
		if (target == nullptr || e.finished) {
			entries.remove_at_unordered(i);
			continue;
		}
		if (target->is_inside_tree() && (p_root == nullptr || target == p_root || p_root->is_ancestor_of(target))) {
			_update_entry(e, target);
		}
		i++;
	}
	in_update = false;
}

void add_binding(Control *p_element, const String &p_property, const String &p_path, Mode p_mode, const Callable &p_to_target, const Callable &p_to_source) {
	ERR_FAIL_NULL(p_element);
	ERR_FAIL_COND_MSG(p_property.is_empty(), "A binding needs a property.");
	Entry e;
	e.target = p_element->get_instance_id();
	e.property = p_property;
	e.path = p_path;
	e.mode = p_mode;
	e.to_target = p_to_target;
	e.to_source = p_to_source;
	entries.push_back(e);
	_connect_process();
}

void clear_bindings(Control *p_element) {
	ERR_FAIL_NULL(p_element);
	const ObjectID id = p_element->get_instance_id();
	for (uint32_t i = 0; i < entries.size();) {
		if (entries[i].target == id) {
			entries.remove_at_unordered(i);
		} else {
			i++;
		}
	}
}

int get_binding_count(const Control *p_element) {
	ERR_FAIL_NULL_V(p_element, 0);
	return get_binding_count(p_element->get_instance_id());
}

int get_binding_count(ObjectID p_element_id) {
	int count = 0;
	for (const Entry &e : entries) {
		if (e.target == p_element_id) {
			count++;
		}
	}
	return count;
}

void cleanup() {
	entries.clear();
	SceneTree *tree = SceneTree::get_singleton();
	const Callable callable = callable_mp_static(&_process_frame);
	if (tree != nullptr && tree->is_connected("process_frame", callable)) {
		tree->disconnect("process_frame", callable);
	}
}

} //namespace Binding
} //namespace UITK

using namespace UITK;

void UIBinding::set_data_source(Control *p_element, const Variant &p_source) {
	Binding::set_data_source(p_element, p_source);
}

Variant UIBinding::get_data_source(Control *p_element) {
	return Binding::get_data_source(p_element);
}

void UIBinding::set_data_source_path(Control *p_element, const String &p_path) {
	Binding::set_data_source_path(p_element, p_path);
}

String UIBinding::get_data_source_path(Control *p_element) {
	return Binding::get_data_source_path(p_element);
}

void UIBinding::add_binding(Control *p_element, const String &p_property, const String &p_path, BindingMode p_mode, const Callable &p_to_target, const Callable &p_to_source) {
	Binding::add_binding(p_element, p_property, p_path, (Binding::Mode)p_mode, p_to_target, p_to_source);
}

void UIBinding::clear_bindings(Control *p_element) {
	Binding::clear_bindings(p_element);
}

void UIBinding::update(Control *p_root) {
	Binding::update(p_root);
}

void UIBinding::_bind_methods() {
	ClassDB::bind_static_method("UIBinding", D_METHOD("set_data_source", "element", "source"), &UIBinding::set_data_source);
	ClassDB::bind_static_method("UIBinding", D_METHOD("get_data_source", "element"), &UIBinding::get_data_source);
	ClassDB::bind_static_method("UIBinding", D_METHOD("set_data_source_path", "element", "path"), &UIBinding::set_data_source_path);
	ClassDB::bind_static_method("UIBinding", D_METHOD("get_data_source_path", "element"), &UIBinding::get_data_source_path);
	ClassDB::bind_static_method("UIBinding", D_METHOD("add_binding", "element", "property", "path", "mode", "to_target", "to_source"), &UIBinding::add_binding, DEFVAL(TWO_WAY), DEFVAL(Callable()), DEFVAL(Callable()));
	ClassDB::bind_static_method("UIBinding", D_METHOD("clear_bindings", "element"), &UIBinding::clear_bindings);
	ClassDB::bind_static_method("UIBinding", D_METHOD("update", "root"), &UIBinding::update, DEFVAL((Object *)nullptr));

	BIND_ENUM_CONSTANT(TWO_WAY);
	BIND_ENUM_CONSTANT(TO_TARGET);
	BIND_ENUM_CONSTANT(TO_SOURCE);
	BIND_ENUM_CONSTANT(TO_TARGET_ONCE);
}
