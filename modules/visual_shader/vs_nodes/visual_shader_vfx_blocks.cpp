/**************************************************************************/
/*  visual_shader_vfx_blocks.cpp                                          */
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

#include "visual_shader_vfx_blocks.h"

namespace {

String value_to_shader(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::BOOL:
			return bool(p_value) ? "true" : "false";
		case Variant::FLOAT:
		case Variant::INT:
			return String::num_real(double(p_value));
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			return vformat("vec3(%s, %s, %s)", String::num_real(v.x), String::num_real(v.y), String::num_real(v.z));
		}
		default:
			return "0.0";
	}
}

} // namespace

void VisualShaderNodeVFXBlock::_apply_defaults() {
	const BlockDef &def = _get_def();
	for (int i = 0; i < def.inputs.size(); i++) {
		set_input_port_default_value(i, def.inputs[i].default_value);
	}
}

String VisualShaderNodeVFXBlock::get_caption() const {
	return _get_def().caption;
}

int VisualShaderNodeVFXBlock::get_input_port_count() const {
	return _get_def().inputs.size();
}

VisualShaderNode::PortType VisualShaderNodeVFXBlock::get_input_port_type(int p_port) const {
	return _get_def().inputs[p_port].type;
}

String VisualShaderNodeVFXBlock::get_input_port_name(int p_port) const {
	return _get_def().inputs[p_port].name;
}

int VisualShaderNodeVFXBlock::get_output_port_count() const {
	return _get_def().outputs.size();
}

VisualShaderNode::PortType VisualShaderNodeVFXBlock::get_output_port_type(int p_port) const {
	return _get_def().outputs[p_port].type;
}

String VisualShaderNodeVFXBlock::get_output_port_name(int p_port) const {
	return _get_def().outputs[p_port].name;
}

