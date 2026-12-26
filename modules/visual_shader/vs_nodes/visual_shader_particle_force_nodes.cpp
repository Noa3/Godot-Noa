/**************************************************************************/
/*  visual_shader_particle_force_nodes.cpp                                */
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

#include "visual_shader_particle_force_nodes.h"

void VisualShaderNodeParticleForce::_add_input(const char *p_name, PortType p_type, const Variant &p_default) {
	inputs.push_back({ p_name, p_type });
	set_input_port_default_value(inputs.size() - 1, p_default);
}

String VisualShaderNodeParticleForce::_in(int p_index, const String *p_input_vars) const {
	if (!p_input_vars[p_index].is_empty()) {
		return p_input_vars[p_index];
	}
	const Variant value = get_input_port_default_value(p_index);
	if (inputs[p_index].type == PORT_TYPE_VECTOR_3D) {
		return "vec3" + String(value);
	}
	return "float(" + String(value) + ")";
}

VisualShaderNode::PortType VisualShaderNodeParticleForce::get_input_port_type(int p_port) const {
	ERR_FAIL_INDEX_V(p_port, inputs.size(), PORT_TYPE_SCALAR);
	return inputs[p_port].type;
}

String VisualShaderNodeParticleForce::get_input_port_name(int p_port) const {
	ERR_FAIL_INDEX_V(p_port, inputs.size(), String());
	return inputs[p_port].name;
}

// Turbulence

String VisualShaderNodeParticleTurbulence::generate_global_per_node(Shader::Mode p_mode, int p_id) const {
	String code;
	code += "float __force_hash(vec3 p) {\n";
	code += "	p = fract(p * 0.3183099 + vec3(0.1));\n";
	code += "	p *= 17.0;\n";
	code += "	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));\n";
	code += "}\n\n";

	code += "float __force_noise(vec3 x) {\n";
	code += "	vec3 i = floor(x);\n";
	code += "	vec3 f = fract(x);\n";
	code += "	f = f * f * (vec3(3.0) - 2.0 * f);\n";
	code += "	float a = mix(__force_hash(i), __force_hash(i + vec3(1.0, 0.0, 0.0)), f.x);\n";
	code += "	float b = mix(__force_hash(i + vec3(0.0, 1.0, 0.0)), __force_hash(i + vec3(1.0, 1.0, 0.0)), f.x);\n";
	code += "	float c = mix(__force_hash(i + vec3(0.0, 0.0, 1.0)), __force_hash(i + vec3(1.0, 0.0, 1.0)), f.x);\n";
	code += "	float d = mix(__force_hash(i + vec3(0.0, 1.0, 1.0)), __force_hash(i + vec3(1.0, 1.0, 1.0)), f.x);\n";
	code += "	return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);\n";
	code += "}\n\n";

	code += "vec3 __force_noise_vec(vec3 p) {\n";
	code += "	return vec3(__force_noise(p), __force_noise(p + vec3(31.4, 17.1, 5.3)), __force_noise(p + vec3(7.7, 61.2, 23.9)));\n";
	code += "}\n\n";

	// Curl of the noise field: divergence free, so particles swirl without piling up.
	code += "vec3 __force_curl(vec3 p) {\n";
	code += "	float e = 0.1;\n";
	code += "	vec3 dx = __force_noise_vec(p + vec3(e, 0.0, 0.0)) - __force_noise_vec(p - vec3(e, 0.0, 0.0));\n";
	code += "	vec3 dy = __force_noise_vec(p + vec3(0.0, e, 0.0)) - __force_noise_vec(p - vec3(0.0, e, 0.0));\n";
	code += "	vec3 dz = __force_noise_vec(p + vec3(0.0, 0.0, e)) - __force_noise_vec(p - vec3(0.0, 0.0, e));\n";
	code += "	return vec3(dy.z - dz.y, dz.x - dx.z, dx.y - dy.x) / (2.0 * e);\n";
	code += "}\n\n";
	return code;
}

String VisualShaderNodeParticleTurbulence::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	String code;
	code += "	" + p_output_vars[0] + " = __force_curl(TRANSFORM[3].xyz * " + _in(1, p_input_vars) + " + vec3(0.0, 0.0, TIME * " + _in(2, p_input_vars) + ")) * " + _in(0, p_input_vars) + ";\n";
	return code;
}

VisualShaderNodeParticleTurbulence::VisualShaderNodeParticleTurbulence() {
	caption = "ParticleTurbulence";
	_add_input("strength", PORT_TYPE_SCALAR, 1.0);
	_add_input("scale", PORT_TYPE_SCALAR, 1.0);
	_add_input("speed", PORT_TYPE_SCALAR, 0.5);
}

// Drag

