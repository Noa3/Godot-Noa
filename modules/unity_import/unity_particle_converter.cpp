/**************************************************************************/
/*  unity_particle_converter.cpp                                          */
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

#include "unity_particle_converter.h"

#include "unity_project.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/templates/vector.h"
#include "scene/3d/gpu_particles_3d.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/curve.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/particle_process_material.h"

namespace {

// Values of ParticleProcessMaterial.EmissionShape. The new shapes are set by number because the importer must also build
// against an engine that does not have them.
enum {
	SHAPE_POINT = 0,
	SHAPE_SPHERE = 1,
	SHAPE_SPHERE_SURFACE = 2,
	SHAPE_BOX = 3,
	SHAPE_RING = 6,
	SHAPE_CONE = 7,
	SHAPE_HEMISPHERE = 8,
	SHAPE_CIRCLE = 9,
	SHAPE_EDGE = 10,
	SHAPE_RECTANGLE = 11,
};

// Values of Unity's ParticleSystemShapeType.
enum {
	UNITY_SHAPE_SPHERE = 0,
	UNITY_SHAPE_SPHERE_SHELL = 1,
	UNITY_SHAPE_HEMISPHERE = 2,
	UNITY_SHAPE_HEMISPHERE_SHELL = 3,
	UNITY_SHAPE_CONE = 4,
	UNITY_SHAPE_BOX = 5,
	UNITY_SHAPE_MESH = 6,
	UNITY_SHAPE_CONE_VOLUME = 7,
	UNITY_SHAPE_CIRCLE = 8,
	UNITY_SHAPE_EDGE = 9,
	UNITY_SHAPE_MESH_RENDERER = 10,
	UNITY_SHAPE_SKINNED_MESH_RENDERER = 11,
	UNITY_SHAPE_BOX_SHELL = 12,
	UNITY_SHAPE_BOX_EDGE = 13,
	UNITY_SHAPE_DONUT = 14,
	UNITY_SHAPE_RECTANGLE = 15,
	UNITY_SHAPE_SPRITE = 16,
	UNITY_SHAPE_SPRITE_RENDERER = 17,
};

const int CURVE_SAMPLES = 64;
const char *WORLD_GRAVITY_META = "_unity_world_gravity";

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

// A value that Unity wrote either as a plain number or as a "{value: .., mode: ..}" block.
double plain_value(const Variant &p_value, double p_default) {
	if (p_value.get_type() == Variant::DICTIONARY) {
		Dictionary d = p_value;
		return UnityYAML::to_float(d.get("value", p_default), p_default);
	}
	return UnityYAML::to_float(p_value, p_default);
}

Dictionary as_dict(const Variant &p_value) {
	return p_value.get_type() == Variant::DICTIONARY ? Dictionary(p_value) : Dictionary();
}

bool is_enabled(const Dictionary &p_module) {
	return !p_module.is_empty() && UnityYAML::to_int(p_module.get("enabled", 0)) != 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Animation curves (Unity's hermite splines).

struct CurveKey {
	double time = 0.0;
	double value = 0.0;
	double in_slope = 0.0;
	double out_slope = 0.0;
};

Vector<CurveKey> read_keys(const Variant &p_animation_curve) {
	Vector<CurveKey> keys;
	Dictionary curve = as_dict(p_animation_curve);
	Variant list = curve.get("m_Curve", Array());
	if (list.get_type() != Variant::ARRAY) {
		return keys;
	}
	Array arr = list;
	for (const Variant &item : arr) {
		if (item.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary k = item;
		CurveKey key;
		key.time = UnityYAML::to_float(k.get("time", 0.0));
		key.value = UnityYAML::to_float(k.get("value", 0.0));
		key.in_slope = parse_number(k.get("inSlope", 0.0));
		key.out_slope = parse_number(k.get("outSlope", 0.0));
		keys.push_back(key);
	}
	return keys;
}

double eval_keys(const Vector<CurveKey> &p_keys, double p_t) {
	const int n = p_keys.size();
	if (n == 0) {
		return 0.0;
	}
	if (p_t <= p_keys[0].time) {
		return p_keys[0].value;
	}
	if (p_t >= p_keys[n - 1].time) {
		return p_keys[n - 1].value;
	}
	int i = 0;
	while (i + 1 < n - 1 && p_keys[i + 1].time <= p_t) {
		i++;
	}
	const CurveKey &a = p_keys[i];
	const CurveKey &b = p_keys[i + 1];
	const double dt = b.time - a.time;
	if (dt <= 0.0) {
		return b.value;
	}
	if (!Math::is_finite(a.out_slope) || !Math::is_finite(b.in_slope)) {
		return a.value; // Constant tangent: a step.
	}
	const double s = (p_t - a.time) / dt;
	const double s2 = s * s;
	const double s3 = s2 * s;
	return (2 * s3 - 3 * s2 + 1) * a.value + (s3 - 2 * s2 + s) * dt * a.out_slope + (-2 * s3 + 3 * s2) * b.value + (s3 - s2) * dt * b.in_slope;
}

// ---------------------------------------------------------------------------------------------------------------------
// MinMaxCurve: minMaxState 0 constant, 1 curve, 2 random between two curves, 3 random between two constants.

struct MinMax {
	int state = 0;
	double scalar = 0.0;
	double min_scalar = 0.0;
	Variant max_curve;
	Variant min_curve;
	bool valid = false;
};

MinMax read_min_max(const Variant &p_value, double p_default = 0.0) {
	MinMax m;
	m.valid = true;
	if (p_value.get_type() != Variant::DICTIONARY) {
		m.scalar = UnityYAML::to_float(p_value, p_default);
		m.min_scalar = m.scalar;
		return m;
	}
	Dictionary d = p_value;
	if (!d.has("minMaxState")) {
		// Old layout or a "{value: ..}" block.
		m.scalar = plain_value(p_value, p_default);
		m.min_scalar = m.scalar;
		return m;
	}
	m.state = (int)UnityYAML::to_int(d.get("minMaxState", 0));
	m.scalar = UnityYAML::to_float(d.get("scalar", p_default), p_default);
	m.min_scalar = UnityYAML::to_float(d.get("minScalar", m.scalar), m.scalar);
	m.max_curve = d.get("maxCurve", Variant());
	m.min_curve = d.get("minCurve", Variant());
	return m;
}

// The value at normalized time t (the middle of a random range for the random states).
double min_max_at(const MinMax &p_m, double p_t) {
	switch (p_m.state) {
		case 1:
			return eval_keys(read_keys(p_m.max_curve), p_t) * p_m.scalar;
		case 2:
			return 0.5 * (eval_keys(read_keys(p_m.max_curve), p_t) + eval_keys(read_keys(p_m.min_curve), p_t)) * p_m.scalar;
		case 3:
			return 0.5 * (p_m.min_scalar + p_m.scalar);
		default:
			return p_m.scalar;
	}
}

// The range of values a start property can take. Returns false if a curve was reduced to a constant range.
bool min_max_range(const MinMax &p_m, double &r_lo, double &r_hi) {
	switch (p_m.state) {
		case 1:
		case 2: {
			Vector<CurveKey> a = read_keys(p_m.max_curve);
			Vector<CurveKey> b = read_keys(p_m.min_curve);
			r_lo = Math::INF;
			r_hi = -Math::INF;
			for (int i = 0; i <= CURVE_SAMPLES; i++) {
				const double t = double(i) / CURVE_SAMPLES;
				const double v1 = eval_keys(a, t) * p_m.scalar;
				r_lo = MIN(r_lo, v1);
				r_hi = MAX(r_hi, v1);
				if (p_m.state == 2) {
					const double v2 = eval_keys(b, t) * p_m.scalar;
					r_lo = MIN(r_lo, v2);
					r_hi = MAX(r_hi, v2);
				}
			}
			return Math::is_equal_approx(r_lo, r_hi);
		}
		case 3:
			r_lo = MIN(p_m.min_scalar, p_m.scalar);
			r_hi = MAX(p_m.min_scalar, p_m.scalar);
			return true;
		default:
			r_lo = r_hi = p_m.scalar;
			return true;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Gradients.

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
	Ref<Gradient> out;
	out.instantiate();
	if (g.is_empty()) {
		return out;
	}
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

Ref<GradientTexture1D> gradient_texture(const Ref<Gradient> &p_gradient) {
	Ref<GradientTexture1D> tex;
	tex.instantiate();
	tex->set_gradient(p_gradient);
	tex->set_width(256);
	return tex;
}

// ---------------------------------------------------------------------------------------------------------------------

Quaternion unity_euler_to_godot(const Vector3 &p_degrees) {
	// Unity applies z, then x, then y. The importer mirrors Z, which turns (x, y, z, w) into (-x, -y, z, w).
	const Vector3 r = p_degrees * Math::PI / 180.0;
	const Quaternion qx(Vector3(1, 0, 0), r.x);
	const Quaternion qy(Vector3(0, 1, 0), r.y);
	const Quaternion qz(Vector3(0, 0, 1), r.z);
	const Quaternion q = qy * qx * qz;
	return Quaternion(-q.x, -q.y, q.z, q.w);
}

struct Builder {
	const UnityParticleConverter::Inputs &in;
	HashSet<String> *warnings;
	Dictionary sys;
	Ref<ParticleProcessMaterial> pm;
	HashSet<String> missing_properties;
	HashSet<String> ignored_modules;
	double lifetime_max = 5.0;
	double lifetime_min = 5.0;
	double speed_max = 0.0;
	double gravity_scale = 0.0;
	double size_max = 1.0;
	double reach_extra = 0.0; // Added to the visibility box, from shape and modules.
	bool trails = false; // Trails module: GPU particle trails with a ribbon mesh.
	double trail_lifetime = 0.0; // Seconds.
	MinMax trail_width;
	bool trail_width_from_size = true;

	Builder(const UnityParticleConverter::Inputs &p_in, HashSet<String> *p_warnings) :
			in(p_in), warnings(p_warnings) {}

	void warn(const String &p_text) {
		if (warnings) {
			warnings->insert("ParticleSystem on '" + in.name + "': " + p_text);
		}
	}

	// Sets a property of the process material by name. Properties of a newer engine are reported once.
	void set_pm(const StringName &p_property, const Variant &p_value) {
		if (!ClassDB::has_property("ParticleProcessMaterial", p_property)) {
			missing_properties.insert(String(p_property));
			return;
		}
		pm->set(p_property, p_value);
	}

	Dictionary module(const char *p_name) {
		return as_dict(sys.get(p_name, Variant()));
	}

	bool module_on(const char *p_name, const char *p_label) {
		Dictionary m = module(p_name);
		if (!is_enabled(m)) {
			return false;
		}
		if (p_label) {
			ignored_modules.insert(p_label);
		}
		return true;
	}

	// A curve texture with a range wide enough for its values (Curve clamps to min_value/max_value).
	Ref<CurveTexture> curve_tex(const MinMax &p_m, double p_multiplier = 1.0, double *r_constant = nullptr) {
		Vector<double> v;
		double lo = Math::INF;
		double hi = -Math::INF;
		for (int i = 0; i <= CURVE_SAMPLES; i++) {
			const double x = min_max_at(p_m, double(i) / CURVE_SAMPLES) * p_multiplier;
			v.push_back(x);
			lo = MIN(lo, x);
			hi = MAX(hi, x);
		}
		if (Math::is_equal_approx(lo, hi)) {
			if (r_constant) {
				*r_constant = lo;
			}
			return Ref<CurveTexture>();
		}
		Ref<Curve> curve;
		curve.instantiate();
		curve->set_min_value(MIN(0.0, lo));
		curve->set_max_value(MAX(1.0, hi));
		for (int i = 0; i < v.size(); i++) {
			curve->add_point(Vector2(double(i) / CURVE_SAMPLES, v[i]), 0, 0, Curve::TANGENT_LINEAR, Curve::TANGENT_LINEAR);
		}
		Ref<CurveTexture> tex;
		tex.instantiate();
		tex->set_curve(curve);
		return tex;
	}

	void build();
	void apply_initial(Dictionary p_initial);
	void apply_shape(Dictionary p_shape, Transform3D &r_shape_transform);
	void apply_emission(Object *p_node, Dictionary p_emission, bool p_has_timeline);
	void apply_modules();
	void apply_trails(Dictionary p_trail);
	Ref<Material> make_draw_material(int p_render_mode, int p_tiles_x, int p_tiles_y);
};

} // namespace

namespace {

bool has_new_shapes() {
	return ClassDB::has_property("ParticleProcessMaterial", "emission_cone_angle");
}

void Builder::apply_initial(Dictionary p_initial) {
	double lo = 0.0;
	double hi = 0.0;

	const MinMax life = read_min_max(p_initial.get("startLifetime", Variant()), 5.0);
	if (!min_max_range(life, lo, hi)) {
		warn("start lifetime is a curve; the range of the curve is used.");
	}
	lifetime_max = MAX(hi, 0.01);
	lifetime_min = MAX(lo, 0.0);
	pm->set_lifetime_randomness(lifetime_max > 0.0 ? CLAMP(1.0 - lifetime_min / lifetime_max, 0.0, 1.0) : 0.0);

	const MinMax speed = read_min_max(p_initial.get("startSpeed", Variant()), 5.0);
	if (!min_max_range(speed, lo, hi)) {
		warn("start speed is a curve; the range of the curve is used.");
	}
	pm->set_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, lo);
	pm->set_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, hi);
	speed_max = MAX(Math::abs(lo), Math::abs(hi));

	const MinMax size = read_min_max(p_initial.get("startSize", Variant()), 1.0);
	if (!min_max_range(size, lo, hi)) {
		warn("start size is a curve; the range of the curve is used.");
	}
	pm->set_param_min(ParticleProcessMaterial::PARAM_SCALE, lo);
	pm->set_param_max(ParticleProcessMaterial::PARAM_SCALE, hi);
	size_max = MAX(Math::abs(lo), Math::abs(hi));
	if (UnityYAML::to_int(p_initial.get("size3D", 0)) != 0) {
		warn("3D start size: only the X size is used.");
	}

	// Unity stores rotations in radians.
	const MinMax rot = read_min_max(p_initial.get("startRotation", Variant()), 0.0);
	if (!min_max_range(rot, lo, hi)) {
		warn("start rotation is a curve; the range of the curve is used.");
	}
	pm->set_param_min(ParticleProcessMaterial::PARAM_ANGLE, Math::rad_to_deg(lo));
	pm->set_param_max(ParticleProcessMaterial::PARAM_ANGLE, Math::rad_to_deg(hi));
	if (UnityYAML::to_int(p_initial.get("rotation3D", 0)) != 0) {
		warn("3D start rotation: only the Z rotation is used.");
	}

	Dictionary color = as_dict(p_initial.get("startColor", Variant()));
	const int color_state = (int)UnityYAML::to_int(color.get("minMaxState", 0));
	switch (color_state) {
		case 1:
		case 4:
		case 3: {
			Ref<Gradient> g = read_gradient(color.get("maxGradient", Variant()));
			pm->set_color_initial_ramp(gradient_texture(g));
			if (color_state == 3) {
				warn("start color between two gradients: only the first gradient is used.");
			}
		} break;
		case 2: {
			Ref<Gradient> g;
			g.instantiate();
			PackedFloat32Array offsets;
			offsets.push_back(0.0);
			offsets.push_back(1.0);
			PackedColorArray colors;
			colors.push_back(UnityYAML::to_color(color.get("minColor", Variant())));
			colors.push_back(UnityYAML::to_color(color.get("maxColor", Variant())));
			g->set_offsets(offsets);
			g->set_colors(colors);
			pm->set_color_initial_ramp(gradient_texture(g));
		} break;
		default:
			pm->set_color(UnityYAML::to_color(color.get("maxColor", Variant())));
			break;
	}

	const MinMax gravity = read_min_max(p_initial.get("gravityModifier", Variant()), 0.0);
	min_max_range(gravity, lo, hi);
	gravity_scale = hi;
	pm->set_gravity(Vector3(0, -9.81 * hi, 0));
}

void Builder::apply_shape(Dictionary p_shape, Transform3D &r_shape_transform) {
	const bool new_shapes = has_new_shapes();
	pm->set_spread(0.0);
	pm->set_flatness(0.0);
	pm->set_direction(Vector3(0, 0, -1));
	if (new_shapes) {
		set_pm("particle_flag_direction_from_shape", true);
	}

	if (!is_enabled(p_shape)) {
		pm->set_emission_shape(ParticleProcessMaterial::EMISSION_SHAPE_POINT);
		return;
	}

	const int type = (int)UnityYAML::to_int(p_shape.get("type", 4), 4);
	const double radius = plain_value(p_shape.get("radius", 1.0), 1.0);
	const double arc = plain_value(p_shape.get("arc", 360.0), 360.0);
	const double angle = UnityYAML::to_float(p_shape.get("angle", 25.0), 25.0);
	const double length = UnityYAML::to_float(p_shape.get("length", 5.0), 5.0);
	const double thickness = CLAMP(UnityYAML::to_float(p_shape.get("radiusThickness", 1.0), 1.0), 0.0, 1.0);
	const Vector3 scale = UnityYAML::to_vector3(p_shape.get("m_Scale", Variant()), Vector3(1, 1, 1));
	const Vector3 pos = UnityYAML::to_vector3(p_shape.get("m_Position", Variant()));
	const Vector3 rot = UnityYAML::to_vector3(p_shape.get("m_Rotation", Variant()));
	const double scale_max = MAX(Math::abs(scale.x), MAX(Math::abs(scale.y), Math::abs(scale.z)));

	int shape = SHAPE_POINT;
	switch (type) {
		case UNITY_SHAPE_SPHERE:
		case UNITY_SHAPE_SPHERE_SHELL: {
			shape = (type == UNITY_SHAPE_SPHERE_SHELL || thickness < 0.01) ? SHAPE_SPHERE_SURFACE : SHAPE_SPHERE;
			pm->set_emission_sphere_radius(MAX(radius, 0.01));
			reach_extra = radius * scale_max;
			if (shape == SHAPE_SPHERE && thickness < 0.99) {
				warn("sphere shape with partial radius thickness: emits from the whole volume.");
			}
			if (!new_shapes) {
				pm->set_spread(180.0);
				warn("emission directions of the sphere shape need the shape changes of the particle material (spread 180 used instead).");
			}
		} break;
		case UNITY_SHAPE_HEMISPHERE:
		case UNITY_SHAPE_HEMISPHERE_SHELL: {
			reach_extra = radius * scale_max;
			if (new_shapes) {
				shape = SHAPE_HEMISPHERE;
				set_pm("emission_shape_radius", radius);
				set_pm("emission_shape_thickness", type == UNITY_SHAPE_HEMISPHERE_SHELL ? 0.0 : thickness);
			} else {
				shape = SHAPE_SPHERE;
				pm->set_emission_sphere_radius(MAX(radius, 0.01));
				pm->set_spread(90.0);
				warn("hemisphere shape needs the shape changes of the particle material (a sphere was used).");
			}
		} break;
		case UNITY_SHAPE_CONE:
		case UNITY_SHAPE_CONE_VOLUME: {
			reach_extra = (radius + (type == UNITY_SHAPE_CONE_VOLUME ? length : 0.0)) * scale_max;
			if (new_shapes) {
				shape = SHAPE_CONE;
				set_pm("emission_cone_angle", MIN(angle, 89.0));
				set_pm("emission_cone_length", type == UNITY_SHAPE_CONE_VOLUME ? length : 0.0);
				set_pm("emission_shape_radius", radius);
				set_pm("emission_shape_arc", arc);
				set_pm("emission_shape_thickness", thickness);
			} else {
				shape = SHAPE_POINT;
				pm->set_spread(angle);
				warn("cone shape needs the shape changes of the particle material (a point with spread was used).");
			}
		} break;
		case UNITY_SHAPE_BOX:
		case UNITY_SHAPE_BOX_SHELL:
		case UNITY_SHAPE_BOX_EDGE: {
			shape = SHAPE_BOX;
			pm->set_emission_box_extents(Vector3(0.5, 0.5, 0.5));
			reach_extra = 0.5 * scale_max;
			if (type != UNITY_SHAPE_BOX) {
				warn("box shell and box edge emit from the whole box volume.");
			}
		} break;
		case UNITY_SHAPE_CIRCLE: {
			reach_extra = radius * scale_max;
			if (new_shapes) {
				shape = SHAPE_CIRCLE;
				set_pm("emission_shape_radius", radius);
				set_pm("emission_shape_arc", arc);
				set_pm("emission_shape_thickness", thickness);
			} else {
				shape = SHAPE_RING;
				pm->set_emission_ring_axis(Vector3(0, 0, 1));
				pm->set_emission_ring_radius(MAX(radius, 0.01));
				pm->set_emission_ring_inner_radius(radius * (1.0 - thickness));
				pm->set_emission_ring_height(0.0);
				warn("circle shape needs the shape changes of the particle material (a ring was used, the arc is ignored).");
			}
		} break;
		case UNITY_SHAPE_EDGE: {
			reach_extra = radius * scale_max;
			if (new_shapes) {
				shape = SHAPE_EDGE;
				set_pm("emission_shape_radius", radius);
			} else {
				shape = SHAPE_BOX;
				pm->set_emission_box_extents(Vector3(radius, 0, 0));
				warn("edge shape needs the shape changes of the particle material (a flat box was used).");
			}
		} break;
		case UNITY_SHAPE_RECTANGLE: {
			reach_extra = 0.5 * scale_max;
			if (new_shapes) {
				shape = SHAPE_RECTANGLE;
				pm->set_emission_box_extents(Vector3(0.5, 0.5, 0));
			} else {
				shape = SHAPE_BOX;
				pm->set_emission_box_extents(Vector3(0.5, 0.5, 0));
				warn("rectangle shape needs the shape changes of the particle material (a flat box was used).");
			}
		} break;
		case UNITY_SHAPE_DONUT: {
			const double tube = UnityYAML::to_float(p_shape.get("donutRadius", 0.2), 0.2);
			shape = SHAPE_RING;
			pm->set_emission_ring_axis(Vector3(0, 0, 1));
			pm->set_emission_ring_radius(radius + tube);
			pm->set_emission_ring_inner_radius(MAX(0.0, radius - tube));
			pm->set_emission_ring_height(0.0);
			reach_extra = (radius + tube) * scale_max;
			warn("donut shape was converted to a flat ring.");
		} break;
		default:
			warn("emission shape type " + itos(type) + " (mesh, sprite or renderer based) is not supported; a point was used.");
			break;
	}
	pm->set_emission_shape((ParticleProcessMaterial::EmissionShape)shape);

	pm->set_emission_shape_offset(Vector3(pos.x, pos.y, -pos.z));
	pm->set_emission_shape_scale(Vector3(Math::abs(scale.x), Math::abs(scale.y), Math::abs(scale.z)));
	r_shape_transform = Transform3D(Basis(unity_euler_to_godot(rot)), Vector3());

	const double randomize_dir = UnityYAML::to_float(p_shape.get("randomDirectionAmount", 0.0));
	const double spherize_dir = UnityYAML::to_float(p_shape.get("sphericalDirectionAmount", 0.0));
	const double randomize_pos = UnityYAML::to_float(p_shape.get("randomPositionAmount", 0.0));
	if (randomize_dir > 0.0) {
		set_pm("emission_randomize_direction", randomize_dir);
	}
	if (spherize_dir > 0.0) {
		set_pm("emission_spherize_direction", spherize_dir);
	}
	if (randomize_pos > 0.0) {
		set_pm("emission_randomize_position", randomize_pos);
	}
	if (UnityYAML::to_int(p_shape.get("alignToDirection", 0)) != 0) {
		warn("shape option 'align to direction' is not converted.");
	}
}

void Builder::apply_emission(Object *p_node, Dictionary p_emission, bool p_has_timeline) {
	double rate = 10.0;
	double rate_distance = 0.0;
	Array bursts;
	const bool on = p_emission.is_empty() || is_enabled(p_emission);
	if (!p_emission.is_empty()) {
		if (!on) {
			rate = 0.0;
		} else {
			const MinMax r = read_min_max(p_emission.get("rateOverTime", Variant()), 10.0);
			double lo = 0.0;
			double hi = 0.0;
			if (!min_max_range(r, lo, hi)) {
				warn("rate over time is a curve; its average is used.");
				double sum = 0.0;
				for (int i = 0; i <= CURVE_SAMPLES; i++) {
					sum += min_max_at(r, double(i) / CURVE_SAMPLES);
				}
				rate = sum / (CURVE_SAMPLES + 1);
			} else {
				rate = 0.5 * (lo + hi);
			}
			rate_distance = min_max_at(read_min_max(p_emission.get("rateOverDistance", Variant()), 0.0), 0.0);
			Variant list = p_emission.get("m_Bursts", Array());
			if (list.get_type() == Variant::ARRAY) {
				bursts = list;
			}
		}
	}

	const bool looping = UnityYAML::to_int(sys.get("looping", 1), 1) != 0;
	const bool prewarm = UnityYAML::to_int(sys.get("prewarm", 0)) != 0;
	const bool play_on_awake = UnityYAML::to_int(sys.get("playOnAwake", 1), 1) != 0;
	const double duration = UnityYAML::to_float(sys.get("lengthInSec", 5.0), 5.0);
	const MinMax delay = read_min_max(sys.get("startDelay", Variant()), 0.0);
	double dlo = 0.0;
	double dhi = 0.0;
	min_max_range(delay, dlo, dhi);
	if (dhi > dlo) {
		warn("random start delay: the longest delay is used.");
	}
	GPUParticles3D *gp = Object::cast_to<GPUParticles3D>(p_node);

	int max_particles = (int)UnityYAML::to_int(as_dict(sys.get("InitialModule", Variant())).get("maxNumParticles", 1000), 1000);
	max_particles = MAX(max_particles, 1);

	if (p_has_timeline) {
		p_node->set("duration", duration);
		p_node->set("looping", looping);
		p_node->set("prewarm", prewarm);
		p_node->set("start_delay", dhi);
		p_node->set("play_on_awake", play_on_awake);
		p_node->set("max_particles", max_particles);
		p_node->set("rate_over_time", rate);
		p_node->set("rate_over_distance", rate_distance);
		Array typed;
		typed.set_typed(Variant::OBJECT, "ParticleBurst", Variant());
		for (const Variant &item : bursts) {
			Dictionary b = as_dict(item);
			if (b.is_empty()) {
				continue;
			}
			Ref<Resource> burst = Ref<Resource>(Object::cast_to<Resource>(ClassDB::instantiate("ParticleBurst")));
			if (burst.is_null()) {
				continue;
			}
			const MinMax count = read_min_max(b.get("countCurve", Variant()), 30.0);
			double clo = 0.0;
			double chi = 0.0;
			min_max_range(count, clo, chi);
			burst->set("time", UnityYAML::to_float(b.get("time", 0.0)));
			burst->set("count_min", (int)Math::round(clo));
			burst->set("count_max", (int)Math::round(chi));
			burst->set("cycles", (int)UnityYAML::to_int(b.get("cycleCount", 1), 1));
			burst->set("interval", UnityYAML::to_float(b.get("repeatInterval", 0.01), 0.01));
			burst->set("probability", UnityYAML::to_float(b.get("probability", 1.0), 1.0));
			typed.push_back(burst);
		}
		p_node->set("bursts", typed);
		return;
	}

	// Plain GPUParticles3D: the engine emits evenly; timeline features are lost.
	int amount = (int)Math::ceil(rate * lifetime_max);
	if (amount <= 0 && !bursts.is_empty()) {
		for (const Variant &item : bursts) {
			amount += (int)min_max_at(read_min_max(as_dict(item).get("countCurve", Variant()), 30.0), 0.0);
		}
	}
	gp->set_amount(CLAMP(amount, 1, max_particles));
	gp->set_one_shot(!looping);
	gp->set_pre_process_time(prewarm ? lifetime_max : 0.0);
	gp->set_emitting(play_on_awake);
	if (!bursts.is_empty()) {
		warn("bursts need the particle_system module; they were emitted as an even rate instead.");
	}
	if (rate_distance > 0.0) {
		warn("rate over distance needs the particle_system module and was ignored.");
	}
	if (dhi > 0.0) {
		warn("start delay needs the particle_system module and was ignored.");
	}
}

void Builder::apply_modules() {
	double constant = 0.0;

	if (module_on("SizeModule", nullptr)) {
		Dictionary m = module("SizeModule");
		if (UnityYAML::to_int(m.get("separateAxes", 0)) != 0) {
			warn("size over lifetime with separate axes: only the X curve is used.");
		}
		Ref<CurveTexture> t = curve_tex(read_min_max(m.get("curve", Variant()), 1.0), 1.0, &constant);
		if (t.is_valid()) {
			pm->set_param_texture(ParticleProcessMaterial::PARAM_SCALE, t);
		} else if (!Math::is_equal_approx(constant, 1.0)) {
			pm->set_param_min(ParticleProcessMaterial::PARAM_SCALE, pm->get_param_min(ParticleProcessMaterial::PARAM_SCALE) * constant);
			pm->set_param_max(ParticleProcessMaterial::PARAM_SCALE, pm->get_param_max(ParticleProcessMaterial::PARAM_SCALE) * constant);
		}
	}

	if (module_on("RotationModule", nullptr)) {
		Dictionary m = module("RotationModule");
		if (UnityYAML::to_int(m.get("separateAxes", 0)) != 0) {
			warn("rotation over lifetime with separate axes: only the Z rotation is used.");
		}
		const MinMax mm = read_min_max(m.get(UnityYAML::to_int(m.get("separateAxes", 0)) != 0 ? "z" : "curve", Variant()), 0.0);
		// Radians per second to degrees per second.
		Ref<CurveTexture> t = curve_tex(mm, 180.0 / Math::PI, &constant);
		if (t.is_valid()) {
			pm->set_param_min(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, 1.0);
			pm->set_param_max(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, 1.0);
			pm->set_param_texture(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, t);
		} else {
			pm->set_param_min(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, constant);
			pm->set_param_max(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, constant);
		}
	}

	if (module_on("ColorModule", nullptr)) {
		Dictionary m = module("ColorModule");
		Dictionary g = as_dict(m.get("gradient", Variant()));
		const int state = (int)UnityYAML::to_int(g.get("minMaxState", 1), 1);
		if (state == 0 || state == 2) {
			// A single color or a random color between two: a constant tint.
			Color c = UnityYAML::to_color(g.get("maxColor", Variant()));
			if (state == 2) {
				c = c.lerp(UnityYAML::to_color(g.get("minColor", Variant())), 0.5);
				warn("color over lifetime between two colors: the average color is used.");
			}
			Ref<Gradient> grad;
			grad.instantiate();
			PackedFloat32Array offsets;
			offsets.push_back(0.0);
			offsets.push_back(1.0);
			PackedColorArray colors;
			colors.push_back(c);
			colors.push_back(c);
			grad->set_offsets(offsets);
			grad->set_colors(colors);
			pm->set_color_ramp(gradient_texture(grad));
		} else {
			if (state == 3) {
				warn("color over lifetime between two gradients: only the first gradient is used.");
			}
			pm->set_color_ramp(gradient_texture(read_gradient(g.get("maxGradient", Variant()))));
		}
	}

	if (module_on("VelocityModule", nullptr)) {
		Dictionary m = module("VelocityModule");
		const MinMax vx = read_min_max(m.get("x", Variant()), 0.0);
		const MinMax vy = read_min_max(m.get("y", Variant()), 0.0);
		const MinMax vz = read_min_max(m.get("z", Variant()), 0.0);
		Ref<CurveTexture> cx = curve_tex(vx);
		Ref<CurveTexture> cy = curve_tex(vy);
		Ref<CurveTexture> cz = curve_tex(vz, -1.0); // Z is mirrored.
		const bool any = cx.is_valid() || cy.is_valid() || cz.is_valid() || vx.scalar != 0.0 || vy.scalar != 0.0 || vz.scalar != 0.0 || vx.state != 0 || vy.state != 0 || vz.state != 0;
		if (any && ClassDB::class_exists("CurveXYZTexture")) {
			Ref<CurveXYZTexture> xyz;
			xyz.instantiate();
			auto make_curve = [](const MinMax &p_m, double p_mul) {
				Ref<Curve> c;
				c.instantiate();
				double lo = Math::INF;
				double hi = -Math::INF;
				Vector<double> v;
				for (int i = 0; i <= CURVE_SAMPLES; i++) {
					const double x = min_max_at(p_m, double(i) / CURVE_SAMPLES) * p_mul;
					v.push_back(x);
					lo = MIN(lo, x);
					hi = MAX(hi, x);
				}
				c->set_min_value(MIN(0.0, lo));
				c->set_max_value(MAX(1.0, hi));
				for (int i = 0; i < v.size(); i++) {
					c->add_point(Vector2(double(i) / CURVE_SAMPLES, v[i]), 0, 0, Curve::TANGENT_LINEAR, Curve::TANGENT_LINEAR);
				}
				return c;
			};
			xyz->set_curve_x(make_curve(vx, 1.0));
			xyz->set_curve_y(make_curve(vy, 1.0));
			xyz->set_curve_z(make_curve(vz, -1.0));
			pm->set_param_min(ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY, 1.0);
			pm->set_param_max(ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY, 1.0);
			pm->set_param_texture(ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY, xyz);
		}
		const MinMax speed_mod = read_min_max(m.get("speedModifier", Variant()), 1.0);
		Ref<CurveTexture> st = curve_tex(speed_mod, 1.0, &constant);
		if (st.is_valid()) {
			Ref<CurveTexture> tex = st;
			set_pm("speed_modifier_curve", tex);
		} else if (!Math::is_equal_approx(constant, 1.0)) {
			warn("speed modifier of the velocity module is a constant (" + String::num(constant) + "); applied to the start speed.");
			pm->set_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, pm->get_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY) * constant);
			pm->set_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, pm->get_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY) * constant);
		}
		if (m.has("orbitalX") && (UnityYAML::to_float(as_dict(m.get("orbitalX", Variant())).get("scalar", 0.0)) != 0.0 || UnityYAML::to_float(as_dict(m.get("orbitalY", Variant())).get("scalar", 0.0)) != 0.0 || UnityYAML::to_float(as_dict(m.get("orbitalZ", Variant())).get("scalar", 0.0)) != 0.0)) {
			warn("orbital velocity over lifetime was not converted.");
		}
		if (UnityYAML::to_float(as_dict(m.get("radial", Variant())).get("scalar", 0.0)) != 0.0) {
			warn("radial velocity over lifetime was not converted.");
		}
		reach_extra += 0.5 * (Math::abs(vx.scalar) + Math::abs(vy.scalar) + Math::abs(vz.scalar)) * lifetime_max;
	}

