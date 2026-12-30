/**************************************************************************/
/*  ui_backdrop_effect.h                                                  */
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

#include "scene/gui/control.h"
#include "scene/resources/shader.h"

class ShaderMaterial;

// Blur, tint, saturation and brightness of whatever is drawn behind this control, without writing a
// shader (like the background blur behind panels in other UI toolkits). Put it behind a panel's content.
// With every value at its default nothing is drawn and no material is used, so an unused effect costs nothing.
class UIBackdropEffect : public Control {
	GDCLASS(UIBackdropEffect, Control);

	static Ref<Shader> shared_shader;

	bool effect_enabled = true;
	float blur = 0.0;
	Color tint = Color(1, 1, 1, 0);
	float saturation = 1.0;
	float brightness = 1.0;
	Ref<ShaderMaterial> shader_material;

	void _update_material();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static const char *get_shader_code();
	static void free_shared();

	void set_effect_enabled(bool p_enabled);
	bool is_effect_enabled() const { return effect_enabled; }
	void set_blur(float p_blur);
	float get_blur() const { return blur; }
	void set_tint(const Color &p_tint);
	Color get_tint() const { return tint; }
	void set_saturation(float p_saturation);
	float get_saturation() const { return saturation; }
	void set_brightness(float p_brightness);
	float get_brightness() const { return brightness; }

	// True if any value differs from its neutral setting, i.e. something is drawn.
	bool has_effect() const;

	UIBackdropEffect();
};
