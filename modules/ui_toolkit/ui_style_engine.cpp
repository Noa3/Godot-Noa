/**************************************************************************/
/*  ui_style_engine.cpp                                                   */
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

#include "ui_style_engine.h"

#include "ui_min_max_slider.h"
#include "ui_transitions.h"
#include "visual_element.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "scene/gui/base_button.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/progress_bar.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/text_edit.h"
#include "scene/resources/font.h"
#include "scene/resources/style_box_flat.h"

namespace UITK {

#define META_TYPE SNAME("_uitk_type")
#define META_NAME SNAME("_uitk_name")
#define META_CLASSES SNAME("_uitk_classes")
#define META_INLINE SNAME("_uitk_inline")
#define META_SHEETS SNAME("_uitk_sheets")

// Computed data is not stored in node metadata, because metadata is saved with scenes. It lives in this table, keyed
// by object id (ids are never reused). Dead entries are swept when the table has doubled.
struct Runtime {
	Ref<UIComputedStyle> style;
	Ref<UIComputedStyle> shown; // Set only while a transition runs.
	uint32_t state = 0;
	bool hooked = false;
	bool root = false;
	bool hidden_by_style = false;
	String inline_text;
	Ref<StyleSheet> inline_sheet;
};

static HashMap<ObjectID, Runtime> runtime_table;
static int sweep_threshold = 512;

static Runtime &_runtime(const Control *p_element) {
	if ((int)runtime_table.size() > sweep_threshold) {
		Vector<ObjectID> dead;
		for (const KeyValue<ObjectID, Runtime> &kv : runtime_table) {
			if (ObjectDB::get_instance(kv.key) == nullptr) {
				dead.push_back(kv.key);
			}
		}
		for (const ObjectID &id : dead) {
			runtime_table.erase(id);
		}
		sweep_threshold = MAX(512, (int)runtime_table.size() * 2);
	}
	return runtime_table[p_element->get_instance_id()];
}

static const Runtime *_runtime_if_any(const Control *p_element) {
	HashMap<ObjectID, Runtime>::ConstIterator it = runtime_table.find(p_element->get_instance_id());
	return it == runtime_table.end() ? nullptr : &it->value;
}

void clear_runtime_data() {
	runtime_table.clear();
}

namespace Element {

String get_type(const Control *p_element) {
	if (p_element->has_meta(META_TYPE)) {
		return p_element->get_meta(META_TYPE);
	}
	return p_element->get_class();
}

void set_type(Control *p_element, const String &p_type) {
	p_element->set_meta(META_TYPE, p_type);
}

String get_name(const Control *p_element) {
	return p_element->has_meta(META_NAME) ? String(p_element->get_meta(META_NAME)) : String();
}

void set_name(Control *p_element, const String &p_name) {
	if (p_name.is_empty()) {
		p_element->remove_meta(META_NAME);
	} else {
		p_element->set_meta(META_NAME, p_name);
	}
}

PackedStringArray get_classes(const Control *p_element) {
	if (p_element->has_meta(META_CLASSES)) {
		return p_element->get_meta(META_CLASSES);
	}
	return PackedStringArray();
}

void set_classes(Control *p_element, const PackedStringArray &p_classes) {
	if (p_classes.is_empty()) {
		p_element->remove_meta(META_CLASSES);
	} else {
		p_element->set_meta(META_CLASSES, p_classes);
	}
}

bool has_class(const Control *p_element, const String &p_class) {
	return get_classes(p_element).has(p_class);
}

void add_class(Control *p_element, const String &p_class) {
	PackedStringArray c = get_classes(p_element);
	if (!p_class.is_empty() && !c.has(p_class)) {
		c.push_back(p_class);
		set_classes(p_element, c);
	}
}

void remove_class(Control *p_element, const String &p_class) {
	PackedStringArray c = get_classes(p_element);
	const int idx = c.find(p_class);
	if (idx >= 0) {
		c.remove_at(idx);
		set_classes(p_element, c);
	}
}

uint32_t get_state(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	return r ? r->state : 0;
}

void set_state_bit(Control *p_element, uint32_t p_bit, bool p_on) {
	Runtime &r = _runtime(p_element);
	r.state = p_on ? (r.state | p_bit) : (r.state & ~p_bit);
}

String get_inline_style(const Control *p_element) {
	return p_element->has_meta(META_INLINE) ? String(p_element->get_meta(META_INLINE)) : String();
}

void set_inline_style(Control *p_element, const String &p_style, const String &p_source_path) {
	Runtime &r = _runtime(p_element);
	if (p_style.strip_edges().is_empty()) {
		p_element->remove_meta(META_INLINE);
		r.inline_text = String();
		r.inline_sheet.unref();
		return;
	}
	p_element->set_meta(META_INLINE, p_style);
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse("*{" + p_style + "\n}", p_source_path);
	r.inline_text = p_style;
	r.inline_sheet = sheet;
}

void set_inline_property(Control *p_element, const String &p_property, const String &p_value) {
	// Rebuild the declaration list with the property replaced.
	Vector<String> kept;
	const String current = get_inline_style(p_element);
	for (const String &piece : current.split(";")) {
		const String t = piece.strip_edges();
		if (t.is_empty()) {
			continue;
		}
		const int colon = t.find_char(':');
		if (colon > 0 && t.substr(0, colon).strip_edges() == p_property) {
			continue;
		}
		kept.push_back(t);
	}
	if (!p_value.is_empty()) {
		kept.push_back(p_property + ": " + p_value);
	}
	String joined;
	for (const String &k : kept) {
		joined += k + "; ";
	}
	set_inline_style(p_element, joined);
}

TypedArray<StyleSheet> get_style_sheets(const Control *p_element) {
	if (p_element->has_meta(META_SHEETS)) {
		return p_element->get_meta(META_SHEETS);
	}
	return TypedArray<StyleSheet>();
}

void set_style_sheets(Control *p_element, const TypedArray<StyleSheet> &p_sheets) {
	if (p_sheets.is_empty()) {
		p_element->remove_meta(META_SHEETS);
	} else {
		p_element->set_meta(META_SHEETS, p_sheets);
	}
}

void add_style_sheet(Control *p_element, const Ref<StyleSheet> &p_sheet) {
	TypedArray<StyleSheet> sheets = get_style_sheets(p_element);
	if (p_sheet.is_valid() && !sheets.has(p_sheet)) {
		sheets.push_back(p_sheet);
		set_style_sheets(p_element, sheets);
	}
}

bool is_root(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	return r && r->root;
}

void set_root(Control *p_element, bool p_root) {
	_runtime(p_element).root = p_root;
}

Ref<UIComputedStyle> get_style(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	return r ? r->style : Ref<UIComputedStyle>();
}

void set_computed_style(Control *p_element, const Ref<UIComputedStyle> &p_style) {
	_runtime(p_element).style = p_style;
}

Ref<UIComputedStyle> get_displayed_style(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	if (r == nullptr) {
		return Ref<UIComputedStyle>();
	}
	return r->shown.is_valid() ? r->shown : r->style;
}

void set_displayed_style(Control *p_element, const Ref<UIComputedStyle> &p_style) {
	_runtime(p_element).shown = p_style;
}

void set_states_hooked(Control *p_element) {
	_runtime(p_element).hooked = true;
}

String get_inline_style_cached(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	return r ? r->inline_text : String();
}

Ref<StyleSheet> get_inline_sheet(const Control *p_element) {
	const Runtime *r = _runtime_if_any(p_element);
	return r ? r->inline_sheet : Ref<StyleSheet>();
}

Control *get_parent_element(const Control *p_element) {
	return Object::cast_to<Control>(p_element->get_parent());
}

} //namespace Element

bool StyleEngine::_matches_part(const SelectorPart &p_part, const Control *p_element) {
	if (!p_part.type.is_empty() && Element::get_type(p_element) != p_part.type) {
		return false;
	}
	if (!p_part.name.is_empty() && Element::get_name(p_element) != p_part.name) {
		return false;
	}
	if (!p_part.classes.is_empty()) {
		const PackedStringArray classes = Element::get_classes(p_element);
		for (const String &c : p_part.classes) {
			if (!classes.has(c)) {
				return false;
			}
		}
	}
	const uint32_t state = Element::get_state(p_element);
	if ((state & p_part.states) != p_part.states) {
		return false;
	}
	if (p_part.structural != 0) {
		if ((p_part.structural & STRUCT_ENABLED) && (state & STATE_DISABLED)) {
			return false;
		}
		if ((p_part.structural & STRUCT_ROOT) && !Element::is_root(p_element)) {
			return false;
		}
		if (p_part.structural & (STRUCT_FIRST_CHILD | STRUCT_LAST_CHILD)) {
			const Node *parent = p_element->get_parent();
			if (parent == nullptr) {
				return false;
			}
			int first = -1, last = -1;
			for (int i = 0; i < parent->get_child_count(); i++) {
				if (Object::cast_to<Control>(parent->get_child(i)) != nullptr) {
					if (first < 0) {
						first = i;
					}
					last = i;
				}
			}
			const int self = p_element->get_index();
			if ((p_part.structural & STRUCT_FIRST_CHILD) && self != first) {
				return false;
			}
			if ((p_part.structural & STRUCT_LAST_CHILD) && self != last) {
				return false;
			}
		}
	}
	return true;
}

bool StyleEngine::_matches_from(const Selector &p_selector, int p_index, const Control *p_element) {
	if (!_matches_part(p_selector.parts[p_index], p_element)) {
		return false;
	}
	if (p_index == 0) {
		return true;
	}
	const char combinator = p_selector.combinators[p_index - 1];
	Control *parent = Element::get_parent_element(p_element);
	if (combinator == '>') {
		return parent != nullptr && _matches_from(p_selector, p_index - 1, parent);
	}
	for (; parent != nullptr; parent = Element::get_parent_element(parent)) {
		if (_matches_from(p_selector, p_index - 1, parent)) {
			return true;
		}
	}
	return false;
}

void StyleEngine::_collect_sheets(const Ref<StyleSheet> &p_sheet, Vector<Ref<StyleSheet>> &r_out, int p_depth) {
	if (p_sheet.is_null() || p_depth > 8) {
		return;
	}
	for (const Ref<StyleSheet> &imported : p_sheet->get_imports()) {
		_collect_sheets(imported, r_out, p_depth + 1);
	}
	r_out.push_back(p_sheet);
}

void StyleEngine::_state_changed(uint64_t p_object_id, int p_state_bit, bool p_on) {
	Control *c = Object::cast_to<Control>(ObjectDB::get_instance(ObjectID(p_object_id)));
	if (c == nullptr || !c->is_inside_tree()) {
		return;
	}
	if ((Element::get_state(c) & (uint32_t)p_state_bit) == (p_on ? (uint32_t)p_state_bit : 0u)) {
		return;
	}
	Element::set_state_bit(c, p_state_bit, p_on);
	restyle(c);
}

void StyleEngine::_toggled(bool p_on, uint64_t p_object_id) {
	_state_changed(p_object_id, STATE_CHECKED, p_on);
}

// Makes :hover, :focus, :active and :checked work for elements created in code (UXML-built ones are hooked when the
// tree is built; those are marked as hooked and skipped here).
void StyleEngine::_ensure_state_hooks(Control *p_element) {
	Runtime &r = _runtime(p_element);
	if (r.hooked) {
		return;
	}
	r.hooked = true;
	const uint64_t id = p_element->get_instance_id();
	auto bind = [&](const StringName &p_signal, int p_bit, bool p_on) {
		p_element->connect(p_signal, callable_mp_static(&StyleEngine::_state_changed).bind(id, p_bit, p_on));
	};
	bind("mouse_entered", STATE_HOVER, true);
	bind("mouse_exited", STATE_HOVER, false);
	bind("focus_entered", STATE_FOCUS, true);
	bind("focus_exited", STATE_FOCUS, false);
	if (BaseButton *button = Object::cast_to<BaseButton>(p_element)) {
		bind("button_down", STATE_ACTIVE, true);
		bind("button_up", STATE_ACTIVE, false);
		if (button->is_toggle_mode()) {
			button->connect("toggled", callable_mp_static(&StyleEngine::_toggled).bind(id));
			if (button->is_pressed()) {
				r.state |= STATE_CHECKED;
			}
		}
		if (button->is_disabled()) {
			r.state |= STATE_DISABLED;
		}
	}
}

void StyleEngine::restyle(Control *p_element) {
	ERR_FAIL_NULL(p_element);
	// Style sheets of all ancestors apply to this element.
	Vector<Control *> chain;
	for (Control *c = Element::get_parent_element(p_element); c != nullptr; c = Element::get_parent_element(c)) {
		chain.push_back(c);
	}
	Vector<Ref<StyleSheet>> sheets;
	for (int i = chain.size() - 1; i >= 0; i--) {
		const TypedArray<StyleSheet> own = Element::get_style_sheets(chain[i]);
		for (int j = 0; j < own.size(); j++) {
			_collect_sheets(own[j], sheets, 0);
		}
	}
	Ref<UIComputedStyle> parent_style;
	if (Control *parent = Element::get_parent_element(p_element)) {
		parent_style = Element::get_style(parent);
	}
	_restyle_recursive(p_element, sheets, parent_style.ptr());
}

void StyleEngine::_restyle_recursive(Control *p_element, const Vector<Ref<StyleSheet>> &p_sheets, const UIComputedStyle *p_parent_style) {
	Vector<Ref<StyleSheet>> sheets = p_sheets;
	const TypedArray<StyleSheet> own = Element::get_style_sheets(p_element);
	for (int j = 0; j < own.size(); j++) {
		_collect_sheets(own[j], sheets, 0);
	}

	// Collect matching rules.
	Vector<Match> found;
	int order = 0;
	for (const Ref<StyleSheet> &sheet : sheets) {
		for (const Rule &rule : sheet->get_rules()) {
			int best = -1;
			for (const Selector &selector : rule.selectors) {
				if (matches(selector, p_element)) {
					best = MAX(best, selector.specificity);
				}
			}
			if (best >= 0) {
				Match m;
				m.specificity = best;
				m.order = order;
				m.rule = &rule;
				m.base_dir = sheet->get_base_dir();
				found.push_back(m);
			}
			order++;
		}
	}
	struct MatchLess {
		bool operator()(const Match &a, const Match &b) const {
			return a.specificity != b.specificity ? a.specificity < b.specificity : a.order < b.order;
		}
	};
	found.sort_custom<MatchLess>();

	// The inline style beats every selector.
	Ref<StyleSheet> inline_sheet;
	{
		// A scene may carry the inline text without the parsed sheet; build it on first use.
		const String text = p_element->has_meta(META_INLINE) ? String(p_element->get_meta(META_INLINE)) : String();
		if (text != Element::get_inline_style_cached(p_element)) {
			Element::set_inline_style(p_element, text);
		}
		inline_sheet = Element::get_inline_sheet(p_element);
		if (inline_sheet.is_valid()) {
			for (const Rule &rule : inline_sheet->get_rules()) {
				Match m;
				m.specificity = 1 << 30;
				m.order = order++;
				m.rule = &rule;
				m.base_dir = inline_sheet->get_base_dir();
				found.push_back(m);
			}
		}
	}

	Ref<UIComputedStyle> style;
	style.instantiate();
	style->inherit_from(p_parent_style);

	// Pass 1: custom properties, so var() sees every definition that applies.
	for (const Match &m : found) {
		for (const Declaration &d : m.rule->declarations) {
			if (d.property.begins_with("--")) {
				style->variables[d.property] = d.value;
			}
		}
	}
	// Pass 2: normal declarations, then !important ones.
	for (int pass = 0; pass < 2; pass++) {
		for (const Match &m : found) {
			for (const Declaration &d : m.rule->declarations) {
				if (d.property.begins_with("--") || d.important != (pass == 1)) {
					continue;
				}
				String value = d.value;
				String error;
				if (value.find("var(") >= 0 && !substitute_variables(value, style->variables, value, error)) {
					WARN_PRINT(vformat("%s:%d: %s", m.base_dir, d.line, error));
					continue;
				}
				DeclarationContext ctx;
				ctx.base_dir = m.base_dir;
				if (!apply_declaration(*style.ptr(), d.property, value, ctx, error)) {
					WARN_PRINT(vformat("%s:%d: %s", m.base_dir, d.line, error));
				}
			}
		}
	}

	const Ref<UIComputedStyle> previous = Element::get_style(p_element);
	const Ref<UIComputedStyle> previous_shown = Element::get_displayed_style(p_element);
	Element::set_computed_style(p_element, style);
	_ensure_state_hooks(p_element);
	const Ref<UIComputedStyle> shown = Transitions::update(p_element, previous, previous_shown, style);
	Element::set_displayed_style(p_element, shown == style ? Ref<UIComputedStyle>() : shown);
	_apply_to_control(p_element, *shown.ptr());

	for (int i = 0; i < p_element->get_child_count(); i++) {
		if (Control *child = Object::cast_to<Control>(p_element->get_child(i))) {
			_restyle_recursive(child, sheets, style.ptr());
		}
	}
}

static Ref<StyleBoxFlat> _make_box(const UIComputedStyle &p_style) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	// With a background image the colour, border and image are painted together below the content (UIBackgroundPaint),
	// so this box only carries the content margins.
	const bool painted = !p_style.background_image.is_empty();
	box->set_bg_color(painted ? Color(0, 0, 0, 0) : p_style.background_color);
	const Side sides[4] = { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM };
	for (int i = 0; i < 4; i++) {
		box->set_border_width(sides[i], (int)Math::round(p_style.border_width[i]));
		// Padding is relative to the element's width in CSS; here percentages are not meaningful for a stylebox.
		const float pad = p_style.padding[i].unit == Length::PX ? p_style.padding[i].value : 0.0f;
		box->set_content_margin(sides[i], pad + p_style.border_width[i]);
	}
	box->set_border_color(painted ? Color(0, 0, 0, 0) : p_style.border_color[0]);
	box->set_corner_radius(CORNER_TOP_LEFT, (int)Math::round(p_style.border_radius[0]));
	box->set_corner_radius(CORNER_TOP_RIGHT, (int)Math::round(p_style.border_radius[1]));
	box->set_corner_radius(CORNER_BOTTOM_RIGHT, (int)Math::round(p_style.border_radius[2]));
	box->set_corner_radius(CORNER_BOTTOM_LEFT, (int)Math::round(p_style.border_radius[3]));
	box->set_anti_aliased(true);
	return box;
}

