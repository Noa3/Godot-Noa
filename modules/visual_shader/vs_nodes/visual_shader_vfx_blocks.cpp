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
