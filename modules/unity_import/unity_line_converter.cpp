/**************************************************************************/
/*  unity_line_converter.cpp                                              */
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

#include "unity_line_converter.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/path_3d.h"
#include "scene/3d/trail_3d.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/curve.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

#include <initializer_list>

namespace {

const char *SPLINE_PATH_SCRIPT = "res://addons/spline_kit/spline_path_3d.gd";
const char *RIBBON_LINE_SCRIPT = "res://addons/spline_kit/ribbon_line_3d.gd";

// Values of Unity's TangentMode (Splines package) and of SplinePath3D.TangentMode (Spline Kit).
enum {
	UNITY_MODE_AUTO_SMOOTH = 0,
	UNITY_MODE_LINEAR = 1,
	UNITY_MODE_MIRRORED = 2,
	UNITY_MODE_CONTINUOUS = 3,
	UNITY_MODE_BROKEN = 4,
};

enum {
	KIT_MODE_FREE = 0,
	KIT_MODE_ALIGNED = 1,
	KIT_MODE_MIRRORED = 2,
	KIT_MODE_SMOOTH = 3,
	KIT_MODE_LINEAR = 4,
};

Vector3 to_godot(const Vector3 &p_v) {
	return Vector3(p_v.x, p_v.y, -p_v.z);
}

Dictionary as_dict(const Variant &p_value) {
	return p_value.get_type() == Variant::DICTIONARY ? Dictionary(p_value) : Dictionary();
}

Array as_array(const Variant &p_value) {
	return p_value.get_type() == Variant::ARRAY ? Array(p_value) : Array();
}

double parse_number(const Variant &p_value, double p_default = 0.0) {
	if (p_value.get_type() == Variant::STRING) {
		const String s = p_value;
		if (s == "Infinity") {
			return Math::INF;
		}
		if (s == "-Infinity") {
			return -Math::INF;
		}
	}
	return UnityYAML::to_float(p_value, p_default);
}

// The first of several possible serialized names (the layout of the Splines package changed between versions).
Variant get_any(const Dictionary &p_dict, std::initializer_list<const char *> p_names) {
	for (const char *name : p_names) {
		if (p_dict.has(name)) {
			return p_dict[name];
		}
	}
	return Variant();
}

void warn(HashSet<String> *r_warnings, const String &p_message) {
	if (r_warnings) {
		r_warnings->insert(p_message);
	}
}

Ref<Script> load_kit_script(const char *p_path) {
	if (!ResourceLoader::exists(p_path)) {
		return Ref<Script>();
	}
	return ResourceLoader::load(p_path, "Script");
}

// ---------------------------------------------------------------------------------------------------------------------
// Curves and gradients (Unity's hermite curves and gradients, read independently of the particle converter).

Ref<Curve> read_curve(const Variant &p_animation_curve, double p_scale = 1.0) {
	Dictionary curve = as_dict(p_animation_curve);
	Array keys = as_array(curve.get("m_Curve", Array()));
	Ref<Curve> out;
	if (keys.is_empty()) {
		return out;
	}
	out.instantiate();
	double max_value = 1.0;
	double min_value = 0.0;
	for (const Variant &item : keys) {
		Dictionary k = as_dict(item);
		const double v = UnityYAML::to_float(k.get("value", 1.0), 1.0) * p_scale;
		max_value = MAX(max_value, v);
		min_value = MIN(min_value, v);
	}
	out->set_min_value(min_value);
	out->set_max_value(max_value);
	for (const Variant &item : keys) {
		Dictionary k = as_dict(item);
		const real_t time = CLAMP(UnityYAML::to_float(k.get("time", 0.0)), 0.0, 1.0);
		const real_t value = UnityYAML::to_float(k.get("value", 1.0), 1.0) * p_scale;
		const double in_slope = parse_number(k.get("inSlope", 0.0));
		const double out_slope = parse_number(k.get("outSlope", 0.0));
		const bool in_inf = !Math::is_finite(in_slope);
		const bool out_inf = !Math::is_finite(out_slope);
		out->add_point(Vector2(time, value), in_inf ? 0.0 : in_slope * p_scale, out_inf ? 0.0 : out_slope * p_scale, in_inf ? Curve::TANGENT_LINEAR : Curve::TANGENT_FREE, out_inf ? Curve::TANGENT_LINEAR : Curve::TANGENT_FREE);
	}
	return out;
}

struct Stop {
	double time;
	Color color;
};

Color lerp_stops(const Vector<Stop> &p_stops, double p_t, bool p_fixed) {
	if (p_stops.is_empty()) {
		return Color(1, 1, 1, 1);
	}
	if (p_t <= p_stops[0].time) {
		return p_stops[0].color;
	}
	for (int i = 0; i + 1 < p_stops.size(); i++) {
		if (p_t < p_stops[i + 1].time) {
			if (p_fixed) {
				return p_stops[i].color;
			}
			const double span = p_stops[i + 1].time - p_stops[i].time;
			const double f = span > 0.0 ? (p_t - p_stops[i].time) / span : 0.0;
			return p_stops[i].color.lerp(p_stops[i + 1].color, f);
		}
	}
	return p_stops[p_stops.size() - 1].color;
}

struct StopLess {
	bool operator()(const Stop &p_a, const Stop &p_b) const { return p_a.time < p_b.time; }
};

// Reads a Unity "Gradient" (up to 8 color keys and 8 alpha keys) into a Godot gradient.
Ref<Gradient> read_gradient(const Variant &p_gradient) {
	Dictionary g = as_dict(p_gradient);
	if (g.is_empty()) {
		return Ref<Gradient>();
	}
	Ref<Gradient> out;
	out.instantiate();
	const int color_keys = CLAMP((int)UnityYAML::to_int(g.get("m_NumColorKeys", 2), 2), 1, 8);
	const int alpha_keys = CLAMP((int)UnityYAML::to_int(g.get("m_NumAlphaKeys", 2), 2), 1, 8);
	const bool fixed = UnityYAML::to_int(g.get("m_Mode", 0)) == 1;
	Vector<Stop> colors;
	Vector<Stop> alphas;
	for (int i = 0; i < color_keys; i++) {
		Color c = UnityYAML::to_color(g.get("key" + itos(i), Variant()));
		colors.push_back({ UnityYAML::to_float(g.get("ctime" + itos(i), 0.0)) / 65535.0, Color(c.r, c.g, c.b, 1.0) });
	}
	for (int i = 0; i < alpha_keys; i++) {
		Color c = UnityYAML::to_color(g.get("key" + itos(i), Variant()));
		alphas.push_back({ UnityYAML::to_float(g.get("atime" + itos(i), 0.0)) / 65535.0, Color(1, 1, 1, c.a) });
	}
	colors.sort_custom<StopLess>();
	alphas.sort_custom<StopLess>();

	Vector<double> times;
	for (const Stop &s : colors) {
		times.push_back(s.time);
	}
	for (const Stop &s : alphas) {
		times.push_back(s.time);
	}
	times.sort();
	PackedFloat32Array offsets;
	PackedColorArray result;
	double last = -1.0;
	for (const double t : times) {
		if (t - last < 1e-6) {
			continue;
		}
		last = t;
		Color c = lerp_stops(colors, t, fixed);
		c.a = lerp_stops(alphas, t, fixed).a;
		offsets.push_back(t);
		result.push_back(c);
	}
	if (offsets.size() == 1) {
		offsets.push_back(MIN(1.0, offsets[0] + 0.001));
		result.push_back(result[0]);
	}
	out->set_offsets(offsets);
	out->set_colors(result);
	out->set_interpolation_mode(fixed ? Gradient::GRADIENT_INTERPOLATE_CONSTANT : Gradient::GRADIENT_INTERPOLATE_LINEAR);
	return out;
}

// The parameters shared by the Trail Renderer and the Line Renderer.
struct LineParams {
	double width_multiplier = 1.0;
	Ref<Curve> width_curve;
	Ref<Gradient> gradient;
	int corner_vertices = 0;
	int cap_vertices = 0;
	int alignment = 0; // 0 view, 1 transform Z.
	int texture_mode = 0; // 0 stretch, 1 tile, 2 distribute per segment, 3 repeat per segment, 4 static.
	bool valid = false;
};

LineParams read_params(const Dictionary &p_fields, HashSet<String> *r_warnings, const String &p_what) {
	LineParams p;
	Dictionary d = as_dict(p_fields.get("m_Parameters", Variant()));
	if (d.is_empty()) {
		warn(r_warnings, p_what + ": the width and color settings use a layout from an old Unity version and were not converted (defaults are used).");
		return p;
	}
	p.valid = true;
	p.width_multiplier = UnityYAML::to_float(d.get("widthMultiplier", 1.0), 1.0);
	p.width_curve = read_curve(d.get("widthCurve", Variant()));
	p.gradient = read_gradient(d.get("colorGradient", Variant()));
	p.corner_vertices = (int)UnityYAML::to_int(d.get("numCornerVertices", 0));
	p.cap_vertices = (int)UnityYAML::to_int(d.get("numCapVertices", 0));
	p.alignment = (int)UnityYAML::to_int(d.get("alignment", 0));
	p.texture_mode = (int)UnityYAML::to_int(d.get("textureMode", 0));
	return p;
}

// ---------------------------------------------------------------------------------------------------------------------
// Materials.

String billboard_vertex_code() {
	return R"(
void vertex() {
	// CUSTOM0 holds the tangent of the line and the half width (signed for the side).
	if (dot(CUSTOM0.xyz, CUSTOM0.xyz) > 0.0) {
		vec3 p = (inverse(MODELVIEW_MATRIX) * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
		p = VERTEX - p;
		vec3 t = CUSTOM0.xyz;
		vec3 binormal = normalize(cross(p, t));
		VERTEX += CUSTOM0.w * binormal;
	}
}
)";
}

Ref<ShaderMaterial> make_line_material(const Ref<Material> &p_unity_material, bool p_billboard) {
	Ref<BaseMaterial3D> source = p_unity_material;
	const bool additive = source.is_valid() && source->get_blend_mode() == BaseMaterial3D::BLEND_MODE_ADD;
	Ref<Texture2D> texture = source.is_valid() ? source->get_texture(BaseMaterial3D::TEXTURE_ALBEDO) : Ref<Texture2D>();
	String code = "shader_type spatial;\nrender_mode ";
	code += additive ? "blend_add" : "blend_mix";
	code += ", depth_draw_never, unshaded, cull_disabled;\n";
	code += "uniform vec4 tint : source_color = vec4(1.0);\n";
	code += "uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable;\n";
	code += "uniform bool use_texture = false;\n";
	if (p_billboard) {
		code += billboard_vertex_code();
	}
	code += R"(
void fragment() {
	vec4 c = COLOR * tint;
	if (use_texture) {
		c *= texture(albedo_texture, UV);
	}
	ALBEDO = c.rgb;
	ALPHA = c.a;
}
)";
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(code);
	Ref<ShaderMaterial> mat;
	mat.instantiate();
	mat->set_shader(shader);
	if (source.is_valid()) {
		mat->set_shader_parameter("tint", source->get_albedo());
	}
	if (texture.is_valid()) {
		mat->set_shader_parameter("albedo_texture", texture);
		mat->set_shader_parameter("use_texture", true);
	}
	return mat;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Splines.

bool UnityLineConverter::is_spline_container(const Dictionary &p_fields) {
	Array splines = as_array(p_fields.get("m_Splines", Variant()));
	if (!splines.is_empty()) {
		return as_dict(splines[0]).has("m_Knots");
	}
	return as_dict(p_fields.get("m_Spline", Variant())).has("m_Knots");
}

namespace {

struct Knot {
	Vector3 position;
	Vector3 tangent_in;
	Vector3 tangent_out;
	int mode = -1; // Unity TangentMode, -1 if not stored.
};

int infer_mode(const Knot &p_knot) {
	const real_t eps = 1e-4;
	if (p_knot.tangent_in.length() < eps && p_knot.tangent_out.length() < eps) {
		return UNITY_MODE_LINEAR;
	}
	if (p_knot.tangent_in.is_equal_approx(-p_knot.tangent_out)) {
		return UNITY_MODE_MIRRORED;
	}
	const Vector3 a = p_knot.tangent_in.normalized();
	const Vector3 b = p_knot.tangent_out.normalized();
	if (a.dot(b) < -0.9999) {
		return UNITY_MODE_CONTINUOUS;
	}
	return UNITY_MODE_BROKEN;
}

int to_kit_mode(int p_unity_mode) {
	switch (p_unity_mode) {
		case UNITY_MODE_LINEAR:
			return KIT_MODE_LINEAR;
		case UNITY_MODE_MIRRORED:
			return KIT_MODE_MIRRORED;
		case UNITY_MODE_CONTINUOUS:
			return KIT_MODE_ALIGNED;
		case UNITY_MODE_BROKEN:
			return KIT_MODE_FREE;
		default:
			return KIT_MODE_SMOOTH;
	}
}

Vector<Knot> read_knots(const Dictionary &p_spline, bool &r_closed, bool &r_has_rotation) {
	Vector<Knot> knots;
	r_closed = UnityYAML::to_int(get_any(p_spline, { "m_Closed", "Closed" })) != 0;
	Array list = as_array(p_spline.get("m_Knots", Variant()));
	Array meta = as_array(get_any(p_spline, { "m_MetaData", "m_Meta" }));
	for (int i = 0; i < list.size(); i++) {
		Dictionary k = as_dict(list[i]);
		Knot knot;
		const Quaternion rotation = UnityYAML::to_quaternion(get_any(k, { "Rotation", "m_Rotation", "rotation" }));
		const bool rotated = !rotation.is_equal_approx(Quaternion());
		r_has_rotation = r_has_rotation || rotated;
		// Tangents are stored in the local space of the knot (rotated by the knot's rotation).
		const Vector3 t_in = UnityYAML::to_vector3(get_any(k, { "TangentIn", "m_TangentIn", "tangentIn" }));
		const Vector3 t_out = UnityYAML::to_vector3(get_any(k, { "TangentOut", "m_TangentOut", "tangentOut" }));
		knot.position = to_godot(UnityYAML::to_vector3(get_any(k, { "Position", "m_Position", "position" })));
		knot.tangent_in = to_godot(rotation.xform(t_in));
		knot.tangent_out = to_godot(rotation.xform(t_out));
		Variant mode = get_any(k, { "Mode", "m_Mode" });
		if (mode.get_type() == Variant::NIL && i < meta.size()) {
			mode = get_any(as_dict(meta[i]), { "Mode", "m_Mode" });
		}
		if (mode.get_type() != Variant::NIL) {
			knot.mode = (int)UnityYAML::to_int(mode);
		}
		knots.push_back(knot);
	}
	return knots;
}

Path3D *make_path(const Vector<Knot> &p_knots, bool p_closed, const Ref<Script> &p_kit_script) {
	Path3D *path = memnew(Path3D);
	if (p_kit_script.is_valid()) {
		path->set_script(p_kit_script);
	}
	Ref<Curve3D> curve;
	curve.instantiate();
	for (const Knot &k : p_knots) {
		curve->add_point(k.position, k.tangent_in, k.tangent_out);
	}
	curve->set_closed(p_closed);
	path->set_curve(curve);
	if (p_kit_script.is_valid()) {
		// Typed array: Array[int].
		Array modes;
		modes.set_typed(Variant::INT, StringName(), Variant());
		for (const Knot &k : p_knots) {
			modes.push_back(to_kit_mode(k.mode >= 0 ? k.mode : infer_mode(k)));
		}
		path->set("point_modes", modes);
		PackedFloat32Array widths;
		widths.resize(p_knots.size());
		widths.fill(1.0f);
		path->set("point_widths", widths);
	}
	return path;
}

} // namespace

Node3D *UnityLineConverter::convert_spline_container(const Inputs &p_inputs, HashSet<String> *r_warnings) {
	const Dictionary &fields = p_inputs.component->data;
	Array splines = as_array(fields.get("m_Splines", Variant()));
	if (splines.is_empty() && fields.has("m_Spline")) {
		splines.push_back(fields["m_Spline"]);
	}
	Ref<Script> kit_script = load_kit_script(SPLINE_PATH_SCRIPT);
	bool any_rotation = false;
	Vector<Path3D *> paths;
	for (int i = 0; i < splines.size(); i++) {
		bool closed = false;
		Vector<Knot> knots = read_knots(as_dict(splines[i]), closed, any_rotation);
		if (knots.size() < 2) {
			warn(r_warnings, "SplineContainer on '" + p_inputs.name + "': spline " + itos(i) + " has fewer than two knots and was skipped.");
			continue;
		}
		paths.push_back(make_path(knots, closed, kit_script));
	}
	if (paths.is_empty()) {
		return nullptr;
	}
	if (any_rotation) {
		warn(r_warnings, "SplineContainer on '" + p_inputs.name + "': the twist of the knot rotations is not converted (the tangents are). Set the tilt of the points in the Path3D editor if the curve is used for a ribbon or a road.");
	}
	if (!kit_script.is_valid()) {
		warn(r_warnings, "SplineContainer on '" + p_inputs.name + "' became a plain Path3D. Install the Spline Kit package to keep the tangent mode of every knot (Auto Smooth, Linear, Mirrored, Continuous, Broken) as editable modes.");
	}
	if (paths.size() == 1) {
		return paths[0];
	}
	Node3D *holder = memnew(Node3D);
	for (int i = 0; i < paths.size(); i++) {
		paths[i]->set_name("Spline " + itos(i + 1));
		holder->add_child(paths[i], true);
	}
	return holder;
}

// ---------------------------------------------------------------------------------------------------------------------
// Trail Renderer.

Node3D *UnityLineConverter::convert_trail(const Inputs &p_inputs, HashSet<String> *r_warnings) {
	const Dictionary &fields = p_inputs.component->data;
	const String what = "TrailRenderer on '" + p_inputs.name + "'";
	LineParams params = read_params(fields, r_warnings, what);
	Trail3D *trail = Object::cast_to<Trail3D>(ClassDB::instantiate("Trail3D"));
	ERR_FAIL_NULL_V(trail, nullptr);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_LIFETIME);
	trail->set_lifetime(UnityYAML::to_float(fields.get("m_Time", 5.0), 5.0));
	trail->set_min_section_length(UnityYAML::to_float(fields.get("m_MinVertexDistance", 0.1), 0.1));
	trail->set_emitting(UnityYAML::to_int(fields.get("m_Emitting", 1), 1) != 0);
	if (params.valid) {
		trail->set_width(params.width_multiplier);
		if (params.width_curve.is_valid()) {
			trail->set_width_curve(params.width_curve);
		}
		if (params.gradient.is_valid()) {
			trail->set_color_gradient(params.gradient);
		}
		trail->set_mesh_alignment(params.alignment == 0 ? LineBase3D::MESH_ALIGNMENT_BILLBOARD : LineBase3D::MESH_ALIGNMENT_LOCAL);
		trail->set_tiling_mode(params.texture_mode == 0 ? LineBase3D::TILING_MODE_STRETCH : LineBase3D::TILING_MODE_TILE);
		if (params.texture_mode > 1) {
			warn(r_warnings, what + ": the texture mode \"Distribute/Repeat Per Segment/Static\" does not exist for trails; \"Tile\" is used.");
		}
		if (params.corner_vertices > 0 || params.cap_vertices > 0) {
			warn(r_warnings, what + ": rounded corners and end caps are not converted (Trail3D has none).");
		}
	}
	if (UnityYAML::to_int(fields.get("m_Autodestruct", 0)) != 0) {
		warn(r_warnings, what + ": Autodestruct was not converted.");
	}
	Ref<BaseMaterial3D> source = p_inputs.material;
	if (source.is_valid()) {
		const bool textured = source->get_texture(BaseMaterial3D::TEXTURE_ALBEDO).is_valid();
		const bool additive = source->get_blend_mode() == BaseMaterial3D::BLEND_MODE_ADD;
		if (textured) {
			trail->set_material_mode(LineBase3D::MATERIAL_MODE_CUSTOM);
			trail->set_material(make_line_material(source, params.alignment == 0));
		} else {
			trail->set_material_mode(additive ? LineBase3D::MATERIAL_MODE_ADD : LineBase3D::MATERIAL_MODE_MIX);
			trail->set_color(source->get_albedo());
		}
	}
	return trail;
}

