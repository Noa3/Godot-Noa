/**************************************************************************/
/*  post_process_shader_effect.h                                          */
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

#include "post_process_overrides.h"

#include "scene/resources/material.h"

class VisualShader;

// A post-processing effect built by the user as a shader of type "post_process", usually as a graph in the visual
// shader editor.
//
// The shader runs for every pixel of the 3D view after everything (also transparent objects and particles) has been
// drawn and before tone mapping. COLOR holds the image so far; the effect writes the result back to COLOR. Several
// shader effects run one after the other in the order of the profile, each seeing the result of the one before.
// The "intensity" of the effect (blended from the volumes) fades between the image before and after the shader.
// Needs the Forward+ or Mobile renderer.
class PostProcessShaderEffect : public PostProcessOverride {
	GDCLASS(PostProcessShaderEffect, PostProcessOverride);

	Ref<ShaderMaterial> material;

	void _make_template_material();

protected:
	static void _bind_methods();

public:
	void set_material(const Ref<ShaderMaterial> &p_material);
	Ref<ShaderMaterial> get_material() const;

	// A new shader for an effect: a visual shader that passes COLOR through (a text shader when the visual
	// shader module is not part of the build).
	static Ref<Shader> create_template_shader();

	PostProcessShaderEffect();
};
