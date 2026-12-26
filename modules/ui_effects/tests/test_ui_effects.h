/**************************************************************************/
/*  test_ui_effects.h                                                     */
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

#include "../ui_backdrop_effect.h"

#include "servers/rendering/shader_language.h"
#include "servers/rendering/shader_types.h"
#include "tests/test_macros.h"

namespace TestUIEffects {

TEST_CASE("[SceneTree][UIEffects] the backdrop shader compiles") {
	ShaderLanguage parser;
	ShaderLanguage::ShaderCompileInfo info;
	const RSE::ShaderMode mode = RSE::SHADER_CANVAS_ITEM;
	info.functions = ShaderTypes::get_singleton()->get_functions(mode);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(mode);
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	const Error err = parser.compile(UIBackdropEffect::get_shader_code(), info);
	INFO(parser.get_error_text(), " line ", parser.get_error_line());
	CHECK(err == OK);
}

TEST_CASE("[SceneTree][UIEffects] an unused effect has no material and draws nothing") {
	UIBackdropEffect *effect = memnew(UIBackdropEffect);
	CHECK_FALSE(effect->has_effect());
	CHECK(effect->get_material().is_null());
	CHECK(effect->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);

	effect->set_blur(0.5);
	CHECK(effect->has_effect());
	CHECK(effect->get_material().is_valid());
	Ref<ShaderMaterial> mat = effect->get_material();
	REQUIRE(mat.is_valid());
	CHECK(float(mat->get_shader_parameter("blur_lod")) == doctest::Approx(4.0));

	effect->set_effect_enabled(false);
	CHECK(effect->get_material().is_null());
	effect->set_effect_enabled(true);
	CHECK(effect->get_material().is_valid());
	effect->set_blur(0.0);
	CHECK(effect->get_material().is_null());

	effect->set_saturation(0.0);
	CHECK(effect->has_effect());
	effect->set_saturation(1.0);
	effect->set_tint(Color(1, 0, 0, 0.3));
	CHECK(effect->has_effect());
	effect->set_tint(Color(1, 0, 0, 0));
	CHECK_FALSE(effect->has_effect());

	// Values are limited to their range.
	effect->set_blur(7.0);
	CHECK(effect->get_blur() == doctest::Approx(1.0));
	memdelete(effect);
}

} // namespace TestUIEffects