	if (module_on("ForceModule", nullptr)) {
		Dictionary m = module("ForceModule");
		if (ClassDB::class_exists("CurveXYZTexture") && ClassDB::has_property("ParticleProcessMaterial", "force_curve")) {
			Ref<CurveXYZTexture> xyz;
			xyz.instantiate();
			double mul[3] = { 1.0, 1.0, -1.0 };
			const char *axes[3] = { "x", "y", "z" };
			for (int a = 0; a < 3; a++) {
				const MinMax mm = read_min_max(m.get(axes[a], Variant()), 0.0);
				Ref<Curve> c;
				c.instantiate();
				Vector<double> v;
				double lo = Math::INF;
				double hi = -Math::INF;
				for (int i = 0; i <= CURVE_SAMPLES; i++) {
					const double x = min_max_at(mm, double(i) / CURVE_SAMPLES) * mul[a];
					v.push_back(x);
					lo = MIN(lo, x);
					hi = MAX(hi, x);
				}
				c->set_min_value(MIN(0.0, lo));
				c->set_max_value(MAX(1.0, hi));
				for (int i = 0; i < v.size(); i++) {
					c->add_point(Vector2(double(i) / CURVE_SAMPLES, v[i]), 0, 0, Curve::TANGENT_LINEAR, Curve::TANGENT_LINEAR);
				}
				if (a == 0) {
					xyz->set_curve_x(c);
				} else if (a == 1) {
					xyz->set_curve_y(c);
				} else {
					xyz->set_curve_z(c);
				}
			}
			set_pm("force_curve", xyz);
		} else {
			missing_properties.insert("force_curve");
		}
	}