String VisualShaderNodeVFXBlock::generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview) const {
	const BlockDef &def = _get_def();
	String code;
	Vector<String> out_names; // The engine passes declarations such as "vec3 n_out2p0".
	for (int i = 0; i < def.outputs.size(); i++) {
		const String decl = p_output_vars[i];
		out_names.push_back(decl.contains_char(' ') ? decl.substr(decl.rfind_char(' ') + 1) : decl);
		switch (def.outputs[i].type) {
			case PORT_TYPE_SCALAR:
				code += "	" + decl + " = 0.0;\n";
				break;
			case PORT_TYPE_BOOLEAN:
				code += "	" + decl + " = false;\n";
				break;
			default:
				code += "	" + decl + " = vec3(0.0);\n";
				break;
		}
	}
	code += def.code;
	for (int i = def.inputs.size() - 1; i >= 0; i--) {
		String expr = p_input_vars[i];
		// The engine names the variable of an unconnected port "n_in<node>p<port>" and fills it with the default value.
		// Ports with a fallback (the position or velocity of the particle) use it as long as nothing is connected.
		const String fallback = def.inputs[i].fallback;
		if (expr.is_empty() || (!fallback.is_empty() && expr.begins_with("n_in"))) {
			expr = fallback.is_empty() ? value_to_shader(get_input_port_default_value(i)) : fallback;
		}
		code = code.replace("{i" + itos(i) + "}", "(" + expr + ")");
	}
	for (int i = def.outputs.size() - 1; i >= 0; i--) {
		code = code.replace("{o" + itos(i) + "}", out_names[i]);
	}
	return code.replace("{id}", itos(p_id));
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetPositionSphere::_get_def() const {
	static const BlockDef def = {
		"Set Position (Sphere)",
		{ { "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "thickness", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "position", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "direction", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 d{id} = __get_random_unit_vec3(__seed);\n"
		"\t\tfloat r1_{id} = max({i1}, 0.0);\n"
		"\t\tfloat r0_{id} = r1_{id} * (1.0 - clamp({i2}, 0.0, 1.0));\n"
		"\t\tfloat r_{id} = pow(mix(r0_{id} * r0_{id} * r0_{id}, r1_{id} * r1_{id} * r1_{id}, __rand_from_seed(__seed)), 1.0 / 3.0);\n"
		"\t\t{o0} = {i0} + d{id} * r_{id};\n"
		"\t\t{o1} = d{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetPositionSphere::VisualShaderNodeVFXSetPositionSphere() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetPositionCone::_get_def() const {
	static const BlockDef def = {
		"Set Position (Cone)",
		{ { "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "base_radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "top_radius", PORT_TYPE_SCALAR, 2.0, "" },
				{ "height", PORT_TYPE_SCALAR, 2.0, "" },
				{ "volume", PORT_TYPE_BOOLEAN, true, "" } },
		{ { "position", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "direction", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tfloat h_{id} = {i4} ? __rand_from_seed(__seed) : 0.0;\n"
		"\t\tfloat a_{id} = __rand_from_seed(__seed) * TAU;\n"
		"\t\tfloat rad_{id} = mix({i1}, {i2}, h_{id}) * sqrt(__rand_from_seed(__seed));\n"
		"\t\tvec3 p_{id} = vec3(cos(a_{id}) * rad_{id}, h_{id} * {i3}, sin(a_{id}) * rad_{id});\n"
		"\t\t{o0} = {i0} + p_{id};\n"
		"\t\t{o1} = length(p_{id}) > 0.00001 ? normalize(p_{id}) : vec3(0.0, 1.0, 0.0);\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetPositionCone::VisualShaderNodeVFXSetPositionCone() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetPositionBox::_get_def() const {
	static const BlockDef def = {
		"Set Position (Box)",
		{ { "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "size", PORT_TYPE_VECTOR_3D, Vector3(1, 1, 1), "" } },
		{ { "position", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "direction", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 p_{id} = (vec3(__rand_from_seed(__seed), __rand_from_seed(__seed), __rand_from_seed(__seed)) - 0.5) * {i1};\n"
		"\t\t{o0} = {i0} + p_{id};\n"
		"\t\t{o1} = length(p_{id}) > 0.00001 ? normalize(p_{id}) : vec3(0.0, 1.0, 0.0);\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetPositionBox::VisualShaderNodeVFXSetPositionBox() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetPositionCircle::_get_def() const {
	static const BlockDef def = {
		"Set Position (Circle)",
		{ { "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "thickness", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "position", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "direction", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tfloat r1_{id} = max({i1}, 0.0);\n"
		"\t\tfloat r0_{id} = r1_{id} * (1.0 - clamp({i2}, 0.0, 1.0));\n"
		"\t\tfloat a_{id} = __rand_from_seed(__seed) * TAU;\n"
		"\t\tfloat r_{id} = sqrt(mix(r0_{id} * r0_{id}, r1_{id} * r1_{id}, __rand_from_seed(__seed)));\n"
		"\t\tvec3 p_{id} = vec3(cos(a_{id}) * r_{id}, 0.0, sin(a_{id}) * r_{id});\n"
		"\t\t{o0} = {i0} + p_{id};\n"
		"\t\t{o1} = length(p_{id}) > 0.00001 ? normalize(p_{id}) : vec3(1.0, 0.0, 0.0);\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetPositionCircle::VisualShaderNodeVFXSetPositionCircle() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical::_get_def() const {
	static const BlockDef def = {
		"Velocity from Direction & Speed (Spherical)",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "min_speed", PORT_TYPE_SCALAR, 1.0, "" },
				{ "max_speed", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 d_{id} = {i0} - {i1};\n"
		"\t\td_{id} = length(d_{id}) > 0.00001 ? normalize(d_{id}) : vec3(0.0, 1.0, 0.0);\n"
		"\t\t{o0} = d_{id} * mix({i2}, {i3}, __rand_from_seed(__seed));\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical::VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXConformToSphere::_get_def() const {
	static const BlockDef def = {
		"Conform to Sphere",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "attraction_speed", PORT_TYPE_SCALAR, 1.0, "" },
				{ "attraction_force", PORT_TYPE_SCALAR, 5.0, "" },
				{ "stick_distance", PORT_TYPE_SCALAR, 0.1, "" },
				{ "stick_force", PORT_TYPE_SCALAR, 10.0, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 rel_{id} = {i0} - {i2};\n"
		"\t\tfloat len_{id} = length(rel_{id});\n"
		"\t\tvec3 nrm_{id} = len_{id} > 0.00001 ? rel_{id} / len_{id} : vec3(0.0, 1.0, 0.0);\n"
		"\t\tvec3 toward_{id} = nrm_{id} * ({i3} - len_{id});\n"
		"\t\tfloat dist_{id} = length(toward_{id});\n"
		"\t\tvec3 v_{id} = {i1};\n"
		"\t\tif (dist_{id} > {i6}) {\n"
		"\t\t\tvec3 want_{id} = normalize(toward_{id}) * {i4};\n"
		"\t\t\tv_{id} += (want_{id} - v_{id}) * clamp({i5} * DELTA, 0.0, 1.0);\n"
		"\t\t} else {\n"
		"\t\t\tv_{id} += toward_{id} * {i7} * DELTA;\n"
		"\t\t\tv_{id} *= 1.0 - clamp({i7} * DELTA * 0.5, 0.0, 1.0);\n"
		"\t\t}\n"
		"\t\t{o0} = v_{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXConformToSphere::VisualShaderNodeVFXConformToSphere() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXCollisionPlane::_get_def() const {
	static const BlockDef def = {
		"Collision (Plane)",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "plane_point", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "plane_normal", PORT_TYPE_VECTOR_3D, Vector3(0, 1, 0), "" },
				{ "bounce", PORT_TYPE_SCALAR, 0.5, "" },
				{ "friction", PORT_TYPE_SCALAR, 0.1, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "collided", PORT_TYPE_BOOLEAN, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 n_{id} = normalize({i3});\n"
		"\t\tvec3 next_{id} = {i0} + {i1} * DELTA;\n"
		"\t\tfloat d_{id} = dot(next_{id} - {i2}, n_{id});\n"
		"\t\tvec3 vel_{id} = {i1};\n"
		"\t\tbool hit_{id} = false;\n"
		"\t\tif (d_{id} < 0.0 && dot(vel_{id}, n_{id}) < 0.0) {\n"
		"\t\t\tvec3 vn_{id} = n_{id} * dot(vel_{id}, n_{id});\n"
		"\t\t\tvec3 vt_{id} = vel_{id} - vn_{id};\n"
		"\t\t\tvel_{id} = vt_{id} * (1.0 - clamp({i5}, 0.0, 1.0)) - vn_{id} * {i4};\n"
		"\t\t\thit_{id} = true;\n"
		"\t\t}\n"
		"\t\t{o0} = vel_{id};\n"
		"\t\t{o1} = hit_{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXCollisionPlane::VisualShaderNodeVFXCollisionPlane() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXCollisionSphere::_get_def() const {
	static const BlockDef def = {
		"Collision (Sphere)",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "bounce", PORT_TYPE_SCALAR, 0.5, "" },
				{ "friction", PORT_TYPE_SCALAR, 0.1, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" },
				{ "collided", PORT_TYPE_BOOLEAN, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 next_{id} = {i0} + {i1} * DELTA;\n"
		"\t\tvec3 rel_{id} = next_{id} - {i2};\n"
		"\t\tfloat len_{id} = length(rel_{id});\n"
		"\t\tvec3 n_{id} = len_{id} > 0.00001 ? rel_{id} / len_{id} : vec3(0.0, 1.0, 0.0);\n"
		"\t\tvec3 vel_{id} = {i1};\n"
		"\t\tbool hit_{id} = false;\n"
		"\t\tif (len_{id} < {i3} && dot(vel_{id}, n_{id}) < 0.0) {\n"
		"\t\t\tvec3 vn_{id} = n_{id} * dot(vel_{id}, n_{id});\n"
		"\t\t\tvec3 vt_{id} = vel_{id} - vn_{id};\n"
		"\t\t\tvel_{id} = vt_{id} * (1.0 - clamp({i5}, 0.0, 1.0)) - vn_{id} * {i4};\n"
		"\t\t\thit_{id} = true;\n"
		"\t\t}\n"
		"\t\t{o0} = vel_{id};\n"
		"\t\t{o1} = hit_{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXCollisionSphere::VisualShaderNodeVFXCollisionSphere() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXKillSphere::_get_def() const {
	static const BlockDef def = {
		"Kill (Sphere)",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "radius", PORT_TYPE_SCALAR, 1.0, "" },
				{ "inverted", PORT_TYPE_BOOLEAN, false, "" } },
		{ { "alive", PORT_TYPE_BOOLEAN, Variant(), "" } },
		"\t{\n"
		"\t\tbool inside_{id} = length({i0} - {i1}) < {i2};\n"
		"\t\t{o0} = {i3} ? inside_{id} : !inside_{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXKillSphere::VisualShaderNodeVFXKillSphere() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXKillBox::_get_def() const {
	static const BlockDef def = {
		"Kill (Box)",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "center", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "" },
				{ "size", PORT_TYPE_VECTOR_3D, Vector3(1, 1, 1), "" },
				{ "inverted", PORT_TYPE_BOOLEAN, false, "" } },
		{ { "alive", PORT_TYPE_BOOLEAN, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 rel_{id} = abs({i0} - {i1});\n"
		"\t\tvec3 half_{id} = abs({i2}) * 0.5;\n"
		"\t\tbool inside_{id} = rel_{id}.x < half_{id}.x && rel_{id}.y < half_{id}.y && rel_{id}.z < half_{id}.z;\n"
		"\t\t{o0} = {i3} ? inside_{id} : !inside_{id};\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXKillBox::VisualShaderNodeVFXKillBox() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXGravity::_get_def() const {
	static const BlockDef def = {
		"Gravity",
		{ { "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "force", PORT_TYPE_VECTOR_3D, Vector3(0, -9.81, 0), "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\t{o0} = {i0} + {i1} * DELTA;\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXGravity::VisualShaderNodeVFXGravity() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXLinearDrag::_get_def() const {
	static const BlockDef def = {
		"Linear Drag",
		{ { "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "drag_coefficient", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\t{o0} = {i0} * max(1.0 - max({i1}, 0.0) * DELTA, 0.0);\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXLinearDrag::VisualShaderNodeVFXLinearDrag() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXTurbulence::_get_def() const {
	static const BlockDef def = {
		"Turbulence",
		{ { "position", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "TRANSFORM[3].xyz" },
				{ "velocity", PORT_TYPE_VECTOR_3D, Vector3(0, 0, 0), "VELOCITY" },
				{ "intensity", PORT_TYPE_SCALAR, 1.0, "" },
				{ "drag", PORT_TYPE_SCALAR, 0.0, "" },
				{ "frequency", PORT_TYPE_SCALAR, 1.0, "" },
				{ "octaves", PORT_TYPE_SCALAR, 1.0, "" },
				{ "roughness", PORT_TYPE_SCALAR, 0.5, "" },
				{ "lacunarity", PORT_TYPE_SCALAR, 2.0, "" },
				{ "evolution_speed", PORT_TYPE_SCALAR, 0.0, "" } },
		{ { "velocity", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tvec3 p_{id} = {i0} * {i4} + vec3(TIME * {i8});\n"
		"\t\tvec3 force_{id} = __vfx_turbulence(p_{id}, {i5}, {i6}, {i7}) * {i2};\n"
		"\t\t{o0} = {i1} + (force_{id} - {i1} * max({i3}, 0.0)) * DELTA;\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXTurbulence::VisualShaderNodeVFXTurbulence() {
	_apply_defaults();
}

String VisualShaderNodeVFXTurbulence::generate_global_per_node(Shader::Mode p_mode, int p_id) const {
	return String(
			"float __vfx_hash(vec3 p) {\n"
			"\tp = fract(p * 0.3183099 + 0.1);\n"
			"\tp *= 17.0;\n"
			"\treturn fract(p.x * p.y * p.z * (p.x + p.y + p.z));\n"
			"}\n"
			"\n"
			"float __vfx_noise(vec3 x) {\n"
			"\tvec3 i = floor(x);\n"
			"\tvec3 f = fract(x);\n"
			"\tf = f * f * (3.0 - 2.0 * f);\n"
			"\tfloat a = mix(mix(__vfx_hash(i), __vfx_hash(i + vec3(1.0, 0.0, 0.0)), f.x), mix(__vfx_hash(i + vec3(0.0, 1.0, 0.0)), __vfx_hash(i + vec3(1.0, 1.0, 0.0)), f.x), f.y);\n"
			"\tfloat b = mix(mix(__vfx_hash(i + vec3(0.0, 0.0, 1.0)), __vfx_hash(i + vec3(1.0, 0.0, 1.0)), f.x), mix(__vfx_hash(i + vec3(0.0, 1.0, 1.0)), __vfx_hash(i + vec3(1.0, 1.0, 1.0)), f.x), f.y);\n"
			"\treturn mix(a, b, f.z) * 2.0 - 1.0;\n"
			"}\n"
			"\n"
			"vec3 __vfx_turbulence(vec3 p, float octaves, float roughness, float lacunarity) {\n"
			"\tvec3 sum = vec3(0.0);\n"
			"\tfloat amp = 1.0;\n"
			"\tfloat norm = 0.0;\n"
			"\tfor (int i = 0; i < 4; i++) {\n"
			"\t\tif (float(i) >= octaves) {\n"
			"\t\t\tbreak;\n"
			"\t\t}\n"
			"\t\tsum += amp * vec3(__vfx_noise(p), __vfx_noise(p + vec3(31.4, 17.1, 5.7)), __vfx_noise(p + vec3(11.3, 47.7, 23.9)));\n"
			"\t\tnorm += amp;\n"
			"\t\tp *= lacunarity;\n"
			"\t\tamp *= roughness;\n"
			"\t}\n"
			"\treturn sum / max(norm, 0.0001);\n"
			"}\n"
			"\n");
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXUpdateAge::_get_def() const {
	static const BlockDef def = {
		"Update Age",
		{

		},
		{ { "age", PORT_TYPE_SCALAR, Variant(), "" },
				{ "alive", PORT_TYPE_BOOLEAN, Variant(), "" } },
		"\t{\n"
		"\t\tCUSTOM.y += DELTA / max(LIFETIME, 0.0001);\n"
		"\t\t{o0} = clamp(CUSTOM.y, 0.0, 1.0);\n"
		"\t\t{o1} = CUSTOM.y <= 1.0;\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXUpdateAge::VisualShaderNodeVFXUpdateAge() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetColorOverLife::_get_def() const {
	static const BlockDef def = {
		"Set Color over Life",
		{ { "age", PORT_TYPE_SCALAR, 0.0, "clamp(CUSTOM.y, 0.0, 1.0)" },
				{ "start_color", PORT_TYPE_VECTOR_3D, Vector3(1, 1, 1), "" },
				{ "end_color", PORT_TYPE_VECTOR_3D, Vector3(1, 0.4, 0.1), "" },
				{ "curve_power", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "color", PORT_TYPE_VECTOR_3D, Variant(), "" } },
		"\t{\n"
		"\t\tfloat t_{id} = pow(clamp({i0}, 0.0, 1.0), max({i3}, 0.0001));\n"
		"\t\t{o0} = mix({i1}, {i2}, t_{id});\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetColorOverLife::VisualShaderNodeVFXSetColorOverLife() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetSizeOverLife::_get_def() const {
	static const BlockDef def = {
		"Set Size over Life",
		{ { "age", PORT_TYPE_SCALAR, 0.0, "clamp(CUSTOM.y, 0.0, 1.0)" },
				{ "start_size", PORT_TYPE_SCALAR, 1.0, "" },
				{ "end_size", PORT_TYPE_SCALAR, 0.0, "" },
				{ "curve_power", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "size", PORT_TYPE_SCALAR, Variant(), "" } },
		"\t{\n"
		"\t\tfloat t_{id} = pow(clamp({i0}, 0.0, 1.0), max({i3}, 0.0001));\n"
		"\t\t{o0} = mix({i1}, {i2}, t_{id});\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetSizeOverLife::VisualShaderNodeVFXSetSizeOverLife() {
	_apply_defaults();
}

const VisualShaderNodeVFXBlock::BlockDef &VisualShaderNodeVFXSetAlphaOverLife::_get_def() const {
	static const BlockDef def = {
		"Set Alpha over Life",
		{ { "age", PORT_TYPE_SCALAR, 0.0, "clamp(CUSTOM.y, 0.0, 1.0)" },
				{ "start_alpha", PORT_TYPE_SCALAR, 1.0, "" },
				{ "end_alpha", PORT_TYPE_SCALAR, 0.0, "" },
				{ "curve_power", PORT_TYPE_SCALAR, 1.0, "" } },
		{ { "alpha", PORT_TYPE_SCALAR, Variant(), "" } },
		"\t{\n"
		"\t\tfloat t_{id} = pow(clamp({i0}, 0.0, 1.0), max({i3}, 0.0001));\n"
		"\t\t{o0} = mix({i1}, {i2}, t_{id});\n"
		"\t}\n"
	};
	return def;
}

VisualShaderNodeVFXSetAlphaOverLife::VisualShaderNodeVFXSetAlphaOverLife() {
	_apply_defaults();
}