static Ref<Font> _make_font(const Control *p_element, const UIComputedStyle &p_style) {
	Ref<Font> base;
	String font_path = p_style.font;
	if (font_path.begins_with("resource://")) {
		font_path = resolve_resource_name(font_path);
	}
	if (!font_path.is_empty() && ResourceLoader::exists(font_path)) {
		base = ResourceLoader::load(font_path);
	}
	if (p_style.font_style == FONT_NORMAL) {
		return base;
	}
	if (base.is_null()) {
		base = p_element->get_theme_default_font();
	}
	Ref<FontVariation> variation;
	variation.instantiate();
	variation->set_base_font(base);
	if (p_style.font_style == FONT_BOLD || p_style.font_style == FONT_BOLD_ITALIC) {
		variation->set_variation_embolden(0.8);
	}
	if (p_style.font_style == FONT_ITALIC || p_style.font_style == FONT_BOLD_ITALIC) {
		variation->set_variation_transform(Transform2D(Vector2(1, 0), Vector2(0.25f, 1), Vector2()));
	}
	return variation;
}

static void _apply_text(Control *p_element, const UIComputedStyle &p_style, const char *const *p_color_items, int p_color_count) {
	for (int i = 0; i < p_color_count; i++) {
		p_element->add_theme_color_override(p_color_items[i], p_style.color);
	}
	p_element->add_theme_font_size_override("font_size", (int)Math::round(p_style.font_size));
	p_element->add_theme_color_override("font_outline_color", p_style.text_outline_color);
	p_element->add_theme_constant_override("outline_size", (int)Math::round(p_style.text_outline_width));
	const Ref<Font> font = _make_font(p_element, p_style);
	if (font.is_valid()) {
		p_element->add_theme_font_override("font", font);
	} else {
		p_element->remove_theme_font_override("font");
	}
}