	if (module_on("NoiseModule", nullptr)) {
		Dictionary m = module("NoiseModule");
		set_pm("noise_enabled", true);
		set_pm("noise_strength", min_max_at(read_min_max(m.get("strength", Variant()), 1.0), 0.0));
		set_pm("noise_frequency", UnityYAML::to_float(m.get("frequency", 0.5), 0.5));
		set_pm("noise_scroll_speed", min_max_at(read_min_max(m.get("scrollSpeed", Variant()), 0.0), 0.0));
		set_pm("noise_octaves", CLAMP((int)UnityYAML::to_int(m.get("octaves", 1), 1), 1, 4));
		set_pm("noise_damping", UnityYAML::to_int(m.get("damping", 1), 1) != 0);
		if (UnityYAML::to_int(m.get("separateAxes", 0)) != 0) {
			warn("noise with separate axes: the X strength is used for all axes.");
		}
		warn("noise looks different from Unity (Unity's noise function is not public); strength and frequency were copied.");
	}

	if (module_on("RotationBySpeedModule", nullptr)) {
		Dictionary m = module("RotationBySpeedModule");
		Vector2 range = UnityYAML::to_vector2(m.get("range", Variant()), Vector2(0, 1));
		Ref<CurveTexture> t = curve_tex(read_min_max(m.get("curve", Variant()), 0.0), 180.0 / Math::PI, &constant);
		if (t.is_valid()) {
			set_pm("rotation_by_speed_curve", t);
			set_pm("rotation_by_speed_range", range);
		}
	}

