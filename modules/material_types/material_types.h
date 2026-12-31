/**************************************************************************/
/*  material_types.h                                                      */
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

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "scene/resources/material.h"
#include "scene/resources/shader.h"

// Godot-Noa: a material with a ready-made shader. The shader belongs to the class (it is one shared resource and is
// not saved with the material), the settings are its shader parameters. Because it is a ShaderMaterial, everything
// that works with shader parameters works here too (set_shader_parameter(), animation, next_pass, ...).
class ShaderPresetMaterial : public ShaderMaterial {
	GDCLASS(ShaderPresetMaterial, ShaderMaterial);

	static HashMap<StringName, Ref<Shader>> shaders;

	// The shader's uniform names, for set("hair_color", ...) without the "shader_parameter/" prefix.
	mutable HashSet<StringName> uniform_names;
	mutable Ref<Shader> uniform_names_shader;
	bool _is_uniform(const StringName &p_name) const;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;

	void _use_shader(const StringName &p_id, const char *p_code);

public:
	static void cleanup_shaders();
};

// Cloth, velvet, satin: a soft sheen at grazing angles (Charlie distribution) instead of a hard highlight.
class SheenMaterial : public ShaderPresetMaterial {
	GDCLASS(SheenMaterial, ShaderPresetMaterial);

protected:
	static void _bind_methods() {}

public:
	SheenMaterial();
};

// Thin-film interference: car paint, soap bubbles, beetle shells, oil on water. The colour depends on the angle.
class IridescentMaterial : public ShaderPresetMaterial {
	GDCLASS(IridescentMaterial, ShaderPresetMaterial);

protected:
	static void _bind_methods() {}

public:
	IridescentMaterial();
};

// Human skin: subsurface scattering, light passing through thin parts, pores, peach fuzz.
class SkinMaterial : public ShaderPresetMaterial {
	GDCLASS(SkinMaterial, ShaderPresetMaterial);

	bool sweat_enabled = false;

protected:
	static void _bind_methods();

public:
	// Switches to the shader with the sweat layer (needs UV2 without overlaps and a SkinSweat node that fills the map).
	void set_sweat_enabled(bool p_enabled);
	bool is_sweat_enabled() const;

	SkinMaterial();
};

// Wax, leaves, marble, snow: light shines through thin parts (needs a light with shadows) and scatters under the surface.
// The preset fills in values that work at once, with distances in centimeters.
class TranslucentMaterial : public ShaderPresetMaterial {
	GDCLASS(TranslucentMaterial, ShaderPresetMaterial);

public:
	enum Preset {
		PRESET_CUSTOM,
		PRESET_WAX,
		PRESET_LEAF,
		PRESET_MARBLE,
		PRESET_SNOW,
		PRESET_MAX,
	};

private:
	Preset preset = PRESET_CUSTOM;

protected:
	static void _bind_methods();

public:
	void set_preset(Preset p_preset);
	Preset get_preset() const;

	TranslucentMaterial();
};

VARIANT_ENUM_CAST(TranslucentMaterial::Preset);

// Hair and fur cards: anisotropic highlight along the strands, root to tip colour, translucency.
class HairMaterial : public ShaderPresetMaterial {
	GDCLASS(HairMaterial, ShaderPresetMaterial);

protected:
	static void _bind_methods() {}

public:
	HairMaterial();
};

// Hair as thin ribbons or cards with strand based lighting (primary highlight, light through the strand, tinted second highlight)
// and a minimum width in pixels with matching transparency, so that very thin strands keep their brightness without breaking up.
class StrandHairMaterial : public ShaderPresetMaterial {
	GDCLASS(StrandHairMaterial, ShaderPresetMaterial);

protected:
	static void _bind_methods() {}

public:
	StrandHairMaterial();
};

// Eyes: iris below a glossy cornea with parallax refraction, pupil, sclera.
class EyeMaterial : public ShaderPresetMaterial {
	GDCLASS(EyeMaterial, ShaderPresetMaterial);

protected:
	static void _bind_methods() {}

public:
	EyeMaterial();
};