static HorizontalAlignment _h_align(TextAlign p_align) {
	switch (p_align % 3) {
		case 0:
			return HORIZONTAL_ALIGNMENT_LEFT;
		case 1:
			return HORIZONTAL_ALIGNMENT_CENTER;
		default:
			return HORIZONTAL_ALIGNMENT_RIGHT;
	}
}

static VerticalAlignment _v_align(TextAlign p_align) {
	switch (p_align / 3) {
		case 0:
			return VERTICAL_ALIGNMENT_TOP;
		case 1:
			return VERTICAL_ALIGNMENT_CENTER;
		default:
			return VERTICAL_ALIGNMENT_BOTTOM;
	}
}

void StyleEngine::_apply_to_control(Control *p_element, const UIComputedStyle &p_style) {
	// Visibility and opacity apply to every element.
	if (p_style.display_none) {
		if (p_element->is_visible()) {
			p_element->set_visible(false);
			_runtime(p_element).hidden_by_style = true;
		}
	} else if (_runtime(p_element).hidden_by_style) {
		p_element->set_visible(true);
		_runtime(p_element).hidden_by_style = false;
	}
	Color modulate = p_element->get_modulate();
	modulate.a = p_style.visible ? p_style.opacity : 0.0f;
	p_element->set_modulate(modulate);
	p_element->set_clip_contents(p_style.overflow_hidden);
	p_element->set_z_index(p_style.z_index);

	if (VisualElement *ve = Object::cast_to<VisualElement>(p_element)) {
		ve->_style_changed(p_style);
	} else {
		UIBackgroundPaint::attach(p_element, p_style);
	}
	if (Object::cast_to<VisualElement>(p_element)) {
		// Handled above.
	} else if (BaseButton *button = Object::cast_to<BaseButton>(p_element)) {
		const Ref<StyleBoxFlat> box = _make_box(p_style);
		const char *const states[] = { "normal", "hover", "pressed", "hover_pressed", "disabled", "disabled_pressed" };
		for (const char *state : states) {
			button->add_theme_style_override(state, box);
		}
		Ref<StyleBoxEmpty> none;
		none.instantiate();
		button->add_theme_style_override("focus", none);
		const char *const colors[] = { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "font_disabled_color" };
		_apply_text(button, p_style, colors, 6);
		if (Button *b = Object::cast_to<Button>(button)) {
			b->set_text_alignment(_h_align(p_style.text_align));
			b->set_text_overrun_behavior(p_style.text_overflow_ellipsis ? TextServer::OVERRUN_TRIM_ELLIPSIS : TextServer::OVERRUN_NO_TRIMMING);
		}
	} else if (Label *label = Object::cast_to<Label>(p_element)) {
		label->add_theme_style_override("normal", _make_box(p_style));
		const char *const colors[] = { "font_color" };
		_apply_text(label, p_style, colors, 1);
		label->set_horizontal_alignment(_h_align(p_style.text_align));
		label->set_vertical_alignment(_v_align(p_style.text_align));
		label->add_theme_color_override("font_shadow_color", p_style.text_shadow_color);
		label->add_theme_constant_override("shadow_offset_x", (int)Math::round(p_style.text_shadow_offset.x));
		label->add_theme_constant_override("shadow_offset_y", (int)Math::round(p_style.text_shadow_offset.y));
		label->set_text_overrun_behavior(p_style.text_overflow_ellipsis ? TextServer::OVERRUN_TRIM_ELLIPSIS : TextServer::OVERRUN_NO_TRIMMING);
		// A label only wraps when its width is known. Wrapping inside a flex parent without a fixed width needs a
		// two-pass measure that is not implemented yet.
		label->set_autowrap_mode(!p_style.white_space_nowrap && p_style.width.is_definite() ? TextServer::AUTOWRAP_WORD_SMART : TextServer::AUTOWRAP_OFF);
	} else if (LineEdit *line_edit = Object::cast_to<LineEdit>(p_element)) {
		const Ref<StyleBoxFlat> box = _make_box(p_style);
		line_edit->add_theme_style_override("normal", box);
		line_edit->add_theme_style_override("read_only", box);
		line_edit->add_theme_style_override("focus", box);
		const char *const colors[] = { "font_color", "font_selected_color", "font_uneditable_color", "caret_color" };
		_apply_text(line_edit, p_style, colors, 4);
		line_edit->set_horizontal_alignment(_h_align(p_style.text_align));
	} else if (TextEdit *text_edit = Object::cast_to<TextEdit>(p_element)) {
		const Ref<StyleBoxFlat> box = _make_box(p_style);
		text_edit->add_theme_style_override("normal", box);
		text_edit->add_theme_style_override("focus", box);
		text_edit->add_theme_style_override("read_only", box);
		const char *const colors[] = { "font_color", "caret_color" };
		_apply_text(text_edit, p_style, colors, 2);
	} else if (SpinBox *spin = Object::cast_to<SpinBox>(p_element)) {
		LineEdit *edit = spin->get_line_edit();
		const Ref<StyleBoxFlat> box = _make_box(p_style);
		edit->add_theme_style_override("normal", box);
		edit->add_theme_style_override("read_only", box);
		edit->add_theme_style_override("focus", box);
		const char *const colors[] = { "font_color", "font_selected_color", "font_uneditable_color", "caret_color" };
		_apply_text(edit, p_style, colors, 4);
		edit->set_horizontal_alignment(_h_align(p_style.text_align));
	} else if (ProgressBar *bar = Object::cast_to<ProgressBar>(p_element)) {
		bar->add_theme_style_override("background", _make_box(p_style));
		// The filled part: `--fill-color` (extension of this fork; Unity styles an inner element we do not have).
		Ref<StyleBoxFlat> fill;
		fill.instantiate();
		Color fill_color(0.23f, 0.47f, 0.73f, 1.0f);
		HashMap<String, String>::ConstIterator fill_var = p_style.variables.find("--fill-color");
		if (fill_var != p_style.variables.end()) {
			String resolved, error;
			if (substitute_variables(fill_var->value, p_style.variables, resolved, error)) {
				parse_color(resolved, fill_color);
			}
		}
		fill->set_bg_color(fill_color);
		for (int corner = 0; corner < 4; corner++) {
			fill->set_corner_radius((Corner)corner, (int)Math::round(p_style.border_radius[corner]));
		}
		fill->set_anti_aliased(true);
		bar->add_theme_style_override("fill", fill);
		const char *const colors[] = { "font_color" };
		_apply_text(bar, p_style, colors, 1);
	} else if (MinMaxSlider *range = Object::cast_to<MinMaxSlider>(p_element)) {
		// Track = background-color, range = --fill-color, thumbs = --thumb-color (extensions of this fork).
		const auto variable_color = [&](const char *p_name, const Color &p_default) {
			Color out = p_default;
			HashMap<String, String>::ConstIterator it = p_style.variables.find(p_name);
			if (it != p_style.variables.end()) {
				String resolved, error;
				if (substitute_variables(it->value, p_style.variables, resolved, error)) {
					parse_color(resolved, out);
				}
			}
			return out;
		};
		const Color track = p_style.background_color.a > 0.0f ? p_style.background_color : Color(0.16f, 0.16f, 0.16f, 1);
		range->set_colors(track, variable_color("--fill-color", Color(0.23f, 0.47f, 0.73f, 1)), variable_color("--thumb-color", Color(0.82f, 0.82f, 0.82f, 1)));
	} else if (ScrollContainer *scroll = Object::cast_to<ScrollContainer>(p_element)) {
		scroll->add_theme_style_override("panel", _make_box(p_style));
	}

	p_element->update_minimum_size();
	if (VisualElement *parent = Object::cast_to<VisualElement>(p_element->get_parent())) {
		parent->request_layout();
	}
}