	if (module_on("ColorBySpeedModule", nullptr)) {
		Dictionary m = module("ColorBySpeedModule");
		Vector2 range = UnityYAML::to_vector2(m.get("range", Variant()), Vector2(0, 1));
		Dictionary g = as_dict(m.get("gradient", Variant()));
		set_pm("color_by_speed_ramp", gradient_texture(read_gradient(g.get("maxGradient", Variant()))));
		set_pm("color_by_speed_range", range);
	}

	if (module_on("SizeBySpeedModule", nullptr)) {
		warn("size by speed was not converted.");
	}

	// Modules that are on but have no counterpart yet.
	const char *unsupported[][2] = {
		{ "InheritVelocityModule", "Inherit Velocity" },
		{ "LifetimeByEmitterSpeedModule", "Lifetime by Emitter Speed" },
		{ "ExternalForcesModule", "External Forces" },
		{ "ClampVelocityModule", "Limit Velocity over Lifetime" },
		{ "CollisionModule", "Collision" },
		{ "TriggerModule", "Triggers" },
		{ "SubModule", "Sub Emitters" },
		{ "LightsModule", "Lights" },
		{ "CustomDataModule", "Custom Data" },
	};
	if (module_on("TrailModule", nullptr)) {
		apply_trails(module("TrailModule"));
	}
	for (const auto &u : unsupported) {
		if (is_enabled(module(u[0]))) {
			warn(String("module '") + u[1] + "' is on in Unity but was not converted.");
		}
	}
}

