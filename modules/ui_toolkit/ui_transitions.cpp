/**************************************************************************/
/*  ui_transitions.cpp                                                    */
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


#include "ui_transitions.h"

#include "ui_style_engine.h"

#include "core/object/callable_mp.h"
#include "core/os/time.h"
#include "core/templates/hash_map.h"
#include "scene/animation/tween.h"
#include "scene/main/scene_tree.h"

namespace UITK {
namespace Transitions {

namespace {

constexpr int MAX_VALUES = 16;

struct Channel {
	const char *name;
	int count;
	bool in_all; // Taken by `transition-property: all`. Single sides are only animated when named.
	void (*get)(const UIComputedStyle &, float *);
	void (*set)(UIComputedStyle &, const float *);
	bool (*compatible)(const UIComputedStyle &, const UIComputedStyle &);
};

bool _always(const UIComputedStyle &, const UIComputedStyle &) {
	return true;
}

bool _same_unit(const Length &a, const Length &b) {
	return a.unit == b.unit && (a.unit == Length::PX || a.unit == Length::PERCENT);
}

void _put_color(float *r_out, const Color &p_c) {
	r_out[0] = p_c.r;
	r_out[1] = p_c.g;
	r_out[2] = p_c.b;
	r_out[3] = p_c.a;
}

Color _get_color(const float *p_in) {
	return Color(p_in[0], p_in[1], p_in[2], p_in[3]);
}

#define LENGTH_CHANNEL(m_name, m_expr)                                                                      \
	{ m_name, 1, true,                                                                                       \
			[](const UIComputedStyle &s, float *o) { o[0] = s.m_expr.value; },                                  \
			[](UIComputedStyle &s, const float *v) { s.m_expr.value = v[0]; },                                  \
			[](const UIComputedStyle &a, const UIComputedStyle &b) { return _same_unit(a.m_expr, b.m_expr); } }

#define SIDE_CHANNEL(m_name, m_expr)                                                                        \
	{ m_name, 1, false,                                                                                      \
			[](const UIComputedStyle &s, float *o) { o[0] = s.m_expr.value; },                                  \
			[](UIComputedStyle &s, const float *v) { s.m_expr.value = v[0]; },                                  \
			[](const UIComputedStyle &a, const UIComputedStyle &b) { return _same_unit(a.m_expr, b.m_expr); } }

const Channel CHANNELS[] = {
	{ "opacity", 1, true, [](const UIComputedStyle &s, float *o) { o[0] = s.opacity; }, [](UIComputedStyle &s, const float *v) { s.opacity = CLAMP(v[0], 0.0f, 1.0f); }, _always },
	{ "background-color", 4, true, [](const UIComputedStyle &s, float *o) { _put_color(o, s.background_color); }, [](UIComputedStyle &s, const float *v) { s.background_color = _get_color(v); }, _always },
	{ "color", 4, true, [](const UIComputedStyle &s, float *o) { _put_color(o, s.color); }, [](UIComputedStyle &s, const float *v) { s.color = _get_color(v); }, _always },
	{ "-unity-background-image-tint-color", 4, true, [](const UIComputedStyle &s, float *o) { _put_color(o, s.background_tint); }, [](UIComputedStyle &s, const float *v) { s.background_tint = _get_color(v); }, _always },
	{ "border-color", 16, true, [](const UIComputedStyle &s, float *o) { for (int i = 0; i < 4; i++) { _put_color(o + i * 4, s.border_color[i]); } }, [](UIComputedStyle &s, const float *v) { for (int i = 0; i < 4; i++) { s.border_color[i] = _get_color(v + i * 4); } }, _always },
	{ "translate", 2, true, [](const UIComputedStyle &s, float *o) { o[0] = s.translate[0].value; o[1] = s.translate[1].value; }, [](UIComputedStyle &s, const float *v) { s.translate[0].value = v[0]; s.translate[1].value = v[1]; }, [](const UIComputedStyle &a, const UIComputedStyle &b) { return _same_unit(a.translate[0], b.translate[0]) && _same_unit(a.translate[1], b.translate[1]); } },
	{ "rotate", 1, true, [](const UIComputedStyle &s, float *o) { o[0] = s.rotate; }, [](UIComputedStyle &s, const float *v) { s.rotate = v[0]; }, _always },
	{ "scale", 2, true, [](const UIComputedStyle &s, float *o) { o[0] = s.scale[0]; o[1] = s.scale[1]; }, [](UIComputedStyle &s, const float *v) { s.scale[0] = v[0]; s.scale[1] = v[1]; }, _always },
	LENGTH_CHANNEL("width", width),
	LENGTH_CHANNEL("height", height),
	LENGTH_CHANNEL("min-width", min_width),
	LENGTH_CHANNEL("min-height", min_height),
	LENGTH_CHANNEL("max-width", max_width),
	LENGTH_CHANNEL("max-height", max_height),
	LENGTH_CHANNEL("left", inset[0]),
	LENGTH_CHANNEL("top", inset[1]),
	LENGTH_CHANNEL("right", inset[2]),
	LENGTH_CHANNEL("bottom", inset[3]),
	{ "margin", 4, true, [](const UIComputedStyle &s, float *o) { for (int i = 0; i < 4; i++) { o[i] = s.margin[i].value; } }, [](UIComputedStyle &s, const float *v) { for (int i = 0; i < 4; i++) { s.margin[i].value = v[i]; } }, [](const UIComputedStyle &a, const UIComputedStyle &b) { for (int i = 0; i < 4; i++) { if (!_same_unit(a.margin[i], b.margin[i])) { return false; } } return true; } },
	{ "padding", 4, true, [](const UIComputedStyle &s, float *o) { for (int i = 0; i < 4; i++) { o[i] = s.padding[i].value; } }, [](UIComputedStyle &s, const float *v) { for (int i = 0; i < 4; i++) { s.padding[i].value = v[i]; } }, [](const UIComputedStyle &a, const UIComputedStyle &b) { for (int i = 0; i < 4; i++) { if (!_same_unit(a.padding[i], b.padding[i])) { return false; } } return true; } },
	SIDE_CHANNEL("margin-left", margin[0]),
	SIDE_CHANNEL("margin-top", margin[1]),
	SIDE_CHANNEL("margin-right", margin[2]),
	SIDE_CHANNEL("margin-bottom", margin[3]),
	SIDE_CHANNEL("padding-left", padding[0]),
	SIDE_CHANNEL("padding-top", padding[1]),
	SIDE_CHANNEL("padding-right", padding[2]),
	SIDE_CHANNEL("padding-bottom", padding[3]),
	{ "border-width", 4, true, [](const UIComputedStyle &s, float *o) { for (int i = 0; i < 4; i++) { o[i] = s.border_width[i]; } }, [](UIComputedStyle &s, const float *v) { for (int i = 0; i < 4; i++) { s.border_width[i] = MAX(0.0f, v[i]); } }, _always },
	{ "border-radius", 4, true, [](const UIComputedStyle &s, float *o) { for (int i = 0; i < 4; i++) { o[i] = s.border_radius[i]; } }, [](UIComputedStyle &s, const float *v) { for (int i = 0; i < 4; i++) { s.border_radius[i] = MAX(0.0f, v[i]); } }, _always },
	{ "flex-grow", 1, true, [](const UIComputedStyle &s, float *o) { o[0] = s.flex_grow; }, [](UIComputedStyle &s, const float *v) { s.flex_grow = MAX(0.0f, v[0]); }, _always },
	{ "font-size", 1, true, [](const UIComputedStyle &s, float *o) { o[0] = s.font_size; }, [](UIComputedStyle &s, const float *v) { s.font_size = MAX(1.0f, v[0]); }, _always },
	{ "letter-spacing", 1, true, [](const UIComputedStyle &s, float *o) { o[0] = s.letter_spacing; }, [](UIComputedStyle &s, const float *v) { s.letter_spacing = v[0]; }, _always },
};
constexpr int CHANNEL_COUNT = sizeof(CHANNELS) / sizeof(CHANNELS[0]);

struct Anim {
	int channel = 0;
	float from[MAX_VALUES] = {};
	float to[MAX_VALUES] = {};
	double start = 0.0; // seconds, includes the delay
	float duration = 0.0f;
	String easing;
};

struct ElementAnims {
	Vector<Anim> anims;
};

HashMap<ObjectID, ElementAnims> active;
HashSet<String> warned_properties;

double _now() {
	return Time::get_singleton()->get_ticks_usec() / 1000000.0;
}

bool _is_known_channel(const String &p_name) {
	if (p_name == "all") {
		return true;
	}
	for (int i = 0; i < CHANNEL_COUNT; i++) {
		if (p_name == CHANNELS[i].name) {
			return true;
		}
	}
	return false;
}

void _value_at(const Anim &p_anim, double p_now, float *r_out) {
	const Channel &ch = CHANNELS[p_anim.channel];
	float t = 0.0f;
	if (p_now >= p_anim.start) {
		t = p_anim.duration <= 0.0f ? 1.0f : CLAMP((float)((p_now - p_anim.start) / p_anim.duration), 0.0f, 1.0f);
	}
	const float eased = ease(p_anim.easing, t);
	for (int i = 0; i < ch.count; i++) {
		r_out[i] = p_anim.from[i] + (p_anim.to[i] - p_anim.from[i]) * eased;
	}
}

bool _equal(const float *a, const float *b, int p_count) {
	for (int i = 0; i < p_count; i++) {
		if (!Math::is_equal_approx(a[i], b[i])) {
			return false;
		}
	}
	return true;
}

void _tick();

void _connect_process() {
	SceneTree *tree = SceneTree::get_singleton();
	if (tree == nullptr) {
		return;
	}
	// Checked on every start: a test run creates a new SceneTree for each test case.
	const Callable callable = callable_mp_static(&_tick);
	if (!tree->is_connected("process_frame", callable)) {
		tree->connect("process_frame", callable);
	}
}

// Builds the style to display from the target and the running animations.
Ref<UIComputedStyle> _build_shown(const Ref<UIComputedStyle> &p_target, const ElementAnims &p_anims, double p_now) {
	Ref<UIComputedStyle> shown;
	shown.instantiate();
	shown->copy_from(*p_target.ptr());
	for (const Anim &a : p_anims.anims) {
		float v[MAX_VALUES];
		_value_at(a, p_now, v);
		CHANNELS[a.channel].set(*shown.ptr(), v);
	}
	return shown;
}

void _tick() {
	if (active.is_empty()) {
		return;
	}
	const double now = _now();
	Vector<ObjectID> ids;
	for (const KeyValue<ObjectID, ElementAnims> &kv : active) {
		ids.push_back(kv.key);
	}
	for (const ObjectID &id : ids) {
		Control *c = Object::cast_to<Control>(ObjectDB::get_instance(id));
		HashMap<ObjectID, ElementAnims>::Iterator it = active.find(id);
		if (c == nullptr || it == active.end()) {
			active.erase(id);
			continue;
		}
		ElementAnims &ea = it->value;
		for (int i = ea.anims.size() - 1; i >= 0; i--) {
			const Anim &a = ea.anims[i];
			if (now >= a.start + a.duration) {
				// Land exactly on the target (the target style already holds it).
				ea.anims.remove_at(i);
			}
		}
		const Ref<UIComputedStyle> target = Element::get_style(c);
		if (target.is_null()) {
			active.erase(id);
			continue;
		}
		if (ea.anims.is_empty()) {
			active.erase(id);
			Element::set_displayed_style(c, Ref<UIComputedStyle>());
			StyleEngine::apply_style(c, target);
		} else {
			const Ref<UIComputedStyle> shown = _build_shown(target, ea, now);
			Element::set_displayed_style(c, shown);
			StyleEngine::apply_style(c, shown);
		}
	}
}

} //namespace

void tick() {
	_tick();
}

float ease(const String &p_name, float p_t) {
	p_t = CLAMP(p_t, 0.0f, 1.0f);
	if (p_name == "linear") {
		return p_t;
	}
	float x1 = 0, y1 = 0, x2 = 1, y2 = 1;
	bool bezier = true;
	if (p_name == "ease" || p_name.is_empty()) {
		x1 = 0.25f, y1 = 0.1f, x2 = 0.25f, y2 = 1.0f;
	} else if (p_name == "ease-in") {
		x1 = 0.42f, y1 = 0.0f, x2 = 1.0f, y2 = 1.0f;
	} else if (p_name == "ease-out") {
		x1 = 0.0f, y1 = 0.0f, x2 = 0.58f, y2 = 1.0f;
	} else if (p_name == "ease-in-out") {
		x1 = 0.42f, y1 = 0.0f, x2 = 0.58f, y2 = 1.0f;
	} else if (p_name.begins_with("cubic-bezier(")) {
		const Vector<String> n = p_name.substr(13, p_name.length() - 14).split(",");
		if (n.size() == 4) {
			x1 = n[0].to_float(), y1 = n[1].to_float(), x2 = n[2].to_float(), y2 = n[3].to_float();
		}
	} else {
		bezier = false;
	}
	if (bezier) {
		// Solve x(s) = t for s on the bezier, then return y(s).
		auto coord = [](float s, float a, float b) {
			const float u = 1.0f - s;
			return 3.0f * u * u * s * a + 3.0f * u * s * s * b + s * s * s;
		};
		float lo = 0.0f, hi = 1.0f;
		for (int i = 0; i < 24; i++) {
			const float mid = (lo + hi) * 0.5f;
			if (coord(mid, x1, x2) < p_t) {
				lo = mid;
			} else {
				hi = mid;
			}
		}
		return coord((lo + hi) * 0.5f, y1, y2);
	}
	// Unity's named curves, mapped onto the tween equations.
	Tween::EaseType ease_type = Tween::EASE_IN;
	String base = p_name;
	if (base.begins_with("ease-in-out-")) {
		ease_type = Tween::EASE_IN_OUT;
		base = base.substr(12);
	} else if (base.begins_with("ease-in-")) {
		ease_type = Tween::EASE_IN;
		base = base.substr(8);
	} else if (base.begins_with("ease-out-")) {
		ease_type = Tween::EASE_OUT;
		base = base.substr(9);
	}
	Tween::TransitionType trans = Tween::TRANS_SINE;
	if (base == "cubic") {
		trans = Tween::TRANS_CUBIC;
	} else if (base == "circ") {
		trans = Tween::TRANS_CIRC;
	} else if (base == "elastic") {
		trans = Tween::TRANS_ELASTIC;
	} else if (base == "back") {
		trans = Tween::TRANS_BACK;
	} else if (base == "bounce") {
		trans = Tween::TRANS_BOUNCE;
	}
	return Tween::run_equation(trans, ease_type, p_t, 0.0f, 1.0f, 1.0f);
}

Ref<UIComputedStyle> update(Control *p_element, const Ref<UIComputedStyle> &p_old, const Ref<UIComputedStyle> &p_old_displayed, const Ref<UIComputedStyle> &p_new) {
	const ObjectID id = p_element->get_instance_id();
	HashMap<ObjectID, ElementAnims>::Iterator running = active.find(id);
	const Vector<Transition> specs = p_new->get_transitions();
	if (p_old.is_null() || (specs.is_empty() && running == active.end())) {
		if (running != active.end()) {
			active.erase(id);
		}
		return p_new;
	}

	const double now = _now();
	const UIComputedStyle &before = p_old_displayed.is_valid() ? *p_old_displayed.ptr() : *p_old.ptr();

	ElementAnims next;
	for (int ci = 0; ci < CHANNEL_COUNT; ci++) {
		const Channel &ch = CHANNELS[ci];
		const Transition *spec = nullptr;
		for (const Transition &t : specs) {
			if ((t.property == "all" && ch.in_all) || t.property == ch.name) {
				spec = &t;
			}
		}
		const Anim *current = nullptr;
		if (running != active.end()) {
			for (const Anim &a : running->value.anims) {
				if (a.channel == ci) {
					current = &a;
				}
			}
		}
		float new_value[MAX_VALUES], old_target[MAX_VALUES];
		ch.get(*p_new.ptr(), new_value);
		ch.get(*p_old.ptr(), old_target);
		if (spec == nullptr || spec->duration + spec->delay <= 0.0f || !ch.compatible(*p_old.ptr(), *p_new.ptr())) {
			continue; // Jumps to the new value.
		}
		if (current != nullptr) {
			if (_equal(current->to, new_value, ch.count)) {
				next.anims.push_back(*current); // Still heading to the same target.
				continue;
			}
		} else if (_equal(old_target, new_value, ch.count)) {
			continue; // Nothing changed.
		}
		Anim a;
		a.channel = ci;
		ch.get(before, a.from);
		if (current != nullptr) {
			_value_at(*current, now, a.from);
		}
		for (int i = 0; i < ch.count; i++) {
			a.to[i] = new_value[i];
		}
		a.start = now + spec->delay;
		a.duration = spec->duration;
		a.easing = spec->easing;
		next.anims.push_back(a);
	}
	for (const Transition &t : specs) {
		if (!_is_known_channel(t.property) && !warned_properties.has(t.property)) {
			warned_properties.insert(t.property);
			WARN_PRINT(vformat("USS transition of property '%s' is not supported; it changes without animation.", t.property));
		}
	}

	if (next.anims.is_empty()) {
		active.erase(id);
		return p_new;
	}
	active[id] = next;
	_connect_process();
	return _build_shown(p_new, next, now);
}

bool is_animating(const Control *p_element) {
	return active.has(p_element->get_instance_id());
}

int active_count() {
	return (int)active.size();
}

void cleanup() {
	active.clear();
	warned_properties.clear();
	SceneTree *tree = SceneTree::get_singleton();
	const Callable callable = callable_mp_static(&_tick);
	if (tree != nullptr && tree->is_connected("process_frame", callable)) {
		tree->disconnect("process_frame", callable);
	}
}

} //namespace Transitions
} //namespace UITK