Array StyleEngine::get_matching_rules(Control *p_element) {
	Array out;
	ERR_FAIL_NULL_V(p_element, out);
	Vector<Control *> chain;
	for (Control *c = p_element; c != nullptr; c = Element::get_parent_element(c)) {
		chain.push_back(c);
	}
	Vector<Ref<StyleSheet>> sheets;
	for (int i = chain.size() - 1; i >= 0; i--) {
		const TypedArray<StyleSheet> own = Element::get_style_sheets(chain[i]);
		for (int j = 0; j < own.size(); j++) {
			_collect_sheets(own[j], sheets, 0);
		}
	}
	struct Hit {
		int specificity;
		int order;
		Dictionary info;
	};
	Vector<Hit> hits;
	int order = 0;
	for (const Ref<StyleSheet> &sheet : sheets) {
		for (const Rule &rule : sheet->get_rules()) {
			int best = -1;
			for (const Selector &selector : rule.selectors) {
				if (matches(selector, p_element)) {
					best = MAX(best, selector.specificity);
				}
			}
			if (best >= 0) {
				String declarations;
				for (const Declaration &d : rule.declarations) {
					declarations += d.property + ": " + d.value + (d.important ? " !important" : "") + "; ";
				}
				Hit h;
				h.specificity = best;
				h.order = order;
				h.info["selector"] = rule.selector_text;
				h.info["specificity"] = best;
				h.info["source"] = vformat("%s:%d", sheet->get_path().is_empty() ? String("built-in theme") : sheet->get_path().get_file(), rule.line);
				h.info["declarations"] = declarations.strip_edges();
				hits.push_back(h);
			}
			order++;
		}
	}
	struct HitLess {
		bool operator()(const Hit &a, const Hit &b) const {
			return a.specificity != b.specificity ? a.specificity < b.specificity : a.order < b.order;
		}
	};
	hits.sort_custom<HitLess>();
	for (const Hit &h : hits) {
		out.push_back(h.info);
	}
	const String inline_text = Element::get_inline_style(p_element);
	if (!inline_text.strip_edges().is_empty()) {
		Dictionary d;
		d["selector"] = "element.style";
		d["specificity"] = 1 << 30;
		d["source"] = "inline";
		d["declarations"] = inline_text.strip_edges();
		out.push_back(d);
	}
	return out;
}