// Unity's trails (one ribbon behind each particle) are the GPU particle trails of Godot: the draw pass becomes a ribbon mesh.
void Builder::apply_trails(Dictionary p_trail) {
	if (UnityYAML::to_int(p_trail.get("mode", 0)) != 0) {
		warn("trails in ribbon mode (one ribbon through all particles) have no counterpart; per-particle trails are used.");
	}
	const MinMax life = read_min_max(p_trail.get("lifetime", Variant()), 1.0);
	double lo = 1.0;
	double hi = 1.0;
	min_max_range(life, lo, hi);
	trail_lifetime = CLAMP(0.5 * (lo + hi) * lifetime_max, 0.01, 60.0);
	trail_width = read_min_max(p_trail.get("widthOverTrail", Variant()), 1.0);
	trail_width_from_size = UnityYAML::to_int(p_trail.get("sizeAffectsWidth", 1), 1) != 0;
	trails = true;
	if (UnityYAML::to_float(p_trail.get("ratio", 1.0), 1.0) < 0.999) {
		warn("trails: the ratio (share of particles with a trail) was not converted, every particle has one.");
	}
	if (UnityYAML::to_int(p_trail.get("dieWithParticles", 1), 1) == 0) {
		warn("trails: they always end with their particle here (Unity can keep them).");
	}
	if (!trail_width_from_size) {
		warn("trails: 'size affects width' is off in Unity, here the width follows the particle size.");
	}
	if (UnityYAML::to_int(p_trail.get("sizeAffectsLifetime", 0)) != 0) {
		warn("trails: 'size affects lifetime' was not converted.");
	}
	warn("trails replace the drawn particle (Unity draws both) and use the particle material instead of the trail material; the minimum vertex distance, texture mode, color over trail and color over lifetime of the trail were not converted.");
}