// ---------------------------------------------------------------------------------------------------------------------
// Line Renderer.

namespace {

// A camera facing (or flat) ribbon along the points, built once. CUSTOM0 carries the tangent and the signed half width
// for the billboard shader; the flat variant is offset on the CPU.
Ref<ArrayMesh> build_line_mesh(const Vector<Vector3> &p_points, bool p_loop, const LineParams &p_params, bool p_billboard) {
	Vector<Vector3> pts = p_points;
	if (p_loop && pts.size() > 2) {
		pts.push_back(pts[0]);
	}
	const int n = pts.size();
	Ref<ArrayMesh> mesh;
	if (n < 2) {
		return mesh;
	}
	Vector<real_t> lengths;
	real_t total = 0.0;
	lengths.push_back(0.0);
	for (int i = 1; i < n; i++) {
		total += pts[i].distance_to(pts[i - 1]);
		lengths.push_back(total);
	}
	PackedVector3Array verts;
	PackedColorArray colors;
	PackedVector2Array uvs;
	PackedFloat32Array custom;
	PackedInt32Array indices;
	for (int i = 0; i < n; i++) {
		Vector3 tangent = (pts[MIN(i + 1, n - 1)] - pts[MAX(i - 1, 0)]);
		if (tangent.length_squared() < 1e-12) {
			tangent = Vector3(1, 0, 0);
		}
		tangent.normalize();
		const real_t t = total > 0.0 ? lengths[i] / total : 0.0;
		real_t half = 0.5 * p_params.width_multiplier;
		if (p_params.width_curve.is_valid()) {
			half *= p_params.width_curve->sample_baked(t);
		}
		Color c(1, 1, 1, 1);
		if (p_params.gradient.is_valid()) {
			c = p_params.gradient->get_color_at_offset(t);
		}
		const real_t u = p_params.texture_mode == 1 ? lengths[i] : t;
		for (int side = 0; side < 2; side++) {
			const real_t sign = side == 0 ? -1.0 : 1.0;
			Vector3 p = pts[i];
			if (!p_billboard) {
				p += tangent.cross(Vector3(0, 0, 1)).normalized() * half * sign;
			}
			verts.push_back(p);
			colors.push_back(c);
			uvs.push_back(Vector2(u, side));
			custom.push_back(tangent.x);
			custom.push_back(tangent.y);
			custom.push_back(tangent.z);
			custom.push_back(p_billboard ? half * sign : 0.0);
		}
	}
	for (int i = 0; i + 1 < n; i++) {
		const int a = i * 2;
		const int b = i * 2 + 1;
		const int c = i * 2 + 2;
		const int d = i * 2 + 3;
		indices.push_back(a);
		indices.push_back(c);
		indices.push_back(b);
		indices.push_back(b);
		indices.push_back(c);
		indices.push_back(d);
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = verts;
	arrays[Mesh::ARRAY_COLOR] = colors;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_INDEX] = indices;
	uint64_t flags = 0;
	if (p_billboard) {
		arrays[Mesh::ARRAY_CUSTOM0] = custom;
		flags = (uint64_t)Mesh::ARRAY_CUSTOM_RGBA_FLOAT << Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT;
	}
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), flags);
	return mesh;
}

} // namespace

