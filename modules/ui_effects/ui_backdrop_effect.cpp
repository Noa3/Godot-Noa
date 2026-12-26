/**************************************************************************/
/*  ui_backdrop_effect.cpp                                                */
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

#include "ui_backdrop_effect.h"

#include "core/object/class_db.h"
#include "scene/resources/material.h"

Ref<Shader> UIBackdropEffect::shared_shader;

// The blur reads the screen texture at a coarser mipmap level, averaged over nine taps so that it stays
// smooth. blur 1.0 is about 8 mip levels. The shader is shared by all effect nodes.
const char *UIBackdropEffect::get_shader_code() {
	return R"(shader_type canvas_item;
render_mode unshaded;

uniform sampler2D screen_tex : hint_screen_texture, filter_linear_mipmap, repeat_disable;
uniform float blur_lod : hint_range(0.0, 8.0) = 0.0;
uniform vec4 tint : source_color = vec4(1.0, 1.0, 1.0, 0.0);
uniform float saturation : hint_range(0.0, 2.0) = 1.0;
uniform float brightness : hint_range(0.0, 4.0) = 1.0;

void fragment() {
	vec3 c;
	if (blur_lod > 0.0) {
		vec2 px = SCREEN_PIXEL_SIZE * exp2(blur_lod) * 0.5;
		c = textureLod(screen_tex, SCREEN_UV, blur_lod).rgb * 4.0;
		c += textureLod(screen_tex, SCREEN_UV + vec2(px.x, 0.0), blur_lod).rgb * 2.0;
		c += textureLod(screen_tex, SCREEN_UV - vec2(px.x, 0.0), blur_lod).rgb * 2.0;
		c += textureLod(screen_tex, SCREEN_UV + vec2(0.0, px.y), blur_lod).rgb * 2.0;
		c += textureLod(screen_tex, SCREEN_UV - vec2(0.0, px.y), blur_lod).rgb * 2.0;
		c += textureLod(screen_tex, SCREEN_UV + px, blur_lod).rgb;
		c += textureLod(screen_tex, SCREEN_UV - px, blur_lod).rgb;
		c += textureLod(screen_tex, SCREEN_UV + vec2(px.x, -px.y), blur_lod).rgb;
		c += textureLod(screen_tex, SCREEN_UV + vec2(-px.x, px.y), blur_lod).rgb;
		c /= 16.0;
	} else {
		c = textureLod(screen_tex, SCREEN_UV, 0.0).rgb;
	}
	float gray = dot(c, vec3(0.299, 0.587, 0.114));
	c = mix(vec3(gray), c, saturation) * brightness;
	c = mix(c, tint.rgb, tint.a);
	COLOR = vec4(c, 1.0);
}
)";
}

void UIBackdropEffect::free_shared() {
	shared_shader.unref();
}

bool UIBackdropEffect::has_effect() const {
	return blur > 0.0 || tint.a > 0.0 || !Math::is_equal_approx(saturation, 1.0f) || !Math::is_equal_approx(brightness, 1.0f);
}

void UIBackdropEffect::_update_material() {
	if (!effect_enabled || !has_effect()) {
		set_material(Ref<Material>());
		shader_material.unref();
		queue_redraw();
		return;
	}
	if (shader_material.is_null()) {
		if (shared_shader.is_null()) {
			shared_shader.instantiate();
			shared_shader->set_code(get_shader_code());
		}
		shader_material.instantiate();
		shader_material->set_shader(shared_shader);
		set_material(shader_material);
	}
	shader_material->set_shader_parameter("blur_lod", blur * 8.0f);
	shader_material->set_shader_parameter("tint", tint);
	shader_material->set_shader_parameter("saturation", saturation);
	shader_material->set_shader_parameter("brightness", brightness);
	queue_redraw();
}

void UIBackdropEffect::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_DRAW: {
			if (effect_enabled && has_effect()) {
				draw_rect(Rect2(Point2(), get_size()), Color(1, 1, 1));
			}
		} break;
	}
}

void UIBackdropEffect::set_effect_enabled(bool p_enabled) {
	effect_enabled = p_enabled;
	_update_material();
}

void UIBackdropEffect::set_blur(float p_blur) {
	blur = CLAMP(p_blur, 0.0f, 1.0f);
	_update_material();
}

void UIBackdropEffect::set_tint(const Color &p_tint) {
	tint = p_tint;
	_update_material();
}

void UIBackdropEffect::set_saturation(float p_saturation) {
	saturation = CLAMP(p_saturation, 0.0f, 2.0f);
	_update_material();
}

void UIBackdropEffect::set_brightness(float p_brightness) {
	brightness = CLAMP(p_brightness, 0.0f, 4.0f);
	_update_material();
}

void UIBackdropEffect::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_effect_enabled", "enabled"), &UIBackdropEffect::set_effect_enabled);
	ClassDB::bind_method(D_METHOD("is_effect_enabled"), &UIBackdropEffect::is_effect_enabled);
	ClassDB::bind_method(D_METHOD("set_blur", "blur"), &UIBackdropEffect::set_blur);
	ClassDB::bind_method(D_METHOD("get_blur"), &UIBackdropEffect::get_blur);
	ClassDB::bind_method(D_METHOD("set_tint", "tint"), &UIBackdropEffect::set_tint);
	ClassDB::bind_method(D_METHOD("get_tint"), &UIBackdropEffect::get_tint);
	ClassDB::bind_method(D_METHOD("set_saturation", "saturation"), &UIBackdropEffect::set_saturation);
	ClassDB::bind_method(D_METHOD("get_saturation"), &UIBackdropEffect::get_saturation);
	ClassDB::bind_method(D_METHOD("set_brightness", "brightness"), &UIBackdropEffect::set_brightness);
	ClassDB::bind_method(D_METHOD("get_brightness"), &UIBackdropEffect::get_brightness);
	ClassDB::bind_method(D_METHOD("has_effect"), &UIBackdropEffect::has_effect);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "effect_enabled"), "set_effect_enabled", "is_effect_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blur", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_blur", "get_blur");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "tint"), "set_tint", "get_tint");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "saturation", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_saturation", "get_saturation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brightness", PROPERTY_HINT_RANGE, "0,4,0.01"), "set_brightness", "get_brightness");
}

UIBackdropEffect::UIBackdropEffect() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}