Control *StyleEngine::query(Control *p_root, const String &p_selector) {
	ERR_FAIL_NULL_V(p_root, nullptr);
	Ref<StyleSheet> parsed;
	parsed.instantiate();
	parsed->parse(p_selector + "{ opacity: 1 }");
	if (parsed->get_rules().is_empty()) {
		return nullptr;
	}
	const Vector<Selector> &selectors = parsed->get_rules()[0].selectors;
	List<Control *> stack;
	stack.push_back(p_root);
	// Depth-first in document order.
	Vector<Control *> order;
	while (!stack.is_empty()) {
		Control *c = stack.back()->get();
		stack.pop_back();
		order.push_back(c);
		for (int i = c->get_child_count() - 1; i >= 0; i--) {
			if (Control *child = Object::cast_to<Control>(c->get_child(i))) {
				stack.push_back(child);
			}
		}
	}
	for (Control *c : order) {
		if (c == p_root) {
			continue;
		}
		for (const Selector &s : selectors) {
			if (matches(s, c)) {
				return c;
			}
		}
	}
	return nullptr;
}

TypedArray<Control> StyleEngine::query_all(Control *p_root, const String &p_selector) {
	TypedArray<Control> out;
	ERR_FAIL_NULL_V(p_root, out);
	Ref<StyleSheet> parsed;
	parsed.instantiate();
	parsed->parse(p_selector + "{ opacity: 1 }");
	if (parsed->get_rules().is_empty()) {
		return out;
	}
	const Vector<Selector> &selectors = parsed->get_rules()[0].selectors;
	List<Control *> stack;
	stack.push_back(p_root);
	while (!stack.is_empty()) {
		Control *c = stack.back()->get();
		stack.pop_back();
		if (c != p_root) {
			for (const Selector &s : selectors) {
				if (matches(s, c)) {
					out.push_back(c);
					break;
				}
			}
		}
		for (int i = c->get_child_count() - 1; i >= 0; i--) {
			if (Control *child = Object::cast_to<Control>(c->get_child(i))) {
				stack.push_back(child);
			}
		}
	}
	return out;
}

} //namespace UITK
