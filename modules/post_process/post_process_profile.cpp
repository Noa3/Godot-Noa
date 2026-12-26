/**************************************************************************/
/*  post_process_profile.cpp                                              */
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

#include "post_process_profile.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"

void PostProcessProfile::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_overrides", "overrides"), &PostProcessProfile::set_overrides);
	ClassDB::bind_method(D_METHOD("get_overrides"), &PostProcessProfile::get_overrides);
	ClassDB::bind_method(D_METHOD("add_override", "override"), &PostProcessProfile::add_override);
	ClassDB::bind_method(D_METHOD("remove_override", "override"), &PostProcessProfile::remove_override);
	ClassDB::bind_method(D_METHOD("get_override", "class_name"), &PostProcessProfile::get_override);
	ClassDB::bind_method(D_METHOD("_overrides_changed"), &PostProcessProfile::_overrides_changed);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "overrides", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("PostProcessOverride")), "set_overrides", "get_overrides");
}

void PostProcessProfile::_overrides_changed() {
	emit_changed();
}

void PostProcessProfile::set_overrides(const TypedArray<PostProcessOverride> &p_overrides) {
	for (int i = 0; i < overrides.size(); i++) {
		Ref<PostProcessOverride> o = overrides[i];
		if (o.is_valid() && o->is_connected(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed))) {
			o->disconnect(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed));
		}
	}

	overrides = p_overrides;

	for (int i = 0; i < overrides.size(); i++) {
		Ref<PostProcessOverride> o = overrides[i];
		if (o.is_valid() && !o->is_connected(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed))) {
			o->connect(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed));
		}
	}
	emit_changed();
}

TypedArray<PostProcessOverride> PostProcessProfile::get_overrides() const {
	return overrides;
}

void PostProcessProfile::add_override(const Ref<PostProcessOverride> &p_override) {
	ERR_FAIL_COND(p_override.is_null());
	TypedArray<PostProcessOverride> list = overrides.duplicate();
	list.push_back(p_override);
	set_overrides(list);
}

void PostProcessProfile::remove_override(const Ref<PostProcessOverride> &p_override) {
	TypedArray<PostProcessOverride> list = overrides.duplicate();
	list.erase(p_override);
	set_overrides(list);
}

Ref<PostProcessOverride> PostProcessProfile::get_override(const StringName &p_class_name) const {
	for (int i = 0; i < overrides.size(); i++) {
		Ref<PostProcessOverride> o = overrides[i];
		if (o.is_valid() && o->get_class_name() == p_class_name) {
			return o;
		}
	}
	return Ref<PostProcessOverride>();
}

// The properties that take part in blending: those the override class itself declares, plus the base ones.
static void _get_blend_properties(const StringName &p_class, List<PropertyInfo> *r_list) {
	ClassDB::get_property_list(p_class, r_list, true);
	ClassDB::get_property_list(SNAME("PostProcessOverride"), r_list, true);
}

void PostProcessProfile::reset_to_neutral() {
	LocalVector<StringName> classes;
	ClassDB::get_inheriters_from_class(SNAME("PostProcessOverride"), classes);

	for (const StringName &cls : classes) {
		if (!ClassDB::can_instantiate(cls) || cls == SNAME("PostProcessShaderEffect")) {
			continue; // Shader effects are blended by PostProcess, one per shader.
		}
		Ref<PostProcessOverride> o = get_override(cls);
		if (o.is_null()) {
			o = Ref<PostProcessOverride>(Object::cast_to<PostProcessOverride>(ClassDB::instantiate(cls)));
			ERR_CONTINUE(o.is_null());
			overrides.push_back(o);
		}

		List<PropertyInfo> props;
		_get_blend_properties(cls, &props);
		for (const PropertyInfo &pi : props) {
			if (!(pi.usage & PROPERTY_USAGE_STORAGE)) {
				continue;
			}
			bool valid = false;
			const Variant def = ClassDB::class_get_default_property_value(cls, pi.name, &valid);
			if (valid) {
				o->set(pi.name, def);
			}
		}
		o->set_intensity(0.0f);
		o->set_active(true);
	}
}

Variant PostProcessProfile::blend_values(const Variant &p_from, const Variant &p_to, float p_weight) {
	if (p_from.get_type() == p_to.get_type()) {
		switch (p_to.get_type()) {
			case Variant::FLOAT: {
				return Math::lerp(float(p_from), float(p_to), p_weight);
			}
			case Variant::COLOR: {
				return Color(p_from).lerp(Color(p_to), p_weight);
			}
			case Variant::VECTOR2: {
				return Vector2(p_from).lerp(Vector2(p_to), p_weight);
			}
			case Variant::VECTOR3: {
				return Vector3(p_from).lerp(Vector3(p_to), p_weight);
			}
			case Variant::VECTOR4: {
				return Vector4(p_from).lerp(Vector4(p_to), p_weight);
			}
			default: {
			}
		}
	}
	return p_weight >= 0.5f ? p_to : p_from;
}

void PostProcessProfile::blend_towards(const Ref<PostProcessProfile> &p_other, float p_weight) {
	ERR_FAIL_COND(p_other.is_null());
	const float w = CLAMP(p_weight, 0.0f, 1.0f);
	if (w <= 0.0f) {
		return;
	}

	for (int i = 0; i < p_other->overrides.size(); i++) {
		Ref<PostProcessOverride> src = p_other->overrides[i];
		if (src.is_null() || !src->is_active()) {
			continue;
		}
		Ref<PostProcessOverride> dst = get_override(src->get_class_name());
		if (dst.is_null()) {
			continue; // Not part of this profile (call reset_to_neutral() first).
		}

		List<PropertyInfo> props;
		_get_blend_properties(src->get_class_name(), &props);
		for (const PropertyInfo &pi : props) {
			if (!(pi.usage & PROPERTY_USAGE_STORAGE) || pi.name == "active") {
				continue;
			}
			const Variant a = dst->get(pi.name);
			const Variant b = src->get(pi.name);
			const Variant r = blend_values(a, b, w);
			dst->set(pi.name, r);
		}
	}
}

PostProcessProfile::~PostProcessProfile() {
	for (int i = 0; i < overrides.size(); i++) {
		Ref<PostProcessOverride> o = overrides[i];
		if (o.is_valid() && o->is_connected(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed))) {
			o->disconnect(CoreStringName(changed), callable_mp(this, &PostProcessProfile::_overrides_changed));
		}
	}
}