Ref<Material> Builder::make_draw_material(int p_render_mode, int p_tiles_x, int p_tiles_y) {
	Ref<StandardMaterial3D> m;
	if (in.material.is_valid() && Object::cast_to<StandardMaterial3D>(in.material.ptr())) {
		m = in.material->duplicate();
	} else {
		m.instantiate();
		warn("no material was found; a white, unlit material is used.");
	}
	m->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	m->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	m->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	m->set_flag(BaseMaterial3D::FLAG_BILLBOARD_KEEP_SCALE, true);
	m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);

	// Blend mode: Standard particle shaders write "_Mode" (4 additive, 5 subtractive, 6 modulate), the legacy ones "_DstBlend".
	if (!in.material_path.is_empty()) {
		Vector<UnityYAML::Document> docs;
		if (UnityYAML::parse_file(in.material_path, docs) == OK) {
			for (const UnityYAML::Document &d : docs) {
				if (d.class_id != 21) {
					continue;
				}
				Dictionary floats;
				Dictionary saved = as_dict(d.data.get("m_SavedProperties", Variant()));
				Variant list = saved.get("m_Floats", Array());
				if (list.get_type() == Variant::ARRAY) {
					for (const Variant &item : Array(list)) {
						Dictionary id = as_dict(item);
						for (const Variant &k : id.get_key_list()) {
							floats[k] = id[k];
						}
					}
				}
				if (floats.has("_Surface")) {
					// URP particle shaders: _Surface 0 opaque, 1 transparent; _Blend (transparent only) 0 alpha, 1 premultiply, 2 additive, 3 multiply.
					// A stale _Mode left over from another shader must not turn a transparent particle opaque.
					if (UnityYAML::to_int(floats["_Surface"]) == 0) {
						m->set_transparency(BaseMaterial3D::TRANSPARENCY_DISABLED);
					} else {
						const int blend = (int)UnityYAML::to_int(floats.get("_Blend", 0));
						if (blend == 2) {
							m->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD);
						} else if (blend == 3) {
							m->set_blend_mode(BaseMaterial3D::BLEND_MODE_MUL);
						}
					}
				} else if (floats.has("_Mode")) {
					const int mode = (int)UnityYAML::to_int(floats["_Mode"]);
					if (mode == 0 || mode == 1) {
						m->set_transparency(mode == 1 ? BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR : BaseMaterial3D::TRANSPARENCY_DISABLED);
					} else if (mode == 4) {
						m->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD);
					} else if (mode == 5) {
						m->set_blend_mode(BaseMaterial3D::BLEND_MODE_SUB);
					} else if (mode == 6) {
						m->set_blend_mode(BaseMaterial3D::BLEND_MODE_MUL);
					}
				} else if (floats.has("_DstBlend") && UnityYAML::to_int(floats["_DstBlend"]) == 1) {
					m->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD);
				}
				break;
			}
		}
	}

	switch (p_render_mode) {
		case 0: // Billboard.
		case 3: // Vertical billboard.
			m->set_billboard_mode(BaseMaterial3D::BILLBOARD_PARTICLES);
			if (p_render_mode == 3) {
				warn("vertical billboard was converted to a normal billboard.");
			}
			break;
		default:
			m->set_billboard_mode(BaseMaterial3D::BILLBOARD_DISABLED);
			break;
	}
	if (p_tiles_x > 1 || p_tiles_y > 1) {
		m->set_particles_anim_h_frames(p_tiles_x);
		m->set_particles_anim_v_frames(p_tiles_y);
		m->set_particles_anim_loop(false);
	}
	return m;
}

} // namespace