String VisualShaderNodeParticleDrag::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	return "	" + p_output_vars[0] + " = -VELOCITY * " + _in(0, p_input_vars) + ";\n";
}

VisualShaderNodeParticleDrag::VisualShaderNodeParticleDrag() {
	caption = "ParticleDrag";
	_add_input("drag", PORT_TYPE_SCALAR, 1.0);
}

// Vortex

String VisualShaderNodeParticleVortex::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	String code;
	code += "	{\n";
	code += "		vec3 __axis = " + _in(1, p_input_vars) + ";\n";
	code += "		__axis = length(__axis) > 0.0 ? normalize(__axis) : vec3(0.0, 1.0, 0.0);\n";
	code += "		vec3 __from_center = TRANSFORM[3].xyz - EMISSION_TRANSFORM[3].xyz - " + _in(2, p_input_vars) + ";\n";
	code += "		" + p_output_vars[0] + " = cross(__axis, __from_center) * " + _in(0, p_input_vars) + ";\n";
	code += "	}\n";
	return code;
}

VisualShaderNodeParticleVortex::VisualShaderNodeParticleVortex() {
	caption = "ParticleVortex";
	_add_input("strength", PORT_TYPE_SCALAR, 1.0);
	_add_input("axis", PORT_TYPE_VECTOR_3D, Vector3(0, 1, 0));
	_add_input("center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0));
}

// Attract point

String VisualShaderNodeParticleAttractPoint::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	String code;
	code += "	{\n";
	code += "		vec3 __to_target = EMISSION_TRANSFORM[3].xyz + " + _in(1, p_input_vars) + " - TRANSFORM[3].xyz;\n";
	code += "		" + p_output_vars[0] + " = length(__to_target) > 0.001 ? normalize(__to_target) * " + _in(0, p_input_vars) + " : vec3(0.0);\n";
	code += "	}\n";
	return code;
}

VisualShaderNodeParticleAttractPoint::VisualShaderNodeParticleAttractPoint() {
	caption = "ParticleAttractPoint";
	_add_input("strength", PORT_TYPE_SCALAR, 1.0);
	_add_input("target", PORT_TYPE_VECTOR_3D, Vector3(0, 1, 0));
}

// Age

String VisualShaderNodeParticleAge::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	String code;
	code += "	if (RESTART) {\n";
	code += "		CUSTOM.y = 0.0;\n";
	code += "	}\n";
	code += "	CUSTOM.y += DELTA / LIFETIME;\n";
	code += "	" + p_output_vars[0] + " = min(CUSTOM.y, 1.0);\n";
	code += "	" + p_output_vars[1] + " = CUSTOM.y < 1.0;\n";
	return code;
}

// Over life

String VisualShaderNodeParticleOverLife::get_output_port_name(int p_port) const {
	static const char *names[] = { "color", "alpha", "scale" };
	ERR_FAIL_INDEX_V(p_port, 3, String());
	return names[p_port];
}

String VisualShaderNodeParticleOverLife::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	String code;
	code += "	{\n";
	code += "		float __age = clamp(" + _in(0, p_input_vars) + ", 0.0, 1.0);\n";
	code += "		float __fade_in = " + _in(5, p_input_vars) + ";\n";
	code += "		float __fade_out = max(" + _in(6, p_input_vars) + ", 0.0001);\n";
	code += "		" + p_output_vars[0] + " = mix(" + _in(1, p_input_vars) + ", " + _in(2, p_input_vars) + ", __age);\n";
	code += "		" + p_output_vars[1] + " = (__fade_in > 0.0 ? clamp(__age / __fade_in, 0.0, 1.0) : 1.0) * (1.0 - smoothstep(1.0 - __fade_out, 1.0, __age)) * " + _in(7, p_input_vars) + ";\n";
	code += "		" + p_output_vars[2] + " = mix(" + _in(3, p_input_vars) + ", " + _in(4, p_input_vars) + ", __age);\n";
	code += "	}\n";
	return code;
}

VisualShaderNodeParticleOverLife::VisualShaderNodeParticleOverLife() {
	caption = "ParticleOverLife";
	_add_input("age", PORT_TYPE_SCALAR, 0.0);
	_add_input("start_color", PORT_TYPE_VECTOR_3D, Vector3(1, 1, 1));
	_add_input("end_color", PORT_TYPE_VECTOR_3D, Vector3(1, 1, 1));
	_add_input("start_size", PORT_TYPE_SCALAR, 1.0);
	_add_input("end_size", PORT_TYPE_SCALAR, 1.0);
	_add_input("fade_in", PORT_TYPE_SCALAR, 0.1);
	_add_input("fade_out", PORT_TYPE_SCALAR, 0.5);
	_add_input("opacity", PORT_TYPE_SCALAR, 1.0);
}