Node3D *UnityLineConverter::convert_line(const Inputs &p_inputs, HashSet<String> *r_warnings) {
	const Dictionary &fields = p_inputs.component->data;
	const String what = "LineRenderer on '" + p_inputs.name + "'";
	LineParams params = read_params(fields, r_warnings, what);
	Vector<Vector3> points;
	PackedVector3Array packed;
	for (const Variant &p : as_array(fields.get("m_Positions", Variant()))) {
		const Vector3 v = to_godot(UnityYAML::to_vector3(p));
		points.push_back(v);
		packed.push_back(v);
	}
	if (points.size() < 2) {
		warn(r_warnings, what + " has fewer than two points and was skipped.");
		return nullptr;
	}
	const bool loop = UnityYAML::to_int(fields.get("m_Loop", 0)) != 0;
	const bool world_space = UnityYAML::to_int(fields.get("m_UseWorldSpace", 1), 1) != 0;

	Ref<Script> kit = load_kit_script(RIBBON_LINE_SCRIPT);
	if (kit.is_valid()) {
		// The script extends MeshInstance3D: the node must be of the base type of the script.
		Node3D *line = Object::cast_to<Node3D>(ClassDB::instantiate(kit->get_instance_base_type()));
		ERR_FAIL_NULL_V(line, nullptr);
		line->set_script(kit);
		line->set("positions", packed);
		line->set("loop", loop);
		line->set("use_world_space", world_space);
		line->set("width_multiplier", params.width_multiplier);
		if (params.width_curve.is_valid()) {
			line->set("width_curve", params.width_curve);
		}
		if (params.gradient.is_valid()) {
			line->set("color_gradient", params.gradient);
		}
		line->set("corner_vertices", params.corner_vertices);
		line->set("end_cap_vertices", params.cap_vertices);
		line->set("alignment", params.alignment == 0 ? 0 : 1);
		// RibbonGeometry.TextureMode has the same order as Unity's LineTextureMode for the first four values.
		line->set("texture_mode", MIN(params.texture_mode, 3));
		if (params.texture_mode == 4) {
			warn(r_warnings, what + ": the texture mode \"Static\" is not converted; \"Stretch\" is used.");
			line->set("texture_mode", 0);
		}
		Ref<BaseMaterial3D> source = p_inputs.material;
		if (source.is_valid()) {
			Ref<Texture2D> tex = source->get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
			if (tex.is_valid()) {
				line->set("texture", tex);
			}
			line->set("color", source->get_albedo());
			line->set("blend_mode", source->get_blend_mode() == BaseMaterial3D::BLEND_MODE_ADD ? 1 : 0);
		}
		return line;
	}

	// Without the Spline Kit: a plain mesh.
	if (params.corner_vertices > 0 || params.cap_vertices > 0) {
		warn(r_warnings, what + ": rounded corners and end caps are not converted. Install the Spline Kit package for a real Line Renderer node (RibbonLine3D).");
	} else {
		warn(r_warnings, what + " became a plain mesh. Install the Spline Kit package for a real Line Renderer node (RibbonLine3D) that you can edit.");
	}
	const bool billboard = params.alignment == 0;
	Ref<ArrayMesh> mesh = build_line_mesh(points, loop, params, billboard);
	if (mesh.is_null()) {
		return nullptr;
	}
	MeshInstance3D *mi = memnew(MeshInstance3D);
	mi->set_mesh(mesh);
	mi->set_material_override(make_line_material(p_inputs.material, billboard));
	mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	if (world_space) {
		warn(r_warnings, what + ": the points are in world space in Unity; they were put in the local space of the object. Move the object to the origin if the line looks displaced.");
	}
	return mi;
}