Node3D *UnityParticleConverter::convert(const Inputs &p_inputs, HashSet<String> *r_warnings) {
	if (!p_inputs.system) {
		return nullptr;
	}
	Builder b(p_inputs, r_warnings);
	b.sys = p_inputs.system->data;
	b.pm.instantiate();

	const bool timeline = ClassDB::class_exists("ParticleSystem3D");
	GPUParticles3D *node = Object::cast_to<GPUParticles3D>(ClassDB::instantiate(timeline ? StringName("ParticleSystem3D") : StringName("GPUParticles3D")));
	ERR_FAIL_NULL_V(node, nullptr);

	b.apply_initial(b.module("InitialModule"));

	Transform3D shape_transform;
	b.apply_shape(b.module("ShapeModule"), shape_transform);

	b.apply_modules();

	// Renderer.
	int render_mode = 0;
	int tiles_x = 1;
	int tiles_y = 1;
	Dictionary uv = b.module("UVModule");
	if (is_enabled(uv)) {
		tiles_x = MAX(1, (int)UnityYAML::to_int(uv.get("tilesX", 1), 1));
		tiles_y = MAX(1, (int)UnityYAML::to_int(uv.get("tilesY", 1), 1));
		const int animation_type = (int)UnityYAML::to_int(uv.get("animationType", 0));
		const bool random_row = UnityYAML::to_int(uv.get("rowMode", 0)) == 1 || UnityYAML::to_int(uv.get("randomRow", 0)) != 0;
		const double cycles = UnityYAML::to_float(uv.get("cycles", 1), 1.0);
		const MinMax frame = read_min_max(uv.get("frameOverTime", Variant()), 0.0);
		const double f0 = min_max_at(frame, 0.0);
		const double f1 = min_max_at(frame, 1.0);
		if (animation_type == 1) {
			b.set_pm("anim_row_mode", random_row ? 2 : 1);
			b.set_pm("anim_rows", tiles_y);
			b.set_pm("anim_row", (int)UnityYAML::to_int(uv.get("rowIndex", 0)));
		}
		if (f1 - f0 > 0.01) {
			b.pm->set_param_min(ParticleProcessMaterial::PARAM_ANIM_SPEED, cycles);
			b.pm->set_param_max(ParticleProcessMaterial::PARAM_ANIM_SPEED, cycles);
		} else {
			// A fixed frame.
			b.pm->set_param_min(ParticleProcessMaterial::PARAM_ANIM_SPEED, 0.0);
			b.pm->set_param_max(ParticleProcessMaterial::PARAM_ANIM_SPEED, 0.0);
			b.pm->set_param_min(ParticleProcessMaterial::PARAM_ANIM_OFFSET, f0);
			b.pm->set_param_max(ParticleProcessMaterial::PARAM_ANIM_OFFSET, f0);
		}
		if (UnityYAML::to_int(uv.get("mode", 0)) != 0) {
			b.warn("texture sheet in sprite mode was not converted.");
		}
	}

	Ref<Mesh> pass_mesh;
	if (p_inputs.renderer) {
		const Dictionary &r = p_inputs.renderer->data;
		render_mode = (int)UnityYAML::to_int(r.get("m_RenderMode", 0));
		if (UnityYAML::to_int(r.get("m_Enabled", 1), 1) == 0) {
			node->set_visible(false);
		}
		if (UnityYAML::to_int(r.get("m_SortMode", 0)) != 0) {
			b.warn("sort mode of the renderer was not converted.");
		}
		if (render_mode == 1) {
			b.set_pm("particle_flag_stretch_to_velocity", true);
			b.set_pm("stretch_length_scale", UnityYAML::to_float(r.get("m_LengthScale", 2.0), 2.0));
			b.set_pm("stretch_speed_scale", UnityYAML::to_float(r.get("m_VelocityScale", 0.0), 0.0));
			node->set_transform_align(GPUParticles3D::TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY);
		}
	}
	if (render_mode == 4 && p_inputs.mesh.is_valid()) {
		pass_mesh = p_inputs.mesh;
	} else {
		if (render_mode == 4) {
			b.warn("mesh renderer mode without a usable mesh: quads are used.");
		}
		Ref<QuadMesh> quad;
		quad.instantiate();
		quad->set_size(Vector2(1, 1));
		if (render_mode == 2) {
			quad->set_orientation(PlaneMesh::FACE_Y);
		}
		pass_mesh = quad;
	}
	if (b.trails) {
		if (render_mode == 4) {
			b.warn("trails: the mesh of the mesh renderer is replaced by the trail ribbon.");
		}
		double w_lo = 1.0;
		double w_hi = 1.0;
		min_max_range(b.trail_width, w_lo, w_hi);
		const double width = MAX(w_hi, 0.001);
		Ref<RibbonTrailMesh> ribbon;
		ribbon.instantiate();
		ribbon->set_shape(RibbonTrailMesh::SHAPE_FLAT);
		ribbon->set_size(width);
		ribbon->set_sections(8);
		ribbon->set_section_length(0.15);
		ribbon->set_section_segments(2);
		// A width that changes along the trail becomes the curve of the mesh, scaled to 0..1 of the widest point.
		Ref<CurveTexture> taper = b.curve_tex(b.trail_width, 1.0 / width);
		if (taper.is_valid()) {
			ribbon->set_curve(taper->get_curve());
		}
		pass_mesh = ribbon;
		node->set_trail_enabled(true);
		node->set_trail_lifetime(b.trail_lifetime);
		node->set_transform_align(GPUParticles3D::TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY);
	}
	node->set_draw_pass_mesh(0, pass_mesh);
	Ref<Material> draw_material = b.make_draw_material(render_mode, tiles_x, tiles_y);
	if (b.trails) {
		Ref<BaseMaterial3D> bm = draw_material;
		if (bm.is_valid()) {
			bm->set_billboard_mode(BaseMaterial3D::BILLBOARD_DISABLED);
			bm->set_flag(BaseMaterial3D::FLAG_PARTICLE_TRAILS_MODE, true);
		}
	}
	if (render_mode == 4) {
		// A mesh is drawn as is, not as a billboard.
		Ref<BaseMaterial3D> bm = draw_material;
		if (bm.is_valid()) {
			bm->set_billboard_mode(BaseMaterial3D::BILLBOARD_DISABLED);
		}
	}
	node->set_material_override(draw_material);

	b.apply_emission(node, b.module("EmissionModule"), timeline);

	// Simulation space: 0 world, 1 local ("move with transform"), 2 custom.
	const int space = (int)UnityYAML::to_int(b.sys.get("moveWithTransform", 1), 1);
	node->set_use_local_coordinates(space != 0);
	if (space == 2) {
		b.warn("simulation space 'custom' was converted to local space.");
	}
	if (space != 0 && b.gravity_scale != 0.0) {
		// Unity's gravity always points down in the world; the engine applies it in the space of the emitter.
		// apply_world_gravity() turns it once the node has its final place in the tree.
		node->set_meta(WORLD_GRAVITY_META, Vector3(0, -9.81 * b.gravity_scale, 0));
	}
	const double sim_speed = UnityYAML::to_float(b.sys.get("simulationSpeed", 1.0), 1.0);
	node->set_speed_scale(sim_speed);

	node->set_lifetime(b.lifetime_max);
	node->set_process_material(b.pm);

	// A box that contains the particles, so that they are not culled too early (the default is only 8 m wide).
	const double fall = 0.5 * 9.81 * b.gravity_scale * b.lifetime_max * b.lifetime_max;
	const double reach = MAX(1.0, b.speed_max * b.lifetime_max + fall + b.reach_extra + b.size_max) * 1.25;
	node->set_visibility_aabb(AABB(Vector3(-reach, -reach, -reach), Vector3(reach, reach, reach) * 2.0));

	if (r_warnings) {
		if (!b.missing_properties.is_empty()) {
			Vector<String> names;
			for (const String &n : b.missing_properties) {
				names.push_back(n);
			}
			names.sort();
			r_warnings->insert("ParticleSystem on '" + p_inputs.name + "': this engine build lacks the particle material properties (" + String(", ").join(names) + "); those modules were left out.");
		}
	}

	node->set_name("ParticleSystem");
	if (!shape_transform.basis.is_equal_approx(Basis())) {
		Node3D *holder = memnew(Node3D);
		node->set_transform(shape_transform);
		holder->add_child(node, true);
		return holder;
	}
	return node;
}

void UnityParticleConverter::apply_world_gravity(Node3D *p_node, const Transform3D &p_parent_global) {
	if (!p_node) {
		return;
	}
	const Transform3D global = p_parent_global * p_node->get_transform();
	GPUParticles3D *gp = Object::cast_to<GPUParticles3D>(p_node);
	if (gp && gp->has_meta(WORLD_GRAVITY_META)) {
		const Vector3 world_gravity = gp->get_meta(WORLD_GRAVITY_META);
		gp->remove_meta(WORLD_GRAVITY_META);
		Ref<ParticleProcessMaterial> pm = gp->get_process_material();
		if (pm.is_valid()) {
			pm->set_gravity(global.basis.inverse().xform(world_gravity));
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		apply_world_gravity(Object::cast_to<Node3D>(p_node->get_child(i)), global);
	}
}
