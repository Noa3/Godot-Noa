/**************************************************************************/
/*  unity_physics_converter.cpp                                           */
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

#include "unity_physics_converter.h"

#include "unity_import_report.h"
#include "unity_project.h"
#include "unity_yaml.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/math/geometry_2d.h"
#include "core/object/script_language.h"
#include "scene/2d/physics/area_2d.h"
#include "scene/2d/physics/collision_polygon_2d.h"
#include "scene/2d/physics/collision_shape_2d.h"
#include "scene/2d/physics/joints/damped_spring_joint_2d.h"
#include "scene/2d/physics/joints/groove_joint_2d.h"
#include "scene/2d/physics/joints/pin_joint_2d.h"
#include "scene/2d/physics/physics_body_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#include "scene/2d/physics/static_body_2d.h"
#include "scene/3d/physics/area_3d.h"
#include "scene/3d/physics/character_body_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/joints/hinge_joint_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/resources/2d/capsule_shape_2d.h"
#include "scene/resources/2d/circle_shape_2d.h"
#include "scene/resources/2d/concave_polygon_shape_2d.h"
#include "scene/resources/2d/rectangle_shape_2d.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "scene/resources/3d/capsule_shape_3d.h"
#include "scene/resources/3d/concave_polygon_shape_3d.h"
#include "scene/resources/3d/convex_polygon_shape_3d.h"
#include "scene/resources/3d/sphere_shape_3d.h"

namespace {

// Unity default material values (used when a collider has no material assigned).
const real_t DEFAULT_FRICTION_3D = 0.6;
const real_t DEFAULT_FRICTION_2D = 0.4;

Vector3 to_godot_position(const Vector3 &p) {
	return Vector3(p.x, p.y, -p.z);
}

// Reads the first of two possible field names (Unity renamed several fields between versions).
Variant field(const Dictionary &p_data, const char *p_name, const char *p_alt = nullptr) {
	if (p_data.has(p_name)) {
		return p_data[p_name];
	}
	if (p_alt && p_data.has(p_alt)) {
		return p_data[p_alt];
	}
	return Variant();
}

double field_float(const Dictionary &p_data, const char *p_name, const char *p_alt, double p_default) {
	return UnityYAML::to_float(field(p_data, p_name, p_alt), p_default);
}

int64_t field_int(const Dictionary &p_data, const char *p_name, int64_t p_default) {
	return p_data.has(p_name) ? UnityYAML::to_int(p_data[p_name], p_default) : p_default;
}

bool is_infinite_value(const Variant &p_value) {
	if (p_value.get_type() == Variant::STRING) {
		return String(p_value).to_lower().contains("inf");
	}
	if (p_value.get_type() == Variant::FLOAT) {
		return Math::is_inf((double)p_value);
	}
	return false;
}

} // namespace

bool UnityPhysicsConverter::is_handled_3d_class(int p_class_id) {
	switch (p_class_id) {
		case CLASS_RIGIDBODY:
		case CLASS_HINGE_JOINT:
		case CLASS_MESH_COLLIDER:
		case CLASS_BOX_COLLIDER:
		case CLASS_SPHERE_COLLIDER:
		case CLASS_CAPSULE_COLLIDER:
		case CLASS_CHARACTER_CONTROLLER:
		case CLASS_WHEEL_COLLIDER:
			return true;
		default:
			return false;
	}
}

bool UnityPhysicsConverter::is_handled_2d_class(int p_class_id) {
	switch (p_class_id) {
		case CLASS_RIGIDBODY_2D:
		case CLASS_CIRCLE_COLLIDER_2D:
		case CLASS_POLYGON_COLLIDER_2D:
		case CLASS_BOX_COLLIDER_2D:
		case CLASS_COMPOSITE_COLLIDER_2D:
		case CLASS_EDGE_COLLIDER_2D:
		case CLASS_CAPSULE_COLLIDER_2D:
			return true;
		default:
			return false;
	}
}

Ref<PhysicsMaterial> UnityPhysicsConverter::_material(const Variant &p_ref, bool p_2d) {
	Ref<PhysicsMaterial> &default_material = p_2d ? default_material_2d : default_material_3d;
	if (default_material.is_null()) {
		default_material.instantiate();
		default_material->set_friction(p_2d ? DEFAULT_FRICTION_2D : DEFAULT_FRICTION_3D);
		default_material->set_bounce(0.0);
	}
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return default_material;
	}
	Dictionary ref = p_ref;
	const String guid = ref.get("guid", "");
	if (guid.is_empty()) {
		return default_material;
	}
	const String path = UnityProject::get_path(guid);
	if (path.is_empty()) {
		_warn("Physics material with GUID " + guid + " was not found in the project; Unity's default values were used.");
		return default_material;
	}
	if (const Ref<PhysicsMaterial> *cached = material_cache.getptr(path)) {
		return *cached;
	}
	Vector<UnityYAML::Document> docs;
	Ref<PhysicsMaterial> result = default_material;
	if (UnityYAML::parse_file(path, docs) == OK) {
		for (const UnityYAML::Document &d : docs) {
			if (d.class_id != 62 && d.class_id != 134) {
				continue;
			}
			result.instantiate();
			if (d.class_id == 62) {
				result->set_friction(field_float(d.data, "friction", nullptr, DEFAULT_FRICTION_2D));
			} else {
				// Godot has one friction value; the dynamic one decides how objects slide.
				result->set_friction(field_float(d.data, "dynamicFriction", "m_DynamicFriction", DEFAULT_FRICTION_3D));
			}
			result->set_bounce(field_float(d.data, "bounciness", "m_Bounciness", 0.0));
			break;
		}
	} else {
		_warn("Physics material could not be read: " + path);
	}
	material_cache[path] = result;
	return result;
}

// ---------------------------------------------------------------------------------------------
// 3D
// ---------------------------------------------------------------------------------------------

UnityPhysicsConverter::Result3D UnityPhysicsConverter::convert_3d(const Vector<const UnityYAML::Document *> &p_components, const String &p_name, int p_layer, bool p_compound_child) {
	Result3D result;
	const UnityYAML::Document *rigidbody = nullptr;
	const UnityYAML::Document *character = nullptr;
	Vector<const UnityYAML::Document *> colliders;
	for (const UnityYAML::Document *c : p_components) {
		switch (c->class_id) {
			case CLASS_RIGIDBODY:
				rigidbody = c;
				break;
			case CLASS_CHARACTER_CONTROLLER:
				character = c;
				break;
			case CLASS_BOX_COLLIDER:
			case CLASS_SPHERE_COLLIDER:
			case CLASS_CAPSULE_COLLIDER:
			case CLASS_MESH_COLLIDER:
				colliders.push_back(c);
				break;
			default:
				break;
		}
	}
	if (!rigidbody && !character && colliders.is_empty()) {
		return result;
	}

	struct Entry {
		CollisionShape3D *node = nullptr;
		bool trigger = false;
		Variant material;
	};
	Vector<Entry> entries;

	if (character) {
		// The CharacterController is its own capsule.
		const Dictionary &d = character->data;
		Ref<CapsuleShape3D> s;
		s.instantiate();
		const real_t radius = field_float(d, "m_Radius", nullptr, 0.5);
		s->set_radius(radius);
		s->set_height(MAX((real_t)field_float(d, "m_Height", nullptr, 2.0), radius * 2));
		CollisionShape3D *cs = memnew(CollisionShape3D);
		cs->set_shape(s);
		cs->set_name("CollisionShape3D");
		cs->set_position(to_godot_position(UnityYAML::to_vector3(d.get("m_Center", Variant()))));
		Entry e;
		e.node = cs;
		entries.push_back(e);
		if (!colliders.is_empty()) {
			_warn("'" + p_name + "' has a CharacterController and colliders; only the controller's capsule was converted.");
		}
	} else {
		for (const UnityYAML::Document *c : colliders) {
			const Dictionary &d = c->data;
			Ref<Shape3D> shape;
			Vector3 center = UnityYAML::to_vector3(d.get("m_Center", Variant()));
			Basis shape_basis;
			if (c->class_id == CLASS_BOX_COLLIDER) {
				Ref<BoxShape3D> s;
				s.instantiate();
				s->set_size(UnityYAML::to_vector3(d.get("m_Size", Variant()), Vector3(1, 1, 1)));
				shape = s;
			} else if (c->class_id == CLASS_SPHERE_COLLIDER) {
				Ref<SphereShape3D> s;
				s.instantiate();
				s->set_radius(field_float(d, "m_Radius", nullptr, 0.5));
				shape = s;
			} else if (c->class_id == CLASS_CAPSULE_COLLIDER) {
				Ref<CapsuleShape3D> s;
				s.instantiate();
				s->set_radius(field_float(d, "m_Radius", nullptr, 0.5));
				s->set_height(field_float(d, "m_Height", nullptr, 2.0));
				const int dir = (int)field_int(d, "m_Direction", 1);
				if (dir == 0) {
					shape_basis = Basis(Vector3(0, 0, 1), Math::PI / 2);
				} else if (dir == 2) {
					shape_basis = Basis(Vector3(1, 0, 0), Math::PI / 2);
				}
				shape = s;
			} else if (host) {
				Ref<Mesh> mesh = host->load_mesh(d.get("m_Mesh", Variant()));
				if (mesh.is_valid()) {
					if (field_int(d, "m_Convex", 0) != 0) {
						shape = mesh->create_convex_shape(true, false);
					} else {
						shape = mesh->create_trimesh_shape();
					}
				}
			}
			if (shape.is_null()) {
				continue;
			}
			CollisionShape3D *cs = memnew(CollisionShape3D);
			cs->set_shape(shape);
			cs->set_name("CollisionShape3D");
			cs->set_transform(Transform3D(shape_basis, to_godot_position(center)));
			if (field_int(d, "m_Enabled", 1) == 0) {
				cs->set_disabled(true);
				UnityImportReport::count("component:disabled colliders (kept switched off, a script can enable them)");
			}
			Entry e;
			e.node = cs;
			e.trigger = field_int(d, "m_IsTrigger", 0) != 0;
			e.material = d.get("m_Material", Variant());
			entries.push_back(e);
		}
	}

	int solid_count = 0;
	for (const Entry &e : entries) {
		if (!e.trigger) {
			solid_count++;
		}
	}
	const bool own_body = rigidbody || character;
	const uint32_t layer_bits = layer_bit(p_layer);
	const uint32_t layer_mask = collision_mask(p_layer, false);

	// An object inside a Rigidbody hierarchy: its solid shapes belong to the parent body.
	if (p_compound_child && !own_body) {
		Area3D *area = nullptr;
		for (const Entry &e : entries) {
			if (e.trigger) {
				if (!area) {
					area = memnew(Area3D);
					area->set_collision_layer(layer_bits);
					area->set_collision_mask(layer_mask);
				}
				area->add_child(e.node, true);
			} else {
				result.loose_shapes.push_back(e.node);
			}
		}
		result.loose_layer = layer_bits;
		result.loose_mask = layer_mask;
		result.body = area;
		result.body_suffix = "Trigger";
		return result;
	}

	Node3D *body = nullptr;
	if (character) {
		CharacterBody3D *cb = memnew(CharacterBody3D);
		const Dictionary &d = character->data;
		cb->set_floor_max_angle(Math::deg_to_rad(field_float(d, "m_SlopeLimit", nullptr, 45.0)));
		cb->set_floor_snap_length(field_float(d, "m_StepOffset", nullptr, 0.3));
		cb->set_safe_margin(MAX(0.001, field_float(d, "m_SkinWidth", nullptr, 0.08)));
		cb->set_meta("unity_step_offset", field_float(d, "m_StepOffset", nullptr, 0.3));
		cb->set_collision_layer(layer_bits);
		cb->set_collision_mask(layer_mask);
		body = cb;
		result.body_suffix = "Body";
	} else if (rigidbody) {
		const Dictionary &d = rigidbody->data;
		RigidBody3D *rb = memnew(RigidBody3D);
		rb->set_mass(MAX(0.0001, field_float(d, "m_Mass", nullptr, 1.0)));
		// Unity's drag replaces the project default, it is not added to it.
		rb->set_linear_damp_mode(RigidBody3D::DAMP_MODE_REPLACE);
		rb->set_angular_damp_mode(RigidBody3D::DAMP_MODE_REPLACE);
		rb->set_linear_damp(field_float(d, "m_LinearDamping", "m_Drag", 0.0));
		rb->set_angular_damp(field_float(d, "m_AngularDamping", "m_AngularDrag", 0.05));
		if (field_int(d, "m_UseGravity", 1) == 0) {
			rb->set_gravity_scale(0.0);
		}
		if (field_int(d, "m_IsKinematic", 0) != 0) {
			rb->set_freeze_mode(RigidBody3D::FREEZE_MODE_KINEMATIC);
			rb->set_freeze_enabled(true);
		}
		const int64_t constraints = field_int(d, "m_Constraints", 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_LINEAR_X, (constraints & 2) != 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_LINEAR_Y, (constraints & 4) != 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_LINEAR_Z, (constraints & 8) != 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_ANGULAR_X, (constraints & 16) != 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_ANGULAR_Y, (constraints & 32) != 0);
		rb->set_axis_lock(PS3DE::BODY_AXIS_ANGULAR_Z, (constraints & 64) != 0);
		// Collision detection: 0 discrete, 1 continuous, 2 continuous dynamic, 3 continuous speculative.
		if (field_int(d, "m_CollisionDetection", 0) != 0) {
			rb->set_use_continuous_collision_detection(true);
		}
		// Interpolation: 0 none, 1 interpolate, 2 extrapolate (no counterpart; interpolation is used).
		const int64_t interpolate = field_int(d, "m_Interpolate", 0);
		if (interpolate != 0) {
			rb->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_ON);
			if (interpolate == 2) {
				_warn("Rigidbody on '" + p_name + "': Extrapolate has no counterpart, Interpolate was used.");
			}
		}
		if (field_int(d, "m_ImplicitCom", 1) == 0) {
			rb->set_center_of_mass_mode(RigidBody3D::CENTER_OF_MASS_MODE_CUSTOM);
			rb->set_center_of_mass(to_godot_position(UnityYAML::to_vector3(d.get("m_CenterOfMass", Variant()))));
		}
		rb->set_collision_layer(solid_count > 0 ? layer_bits : 0);
		rb->set_collision_mask(solid_count > 0 ? layer_mask : 0);
		body = rb;
	} else {
		bool all_triggers = true;
		for (const Entry &e : entries) {
			if (!e.trigger) {
				all_triggers = false;
			}
		}
		if (entries.is_empty()) {
			return result;
		}
		if (all_triggers) {
			Area3D *area = memnew(Area3D);
			area->set_collision_layer(layer_bits);
			area->set_collision_mask(layer_mask);
			body = area;
			result.body_suffix = "Trigger";
		} else {
			StaticBody3D *sb = memnew(StaticBody3D);
			sb->set_collision_layer(layer_bits);
			sb->set_collision_mask(layer_mask);
			body = sb;
		}
	}

	// Shapes: solid ones on the body, trigger shapes on an Area3D (Godot decides per body, Unity per collider).
	const bool body_is_area = Object::cast_to<Area3D>(body) != nullptr;
	Area3D *trigger_area = nullptr;
	Variant first_material;
	bool have_material = false;
	bool material_mismatch = false;
	for (const Entry &e : entries) {
		if (e.trigger && !body_is_area) {
			if (!trigger_area) {
				trigger_area = memnew(Area3D);
				trigger_area->set_name("Trigger");
				trigger_area->set_collision_layer(layer_bits);
				trigger_area->set_collision_mask(layer_mask);
			}
			trigger_area->add_child(e.node, true);
		} else {
			body->add_child(e.node, true);
			if (!e.trigger) {
				if (!have_material) {
					first_material = e.material;
					have_material = true;
				} else if (first_material != e.material) {
					material_mismatch = true;
				}
			}
		}
	}
	if (trigger_area) {
		body->add_child(trigger_area, true);
	}
	if (material_mismatch) {
		_warn("Colliders of '" + p_name + "' use different physics materials; Godot has one material per body, the first was used.");
	}
	if (RigidBody3D *rb = Object::cast_to<RigidBody3D>(body)) {
		rb->set_physics_material_override(_material(first_material, false));
	} else if (StaticBody3D *sb = Object::cast_to<StaticBody3D>(body)) {
		sb->set_physics_material_override(_material(first_material, false));
	}
	result.body = body;
	return result;
}

Node3D *UnityPhysicsConverter::convert_hinge_joint(const UnityYAML::Document &p_joint, int64_t &r_connected_body) {
	const Dictionary &d = p_joint.data;
	r_connected_body = 0;
	if (d.has("m_ConnectedBody") && d["m_ConnectedBody"].get_type() == Variant::DICTIONARY) {
		Dictionary ref = d["m_ConnectedBody"];
		r_connected_body = UnityYAML::to_int(ref.get("fileID", 0));
	}

	HingeJoint3D *joint = memnew(HingeJoint3D);
	// The hinge turns around the joint node's local Z axis. Mirroring Unity's Z axis turns the
	// sense of rotation around, so angles and velocities change sign.
	Vector3 axis = UnityYAML::to_vector3(d.get("m_Axis", Variant()), Vector3(1, 0, 0));
	axis = to_godot_position(axis);
	if (axis.length_squared() < CMP_EPSILON) {
		axis = Vector3(1, 0, 0);
	}
	axis.normalize();
	const Quaternion to_axis(Vector3(0, 0, 1), axis);
	joint->set_transform(Transform3D(Basis(to_axis), to_godot_position(UnityYAML::to_vector3(d.get("m_Anchor", Variant())))));
	joint->set_node_a(NodePath(".."));
	joint->set_exclude_nodes_from_collision(field_int(d, "m_EnableCollision", 0) == 0);

	if (field_int(d, "m_UseLimits", 0) != 0) {
		Dictionary limits = d.get("m_Limits", Dictionary());
		const double lo = field_float(limits, "min", nullptr, 0.0);
		const double hi = field_float(limits, "max", nullptr, 0.0);
		joint->set_flag(HingeJoint3D::FLAG_USE_LIMIT, true);
		joint->set_param(HingeJoint3D::PARAM_LIMIT_LOWER, Math::deg_to_rad(-hi));
		joint->set_param(HingeJoint3D::PARAM_LIMIT_UPPER, Math::deg_to_rad(-lo));
	}
	if (field_int(d, "m_UseMotor", 0) != 0) {
		Dictionary motor = d.get("m_Motor", Dictionary());
		joint->set_flag(HingeJoint3D::FLAG_ENABLE_MOTOR, true);
		joint->set_param(HingeJoint3D::PARAM_MOTOR_TARGET_VELOCITY, Math::deg_to_rad(-field_float(motor, "targetVelocity", nullptr, 0.0)));
		// Unity's force is per second, Godot's max impulse per physics step.
		const double ticks = MAX(1, Engine::get_singleton()->get_physics_ticks_per_second());
		joint->set_param(HingeJoint3D::PARAM_MOTOR_MAX_IMPULSE, field_float(motor, "force", nullptr, 0.0) / ticks);
	}
	if (field_int(d, "m_UseSpring", 0) != 0) {
		_warn("HingeJoint spring was not converted (Godot's HingeJoint3D has no spring).");
	}
	if (d.has("m_BreakForce") && !is_infinite_value(d["m_BreakForce"])) {
		_warn("HingeJoint break force/torque was not converted (joints do not break in Godot).");
	}
	return joint;
}

// ---------------------------------------------------------------------------------------------
// WheelCollider
// ---------------------------------------------------------------------------------------------

String UnityPhysicsConverter::wheel_collider_script = "res://addons/vehicle_kit/wheel_collider_3d.gd";
String UnityPhysicsConverter::wheel_friction_script = "res://addons/vehicle_kit/wheel_friction_curve.gd";

namespace {

// One WheelFrictionCurve as a dictionary with the kit's property names (Unity's defaults for missing values).
Dictionary read_friction_curve(const Variant &p_curve, bool p_forward) {
	Dictionary d;
	if (p_curve.get_type() == Variant::DICTIONARY) {
		d = p_curve;
	}
	Dictionary out;
	out["extremum_slip"] = field_float(d, "m_ExtremumSlip", "extremumSlip", p_forward ? 0.4 : 0.2);
	out["extremum_value"] = field_float(d, "m_ExtremumValue", "extremumValue", 1.0);
	out["asymptote_slip"] = field_float(d, "m_AsymptoteSlip", "asymptoteSlip", p_forward ? 0.8 : 0.5);
	out["asymptote_value"] = field_float(d, "m_AsymptoteValue", "asymptoteValue", p_forward ? 0.5 : 0.75);
	out["stiffness"] = field_float(d, "m_Stiffness", "stiffness", 1.0);
	return out;
}

Ref<Resource> make_friction_curve(const Ref<Script> &p_script, const Dictionary &p_values) {
	Ref<Resource> curve;
	curve.instantiate();
	curve->set_script(p_script);
	for (const Variant &key : p_values.keys()) {
		curve->set(key, p_values[key]);
	}
	return curve;
}

} // namespace

Node3D *UnityPhysicsConverter::convert_wheel_collider(const UnityYAML::Document &p_wheel, const String &p_name, bool p_has_body) {
	const Dictionary &d = p_wheel.data;
	Dictionary spring;
	if (d.get("m_SuspensionSpring", Variant()).get_type() == Variant::DICTIONARY) {
		spring = d["m_SuspensionSpring"];
	}

	// Everything the project data holds, in the kit's units and names (Unity's units are the same: metres, kilograms, N/m).
	Dictionary values;
	values["radius"] = field_float(d, "m_Radius", nullptr, 0.5);
	values["mass"] = field_float(d, "m_Mass", nullptr, 20.0);
	values["wheel_damping_rate"] = field_float(d, "m_WheelDampingRate", nullptr, 0.25);
	values["suspension_distance"] = field_float(d, "m_SuspensionDistance", nullptr, 0.3);
	values["suspension_spring"] = field_float(spring, "spring", nullptr, 35000.0);
	values["suspension_damper"] = field_float(spring, "damper", nullptr, 4500.0);
	values["suspension_target_position"] = field_float(spring, "targetPosition", nullptr, 0.5);
	values["forward_friction"] = read_friction_curve(d.get("m_ForwardFriction", Variant()), true);
	values["sideways_friction"] = read_friction_curve(d.get("m_SidewaysFriction", Variant()), false);
	const double force_point = field_float(d, "m_ForceAppPointDistance", nullptr, 0.0);
	const bool enabled = field_int(d, "m_Enabled", 1) != 0;

	Node3D *node = memnew(Node3D);
	node->set_name("WheelCollider3D");
	// The wheel's centre is the top of the suspension travel in the kit as well; Unity's Z axis is mirrored.
	node->set_position(to_godot_position(UnityYAML::to_vector3(d.get("m_Center", Variant()))));
	node->set_meta("unity_wheel_collider", values);

	Ref<Script> wheel_script;
	Ref<Script> friction_script;
	if (ResourceLoader::exists(wheel_collider_script) && ResourceLoader::exists(wheel_friction_script)) {
		wheel_script = ResourceLoader::load(wheel_collider_script, "Script");
		friction_script = ResourceLoader::load(wheel_friction_script, "Script");
	}
	if (wheel_script.is_valid() && friction_script.is_valid()) {
		node->set_script(wheel_script);
		for (const Variant &key : values.keys()) {
			const Variant &v = values[key];
			if (v.get_type() == Variant::DICTIONARY) {
				node->set(key, make_friction_curve(friction_script, v));
			} else {
				node->set(key, v);
			}
		}
		// Unity's wheel raycasts against every layer.
		node->set("collision_mask", (int64_t)0xFFFFFFFF);
	} else {
		_warn("WheelCollider on '" + p_name + "': the Vehicle Kit package (vehicle_kit) is not installed in this project, so the wheel is an empty node. All values are stored in its meta \"unity_wheel_collider\" and nothing is lost; install the package and import the scene again to get a working WheelCollider3D.");
	}
	if (!enabled) {
		node->set_process_mode(Node::PROCESS_MODE_DISABLED);
	}
	if (!p_has_body) {
		_warn("WheelCollider on '" + p_name + "': no Rigidbody was found on this object or above it in this file; a WheelCollider3D needs a RigidBody3D as an ancestor.");
	}
	if (force_point != 0.0) {
		_warn("WheelCollider on '" + p_name + "': Force App Point Distance has no counterpart (the force acts at the wheel's hub).");
	}
	_warn("WheelCollider: motor torque, brake torque and steer angle are set from scripts in Unity and are not part of the project data. Unity C# scripts are not converted, so the wheels do not drive until a script sets motor_torque, brake_torque and steer_angle on the WheelCollider3D (motorTorque, brakeTorque, steerAngle; GetWorldPose is get_world_pose(), GetGroundHit is get_ground_hit()). The wheel's radius and travel are not scaled by the object's scale.");
	return node;
}

// ---------------------------------------------------------------------------------------------
// 2D
// ---------------------------------------------------------------------------------------------

namespace {

struct Conv2D {
	UnityPhysicsConverter::Space2D space;
	Vector2 scale = Vector2(1, 1); // Applied to sizes and offsets (only when baking).

	// Unity units (already scaled) to Godot 2D units.
	Vector2 pos(const Vector2 &p_unity) const {
		return Vector2(p_unity.x, space.flip_y ? -p_unity.y : p_unity.y) * space.pixels_per_unit;
	}
	Vector2 scaled_pos(const Vector2 &p_unity) const {
		return pos(Vector2(p_unity.x * scale.x, p_unity.y * scale.y));
	}
};

Vector<Vector2> read_points(const Variant &p_points) {
	Vector<Vector2> out;
	if (p_points.get_type() != Variant::ARRAY) {
		return out;
	}
	Array arr = p_points;
	for (const Variant &v : arr) {
		out.push_back(UnityYAML::to_vector2(v));
	}
	return out;
}

double polygon_area(const Vector<Vector2> &p_points) {
	double a = 0;
	for (int i = 0; i < p_points.size(); i++) {
		const Vector2 &p = p_points[i];
		const Vector2 &q = p_points[(i + 1) % p_points.size()];
		a += p.x * q.y - q.x * p.y;
	}
	return Math::abs(a) * 0.5;
}

bool is_axis_aligned_rect(const Vector<Vector2> &p_poly, Rect2 &r_rect) {
	if (p_poly.size() != 4) {
		return false;
	}
	Rect2 r(p_poly[0], Size2());
	for (int i = 1; i < 4; i++) {
		r.expand_to(p_poly[i]);
	}
	const real_t eps = 0.01;
	for (int i = 0; i < 4; i++) {
		const bool on_x = Math::abs(p_poly[i].x - r.position.x) < eps || Math::abs(p_poly[i].x - r.get_end().x) < eps;
		const bool on_y = Math::abs(p_poly[i].y - r.position.y) < eps || Math::abs(p_poly[i].y - r.get_end().y) < eps;
		if (!on_x || !on_y) {
			return false;
		}
	}
	r_rect = r;
	return r.size.x > eps && r.size.y > eps;
}

Vector<Vector2> rect_polygon(const Rect2 &p_rect) {
	Vector<Vector2> p;
	p.push_back(p_rect.position);
	p.push_back(Vector2(p_rect.get_end().x, p_rect.position.y));
	p.push_back(p_rect.get_end());
	p.push_back(Vector2(p_rect.position.x, p_rect.get_end().y));
	return p;
}

Vector<Vector2> circle_polygon(const Vector2 &p_center, real_t p_radius, int p_segments = 24) {
	Vector<Vector2> p;
	for (int i = 0; i < p_segments; i++) {
		const real_t a = Math::TAU * i / p_segments;
		p.push_back(p_center + Vector2(Math::cos(a), Math::sin(a)) * p_radius);
	}
	return p;
}

// Greedy merge of axis aligned rectangles: runs in x first, then identical runs stacked in y.
Vector<Rect2> merge_rects(Vector<Rect2> p_rects) {
	const real_t eps = 0.01;
	struct RectLess {
		bool operator()(const Rect2 &a, const Rect2 &b) const {
			if (Math::abs(a.position.y - b.position.y) > 0.01) {
				return a.position.y < b.position.y;
			}
			return a.position.x < b.position.x;
		}
	};
	p_rects.sort_custom<RectLess>();
	Vector<Rect2> runs;
	for (const Rect2 &r : p_rects) {
		if (!runs.is_empty()) {
			Rect2 &last = runs.write[runs.size() - 1];
			if (Math::abs(last.position.y - r.position.y) < eps && Math::abs(last.size.y - r.size.y) < eps && Math::abs(last.get_end().x - r.position.x) < eps) {
				last.size.x = r.get_end().x - last.position.x;
				continue;
			}
		}
		runs.push_back(r);
	}
	Vector<Rect2> out;
	Vector<bool> used;
	used.resize(runs.size());
	used.fill(false);
	for (int i = 0; i < runs.size(); i++) {
		if (used[i]) {
			continue;
		}
		Rect2 cur = runs[i];
		for (int j = i + 1; j < runs.size(); j++) {
			if (used[j]) {
				continue;
			}
			if (runs[j].position.y > cur.get_end().y + eps) {
				break;
			}
			if (Math::abs(runs[j].position.y - cur.get_end().y) < eps && Math::abs(runs[j].position.x - cur.position.x) < eps && Math::abs(runs[j].size.x - cur.size.x) < eps) {
				cur.size.y = runs[j].get_end().y - cur.position.y;
				used.write[j] = true;
			}
		}
		out.push_back(cur);
	}
	return out;
}

CollisionPolygon2D *make_polygon_node(const Vector<Vector2> &p_points, bool p_segments) {
	CollisionPolygon2D *cp = memnew(CollisionPolygon2D);
	cp->set_name("CollisionPolygon2D");
	cp->set_build_mode(p_segments ? CollisionPolygon2D::BUILD_SEGMENTS : CollisionPolygon2D::BUILD_SOLIDS);
	cp->set_polygon(p_points);
	return cp;
}

} // namespace

Vector<Node2D *> UnityPhysicsConverter::build_composite_2d(const Vector<Vector<Vector2>> &p_polygons, bool p_outlines, String *r_warning) {
	Vector<Rect2> rects;
	Vector<Vector<Vector2>> others;
	for (const Vector<Vector2> &poly : p_polygons) {
		Rect2 r;
		if (is_axis_aligned_rect(poly, r)) {
			rects.push_back(r);
		} else if (poly.size() >= 3) {
			others.push_back(poly);
		}
	}
	Vector<Vector<Vector2>> pieces;
	for (const Rect2 &r : merge_rects(rects)) {
		pieces.push_back(rect_polygon(r));
	}
	for (const Vector<Vector2> &o : others) {
		pieces.push_back(o);
	}

	// Union of the remaining pieces. Outer polygons that touch or overlap are merged; holes that come
	// out of a merge are kept as separate entries and are not merged any further.
	Vector<Vector<Vector2>> outers;
	Vector<Vector<Vector2>> holes;
	for (Vector<Vector2> piece : pieces) {
		bool merged_any = true;
		while (merged_any) {
			merged_any = false;
			for (int i = 0; i < outers.size(); i++) {
				Vector<Vector<Vector2>> m = Geometry2D::merge_polygons(outers[i], piece);
				int outer_count = 0;
				for (const Vector<Vector2> &mp : m) {
					if (!Geometry2D::is_polygon_clockwise(mp)) {
						outer_count++;
					}
				}
				if (outer_count != 1) {
					continue; // Disjoint.
				}
				outers.remove_at(i);
				for (const Vector<Vector2> &mp : m) {
					if (Geometry2D::is_polygon_clockwise(mp)) {
						holes.push_back(mp);
					} else {
						piece = mp;
					}
				}
				merged_any = true;
				break;
			}
		}
		outers.push_back(piece);
	}

	Vector<Node2D *> nodes;
	const bool segments = p_outlines || !holes.is_empty();
	if (!p_outlines && !holes.is_empty() && r_warning) {
		*r_warning = "A composite collider has holes; it was converted to an outline (hollow) collider.";
	}
	for (const Vector<Vector2> &o : outers) {
		nodes.push_back(make_polygon_node(o, segments));
	}
	for (const Vector<Vector2> &h : holes) {
		nodes.push_back(make_polygon_node(h, true));
	}
	return nodes;
}

UnityPhysicsConverter::Result2D UnityPhysicsConverter::convert_2d(const Vector<const UnityYAML::Document *> &p_components, const String &p_name, int p_layer, const Vector2 &p_scale, const Space2D &p_space, bool p_compound_child) {
	Result2D result;
	const UnityYAML::Document *rigidbody = nullptr;
	const UnityYAML::Document *composite = nullptr;
	Vector<const UnityYAML::Document *> colliders;
	for (const UnityYAML::Document *c : p_components) {
		switch (c->class_id) {
			case CLASS_RIGIDBODY_2D:
				rigidbody = c;
				break;
			case CLASS_COMPOSITE_COLLIDER_2D:
				composite = c;
				break;
			case CLASS_CIRCLE_COLLIDER_2D:
			case CLASS_POLYGON_COLLIDER_2D:
			case CLASS_BOX_COLLIDER_2D:
			case CLASS_EDGE_COLLIDER_2D:
			case CLASS_CAPSULE_COLLIDER_2D:
				colliders.push_back(c);
				break;
			default:
				break;
		}
	}
	if (!rigidbody && !composite && colliders.is_empty()) {
		return result;
	}

	// 0 dynamic, 1 kinematic, 2 static. Older files only have m_IsKinematic.
	int body_type = 2;
	if (rigidbody) {
		body_type = rigidbody->data.has("m_BodyType") ? (int)UnityYAML::to_int(rigidbody->data["m_BodyType"]) : (field_int(rigidbody->data, "m_IsKinematic", 0) != 0 ? 1 : 0);
	}
	const bool dynamic_or_kinematic = rigidbody && body_type != 2;
	// RigidBody2D ignores the scale of its node, so it is baked into the shapes.
	Conv2D conv;
	conv.space = p_space;
	if (dynamic_or_kinematic) {
		conv.scale = Vector2(Math::abs(p_scale.x), Math::abs(p_scale.y));
		result.scale_baked = true;
	}
	const uint32_t layer_bits = layer_bit(p_layer);
	const uint32_t layer_mask = collision_mask(p_layer, true);

	struct Entry {
		Node2D *node = nullptr;
		bool trigger = false;
		Variant material;
	};
	Vector<Entry> entries;
	double mass_area = 0;
	Vector<Vector<Vector2>> composite_polygons;
	const bool composite_trigger = composite && field_int(composite->data, "m_IsTrigger", 0) != 0;
	Variant composite_material = composite ? composite->data.get("m_Material", Variant()) : Variant();

	for (const UnityYAML::Document *c : colliders) {
		const Dictionary &d = c->data;
		const bool enabled = field_int(d, "m_Enabled", 1) != 0;
		const bool trigger = field_int(d, "m_IsTrigger", 0) != 0;
		const bool to_composite = composite && field_int(d, "m_UsedByComposite", 0) != 0;
		const double density = field_float(d, "m_Density", nullptr, 1.0);
		const Vector2 offset = UnityYAML::to_vector2(d.get("m_Offset", Variant()));
		Vector<Vector2> poly_for_composite;
		Node2D *node = nullptr;
		double area = 0;

		switch (c->class_id) {
			case CLASS_BOX_COLLIDER_2D: {
				const Vector2 size = UnityYAML::to_vector2(d.get("m_Size", Variant()), Vector2(1, 1));
				const Vector2 half(size.x * 0.5, size.y * 0.5);
				area = size.x * size.y * conv.scale.x * conv.scale.y;
				if (to_composite) {
					poly_for_composite.push_back(conv.scaled_pos(offset + Vector2(-half.x, -half.y)));
					poly_for_composite.push_back(conv.scaled_pos(offset + Vector2(half.x, -half.y)));
					poly_for_composite.push_back(conv.scaled_pos(offset + Vector2(half.x, half.y)));
					poly_for_composite.push_back(conv.scaled_pos(offset + Vector2(-half.x, half.y)));
				} else {
					Ref<RectangleShape2D> s;
					s.instantiate();
					s->set_size(Vector2(size.x * conv.scale.x, size.y * conv.scale.y) * p_space.pixels_per_unit);
					CollisionShape2D *cs = memnew(CollisionShape2D);
					cs->set_shape(s);
					cs->set_position(conv.scaled_pos(offset));
					node = cs;
				}
			} break;
			case CLASS_CIRCLE_COLLIDER_2D: {
				const real_t radius = field_float(d, "m_Radius", nullptr, 0.5) * MAX(conv.scale.x, conv.scale.y);
				area = Math::PI * radius * radius;
				if (to_composite) {
					poly_for_composite = circle_polygon(conv.scaled_pos(offset), radius * p_space.pixels_per_unit);
				} else {
					Ref<CircleShape2D> s;
					s.instantiate();
					s->set_radius(radius * p_space.pixels_per_unit);
					CollisionShape2D *cs = memnew(CollisionShape2D);
					cs->set_shape(s);
					cs->set_position(conv.scaled_pos(offset));
					node = cs;
				}
			} break;
			case CLASS_CAPSULE_COLLIDER_2D: {
				const Vector2 size = UnityYAML::to_vector2(d.get("m_Size", Variant()), Vector2(1, 2));
				const Vector2 scaled(size.x * conv.scale.x, size.y * conv.scale.y);
				const bool horizontal = field_int(d, "m_Direction", 0) == 1;
				const real_t radius = (horizontal ? scaled.y : scaled.x) * 0.5;
				const real_t length = horizontal ? scaled.x : scaled.y;
				area = scaled.x * scaled.y;
				Ref<CapsuleShape2D> s;
				s.instantiate();
				s->set_radius(radius * p_space.pixels_per_unit);
				s->set_height(MAX(length, radius * 2) * p_space.pixels_per_unit);
				CollisionShape2D *cs = memnew(CollisionShape2D);
				cs->set_shape(s);
				cs->set_position(conv.scaled_pos(offset));
				if (horizontal) {
					cs->set_rotation(Math::PI / 2);
				}
				node = cs;
				if (to_composite) {
					// A capsule inside a composite is rare; it keeps its own shape.
					_warn("Capsule collider on '" + p_name + "' is used by a composite collider; it was kept as a separate shape.");
				}
			} break;
			case CLASS_POLYGON_COLLIDER_2D: {
				Dictionary points = d.get("m_Points", Dictionary());
				Array paths = points.get("m_Paths", Array());
				if (paths.size() > 1) {
					_warn("PolygonCollider2D on '" + p_name + "' has several paths; each was converted to its own solid polygon (holes are not detected).");
				}
				for (const Variant &path : paths) {
					Vector<Vector2> pts;
					for (const Vector2 &p : read_points(path)) {
						pts.push_back(conv.scaled_pos(p + offset));
					}
					if (pts.size() < 3) {
						continue;
					}
					area += polygon_area(pts) / (p_space.pixels_per_unit * p_space.pixels_per_unit);
					if (to_composite) {
						composite_polygons.push_back(pts);
						continue;
					}
					Entry e;
					e.node = make_polygon_node(pts, false);
					e.trigger = trigger;
					e.material = d.get("m_Material", Variant());
					if (!enabled) {
						static_cast<CollisionPolygon2D *>(e.node)->set_disabled(true);
					}
					entries.push_back(e);
				}
			} break;
			case CLASS_EDGE_COLLIDER_2D: {
				Vector<Vector2> pts = read_points(d.get("m_Points", Variant()));
				PackedVector2Array segs;
				for (int i = 0; i + 1 < pts.size(); i++) {
					segs.push_back(conv.scaled_pos(pts[i] + offset));
					segs.push_back(conv.scaled_pos(pts[i + 1] + offset));
				}
				if (segs.is_empty()) {
					break;
				}
				Ref<ConcavePolygonShape2D> s;
				s.instantiate();
				s->set_segments(segs);
				CollisionShape2D *cs = memnew(CollisionShape2D);
				cs->set_shape(s);
				node = cs;
			} break;
			default:
				break;
		}

		mass_area += area * density;
		if (to_composite && !poly_for_composite.is_empty()) {
			composite_polygons.push_back(poly_for_composite);
		}
		if (node) {
			node->set_name("CollisionShape2D");
			if (CollisionShape2D *cs = Object::cast_to<CollisionShape2D>(node)) {
				cs->set_disabled(!enabled);
				if (!enabled) {
					UnityImportReport::count("component:disabled colliders (kept switched off, a script can enable them)");
				}
			}
			Entry e;
			e.node = node;
			e.trigger = trigger;
			e.material = d.get("m_Material", Variant());
			entries.push_back(e);
		}
	}

	if (composite) {
		const bool outlines = field_int(composite->data, "m_GeometryType", 0) == 0;
		String warning;
		Vector<Node2D *> nodes = build_composite_2d(composite_polygons, outlines, &warning);
		if (!warning.is_empty()) {
			_warn(warning + " (" + p_name + ")");
		}
		for (Node2D *n : nodes) {
			Entry e;
			e.node = n;
			e.trigger = composite_trigger;
			e.material = composite_material;
			entries.push_back(e);
		}
	}

	int solid_count = 0;
	for (const Entry &e : entries) {
		if (!e.trigger) {
			solid_count++;
		}
	}

	if (p_compound_child && !rigidbody) {
		Area2D *area = nullptr;
		for (const Entry &e : entries) {
			if (e.trigger) {
				if (!area) {
					area = memnew(Area2D);
					area->set_collision_layer(layer_bits);
					area->set_collision_mask(layer_mask);
				}
				area->add_child(e.node, true);
			} else {
				result.loose_shapes.push_back(e.node);
			}
		}
		result.loose_layer = layer_bits;
		result.loose_mask = layer_mask;
		result.body = area;
		result.body_suffix = "Trigger";
		result.scale_baked = false;
		return result;
	}
	if (entries.is_empty() && !rigidbody) {
		return result;
	}

	Node2D *body = nullptr;
	if (dynamic_or_kinematic) {
		const Dictionary &d = rigidbody->data;
		RigidBody2D *rb = memnew(RigidBody2D);
		double mass = field_float(d, "m_Mass", nullptr, 1.0);
		if (field_int(d, "m_UseAutoMass", 0) != 0 && mass_area > 0) {
			mass = mass_area;
		}
		rb->set_mass(MAX(0.0001, mass));
		rb->set_linear_damp_mode(RigidBody2D::DAMP_MODE_REPLACE);
		rb->set_angular_damp_mode(RigidBody2D::DAMP_MODE_REPLACE);
		rb->set_linear_damp(field_float(d, "m_LinearDamping", "m_LinearDrag", 0.0));
		rb->set_angular_damp(field_float(d, "m_AngularDamping", "m_AngularDrag", 0.05));
		rb->set_gravity_scale(field_float(d, "m_GravityScale", nullptr, 1.0));
		if (body_type == 1) {
			rb->set_freeze_mode(RigidBody2D::FREEZE_MODE_KINEMATIC);
			rb->set_freeze_enabled(true);
		}
		// m_Constraints: 1 freeze X, 2 freeze Y, 4 freeze rotation.
		const int64_t constraints = field_int(d, "m_Constraints", 0);
		if (constraints & 4) {
			rb->set_lock_rotation_enabled(true);
		}
		if ((constraints & 3) == 3) {
			rb->set_freeze_mode(RigidBody2D::FREEZE_MODE_STATIC);
			rb->set_freeze_enabled(true);
		} else if (constraints & 3) {
			_warn("Rigidbody2D on '" + p_name + "': freezing only one position axis has no counterpart in Godot's RigidBody2D and was skipped.");
		}
		if (field_int(d, "m_CollisionDetection", 0) != 0) {
			rb->set_continuous_collision_detection_mode(RigidBody2D::CCD_MODE_CAST_SHAPE);
		}
		const int64_t sleeping = field_int(d, "m_SleepingMode", 1);
		if (sleeping == 0) {
			rb->set_can_sleep(false);
		} else if (sleeping == 2) {
			rb->set_sleeping(true);
		}
		if (field_int(d, "m_Interpolate", 0) != 0) {
			rb->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_ON);
		}
		if (field_int(d, "m_Simulated", 1) == 0) {
			for (const Entry &e : entries) {
				if (CollisionShape2D *cs = Object::cast_to<CollisionShape2D>(e.node)) {
					cs->set_disabled(true);
				} else if (CollisionPolygon2D *cp = Object::cast_to<CollisionPolygon2D>(e.node)) {
					cp->set_disabled(true);
				}
			}
		}
		rb->set_collision_layer(solid_count > 0 ? layer_bits : 0);
		rb->set_collision_mask(solid_count > 0 ? layer_mask : 0);
		body = rb;
	} else {
		bool all_triggers = !entries.is_empty();
		for (const Entry &e : entries) {
			if (!e.trigger) {
				all_triggers = false;
			}
		}
		if (all_triggers && !rigidbody) {
			Area2D *area = memnew(Area2D);
			area->set_collision_layer(layer_bits);
			area->set_collision_mask(layer_mask);
			body = area;
			result.body_suffix = "Trigger";
		} else {
			StaticBody2D *sb = memnew(StaticBody2D);
			sb->set_collision_layer(layer_bits);
			sb->set_collision_mask(layer_mask);
			body = sb;
		}
	}

	const bool body_is_area = Object::cast_to<Area2D>(body) != nullptr;
	Area2D *trigger_area = nullptr;
	Variant first_material;
	bool have_material = false;
	bool material_mismatch = false;
	for (const Entry &e : entries) {
		if (e.trigger && !body_is_area) {
			if (!trigger_area) {
				trigger_area = memnew(Area2D);
				trigger_area->set_name("Trigger");
				trigger_area->set_collision_layer(layer_bits);
				trigger_area->set_collision_mask(layer_mask);
			}
			trigger_area->add_child(e.node, true);
		} else {
			body->add_child(e.node, true);
			if (!e.trigger) {
				if (!have_material) {
					first_material = e.material;
					have_material = true;
				} else if (first_material != e.material) {
					material_mismatch = true;
				}
			}
		}
	}
	if (trigger_area) {
		body->add_child(trigger_area, true);
	}
	if (material_mismatch) {
		_warn("Colliders of '" + p_name + "' use different physics materials; Godot has one material per body, the first was used.");
	}
	// A Rigidbody2D can carry the material itself; it wins over the collider's.
	if (rigidbody && rigidbody->data.has("m_Material") && rigidbody->data["m_Material"].get_type() == Variant::DICTIONARY) {
		Dictionary ref = rigidbody->data["m_Material"];
		if (!String(ref.get("guid", "")).is_empty()) {
			first_material = rigidbody->data["m_Material"];
		}
	}
	if (RigidBody2D *rb = Object::cast_to<RigidBody2D>(body)) {
		rb->set_physics_material_override(_material(first_material, true));
	} else if (StaticBody2D *sb = Object::cast_to<StaticBody2D>(body)) {
		sb->set_physics_material_override(_material(first_material, true));
	}
	result.body = body;
	return result;
}

bool UnityPhysicsConverter::is_joint_2d(const String &p_type_name) {
	return p_type_name == "HingeJoint2D" || p_type_name == "FixedJoint2D" || p_type_name == "SpringJoint2D" || p_type_name == "DistanceJoint2D" || p_type_name == "SliderJoint2D";
}

bool UnityPhysicsConverter::convert_joint_2d(const UnityYAML::Document &p_joint, const Vector2 &p_anchor_scale, const Space2D &p_space, Joint2DInfo &r_info) {
	const Dictionary &d = p_joint.data;
	const String &type = p_joint.type_name;
	const real_t ppu = p_space.pixels_per_unit;
	if (d.has("m_ConnectedRigidBody") && d["m_ConnectedRigidBody"].get_type() == Variant::DICTIONARY) {
		Dictionary ref = d["m_ConnectedRigidBody"];
		r_info.connected_body = UnityYAML::to_int(ref.get("fileID", 0));
	}
	const Vector2 anchor = UnityYAML::to_vector2(d.get("m_Anchor", Variant()), Vector2());
	r_info.ppu = ppu;
	r_info.connected_anchor = UnityYAML::to_vector2(d.get("m_ConnectedAnchor", Variant()), Vector2());
	const Vector2 local = Vector2(anchor.x * p_anchor_scale.x, -anchor.y * p_anchor_scale.y) * ppu;
	const bool no_collision = field_int(d, "m_EnableCollision", 0) == 0;
	if (d.has("m_BreakForce") && !is_infinite_value(d["m_BreakForce"]) && field_float(d, "m_BreakForce", nullptr, 0.0) < 1e30) {
		_warn(type + ": break force was not converted (joints do not break in Godot).");
	}

	if (type == "HingeJoint2D" || type == "FixedJoint2D") {
		PinJoint2D *pin = memnew(PinJoint2D);
		pin->set_name(type);
		pin->set_position(local);
		pin->set_node_a(NodePath(".."));
		pin->set_exclude_nodes_from_collision(no_collision);
		r_info.nodes.push_back(pin);
		if (type == "HingeJoint2D") {
			if (field_int(d, "m_UseLimits", 0) != 0) {
				Dictionary lim = d.get("m_AngleLimits", Dictionary());
				const double lo = field_float(lim, "m_LowerAngle", nullptr, 0.0);
				const double hi = field_float(lim, "m_UpperAngle", nullptr, 0.0);
				// Unity turns counter-clockwise, Godot's y axis points down: the sense changes.
				pin->set_angular_limit_enabled(true);
				pin->set_angular_limit_lower(Math::deg_to_rad(-hi));
				pin->set_angular_limit_upper(Math::deg_to_rad(-lo));
			}
			if (field_int(d, "m_UseMotor", 0) != 0) {
				Dictionary motor = d.get("m_Motor", Dictionary());
				pin->set_motor_enabled(true);
				pin->set_motor_target_velocity(Math::deg_to_rad(-field_float(motor, "m_MotorSpeed", nullptr, 0.0)));
			}
		} else {
			// A second pin a little to the side takes the rotation away, like Unity's fixed joint.
			PinJoint2D *second = memnew(PinJoint2D);
			second->set_name("FixedJoint2D_B");
			second->set_position(local + Vector2(ppu * 0.2, 0));
			second->set_node_a(NodePath(".."));
			second->set_exclude_nodes_from_collision(no_collision);
			r_info.nodes.push_back(second);
		}
		return true;
	}
	if (type == "SpringJoint2D" || type == "DistanceJoint2D") {
		DampedSpringJoint2D *spring = memnew(DampedSpringJoint2D);
		spring->set_name(type);
		spring->set_position(local);
		spring->set_node_a(NodePath(".."));
		spring->set_exclude_nodes_from_collision(no_collision);
		r_info.nodes.push_back(spring);
		r_info.kind = Joint2DInfo::KIND_SPRING;
		r_info.rest_px = field_float(d, "m_Distance", nullptr, 1.0) * ppu;
		if (type == "SpringJoint2D") {
			r_info.frequency = field_float(d, "m_Frequency", nullptr, 1.0);
			r_info.damping_ratio = field_float(d, "m_DampingRatio", nullptr, 0.0);
		} else {
			r_info.frequency = 0.0; // Rigid: the stiffest spring that stays stable.
			r_info.damping_ratio = 1.0;
			r_info.max_only = field_int(d, "m_MaxDistanceOnly", 0) != 0;
			if (r_info.max_only) {
				_warn("DistanceJoint2D with 'Max Distance Only' pushes as well as pulls (Godot has no rope joint).");
			}
		}
		return true;
	}
	if (type == "SliderJoint2D") {
		GrooveJoint2D *groove = memnew(GrooveJoint2D);
		groove->set_name(type);
		groove->set_position(local);
		groove->set_exclude_nodes_from_collision(no_collision);
		r_info.nodes.push_back(groove);
		r_info.kind = Joint2DInfo::KIND_SLIDER;
		r_info.angle_deg = field_float(d, "m_Angle", nullptr, 0.0);
		r_info.use_limits = field_int(d, "m_UseLimits", 0) != 0;
		Dictionary lim = d.get("m_TranslationLimits", Dictionary());
		r_info.lower_px = r_info.use_limits ? field_float(lim, "m_LowerTranslation", nullptr, 0.0) * ppu : -50000.0;
		r_info.upper_px = r_info.use_limits ? field_float(lim, "m_UpperTranslation", nullptr, 0.0) * ppu : 50000.0;
		if (field_int(d, "m_UseMotor", 0) != 0) {
			_warn("SliderJoint2D motor was not converted (Godot's groove joint has none).");
		}
		return true;
	}
	return false;
}

void UnityPhysicsConverter::finish_joint_2d(const Joint2DInfo &p_info, Node2D *p_owner, Node2D *p_connected, const Transform2D &p_owner_global, const Transform2D &p_connected_global) {
	if (p_info.nodes.is_empty()) {
		return;
	}
	Node2D *joint = p_info.nodes[0];
	RigidBody2D *owner_body = Object::cast_to<RigidBody2D>(p_owner);
	if (p_connected && !Object::cast_to<PhysicsBody2D>(p_connected)) {
		_warn(String(joint->get_name()) + ": the connected Rigidbody is not a physics body; the joint is attached to the world.");
		p_connected = nullptr;
	}
	if (!p_connected && p_info.connected_body != 0) {
		_warn(String(joint->get_name()) + ": the connected Rigidbody was not found in this file; the joint is attached to the world.");
	}
	const real_t ppu = p_info.ppu;
	const Vector2 anchor_a = p_owner_global.xform(joint->get_position());
	// The anchor on the other body, in the world.
	const Vector2 anchor_b = p_connected ? p_connected_global.xform(Vector2(p_info.connected_anchor.x, -p_info.connected_anchor.y) * ppu) : Vector2(p_info.connected_anchor.x, -p_info.connected_anchor.y) * ppu;

	if (p_info.kind == Joint2DInfo::KIND_SLIDER) {
		// Godot's groove belongs to body A; the body that slides is B. In Unity the owner slides along the line.
		GrooveJoint2D *groove = Object::cast_to<GrooveJoint2D>(joint);
		const Vector2 dir = Vector2(Math::cos(Math::deg_to_rad(p_info.angle_deg)), -Math::sin(Math::deg_to_rad(p_info.angle_deg)));
		const Vector2 start = anchor_a + dir * p_info.lower_px;
		const real_t rotation = Math::deg_to_rad(-p_info.angle_deg) - Math::PI / 2;
		const Transform2D parent_inv = Math::is_zero_approx(p_owner_global.determinant()) ? Transform2D() : p_owner_global.affine_inverse();
		joint->set_transform(Transform2D(rotation - p_owner_global.get_rotation(), parent_inv.xform(start)));
		groove->set_length(p_info.upper_px - p_info.lower_px);
		groove->set_initial_offset(-p_info.lower_px);
		groove->set_node_a(p_connected ? joint->get_path_to(p_connected) : NodePath());
		groove->set_node_b(NodePath(".."));
		return;
	}

	if (p_connected) {
		for (Node2D *n : p_info.nodes) {
			if (PinJoint2D *pin = Object::cast_to<PinJoint2D>(n)) {
				pin->set_node_b(pin->get_path_to(p_connected));
			}
		}
	}
	if (p_info.kind != Joint2DInfo::KIND_SPRING) {
		return;
	}
	DampedSpringJoint2D *spring = Object::cast_to<DampedSpringJoint2D>(joint);
	const Vector2 delta = anchor_b - anchor_a;
	const real_t dist = MAX(delta.length(), 1.0);
	// The spring runs along the joint's local y axis from anchor A to anchor B.
	const Vector2 dir = delta.length() > CMP_EPSILON ? delta / dist : Vector2(0, 1);
	const real_t rotation = dir.angle() - Math::PI / 2;
	joint->set_transform(Transform2D(rotation - p_owner_global.get_rotation(), joint->get_position()));
	spring->set_length(dist);
	spring->set_rest_length(p_info.rest_px > 0 ? p_info.rest_px : dist);
	spring->set_node_b(p_connected ? joint->get_path_to(p_connected) : NodePath());
	// Unity gives frequency and damping ratio; the Godot spring wants stiffness and damping coefficient.
	real_t m = owner_body ? owner_body->get_mass() : 1.0;
	if (RigidBody2D *other = Object::cast_to<RigidBody2D>(p_connected)) {
		m = (m * other->get_mass()) / (m + other->get_mass());
	}
	const real_t omega = Math::TAU * (p_info.frequency > 0 ? p_info.frequency : 6.0);
	spring->set_stiffness(m * omega * omega);
	spring->set_damping(2.0 * p_info.damping_ratio * m * omega);
}

// Unity's layer collision matrices (Physics2DSettings.asset and DynamicsManager.asset): the layers a layer collides with.
static uint32_t layer_matrix_2d[32];
static uint32_t layer_matrix_3d[32];
static bool layer_matrix_loaded = false;
static String layer_matrix_dir;

static bool _load_matrix(const String &p_file, uint32_t *r_rows, int &r_disabled) {
	for (int i = 0; i < 32; i++) {
		r_rows[i] = 0xFFFFFFFFu;
	}
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(p_file, docs) != OK) {
		return false;
	}
	for (const UnityYAML::Document &d : docs) {
		if (!d.data.has("m_LayerCollisionMatrix")) {
			continue;
		}
		// 32 rows of 4 bytes, each as hex digits in memory (little endian) order.
		const String hex = String(d.data["m_LayerCollisionMatrix"]).strip_edges();
		if (hex.length() < 32 * 8) {
			return false;
		}
		for (int i = 0; i < 32; i++) {
			uint32_t v = 0;
			for (int b = 0; b < 4; b++) {
				v |= uint32_t(hex.substr(i * 8 + b * 2, 2).hex_to_int()) << (8 * b);
			}
			r_rows[i] = v;
		}
		for (int i = 0; i < 32; i++) {
			for (int j = i; j < 32; j++) {
				const bool a = r_rows[i] & (1u << j);
				const bool c = r_rows[j] & (1u << i);
				if (!a || !c) {
					r_disabled++;
				}
			}
		}
		return true;
	}
	return false;
}

bool UnityPhysicsConverter::read_layer_matrix(const String &p_file, uint32_t *r_rows) {
	int disabled = 0;
	return _load_matrix(p_file, r_rows, disabled);
}

static Vector<String> layer_matrix_notes; // Report lines of the loaded project, counted again for every file.

String UnityPhysicsConverter::project_dir_of(const String &p_scene_path) {
	// The project folder is the one above "Assets".
	int at = p_scene_path.find("/Assets/");
	if (at < 0) {
		return String();
	}
	String dir = p_scene_path.substr(0, at);
	if (dir.ends_with(":/")) {
		dir += "/"; // "res://Assets/..." has the folder name right after the scheme: the project is "res://".
	}
	return dir;
}

void UnityPhysicsConverter::load_layer_matrices(const String &p_scene_path, bool p_report) {
	const String dir = project_dir_of(p_scene_path);
	if (dir.is_empty()) {
		return;
	}
	if (!layer_matrix_loaded || dir != layer_matrix_dir) {
		layer_matrix_loaded = true;
		layer_matrix_dir = dir;
		layer_matrix_notes.clear();
		int off2 = 0, off3 = 0;
		const String file2 = dir.path_join("ProjectSettings/Physics2DSettings.asset");
		const String file3 = dir.path_join("ProjectSettings/DynamicsManager.asset");
		const bool ok2 = _load_matrix(file2, layer_matrix_2d, off2);
		const bool ok3 = _load_matrix(file3, layer_matrix_3d, off3);
		layer_matrix_notes.push_back(ok2 ? "setting:2D layer collision matrix converted (" + itos(off2) + " layer pairs do not collide)" : "warning:2D layer collision matrix not read (" + file2 + " not found or without m_LayerCollisionMatrix); every 2D layer collides with every layer");
		layer_matrix_notes.push_back(ok3 ? "setting:3D layer collision matrix converted (" + itos(off3) + " layer pairs do not collide)" : "warning:3D layer collision matrix not read (" + file3 + " not found or without m_LayerCollisionMatrix); every 3D layer collides with every layer");
	}
	if (p_report) {
		for (const String &note : layer_matrix_notes) {
			UnityImportReport::count(note);
		}
	}
}

void UnityPhysicsConverter::reset_layer_matrices() {
	layer_matrix_loaded = false;
	layer_matrix_dir = String();
}

uint32_t UnityPhysicsConverter::collision_mask(int p_layer, bool p_2d) {
	if (!layer_matrix_loaded || p_layer < 0 || p_layer > 31) {
		return 0xFFFFFFFFu;
	}
	const uint32_t *rows = p_2d ? layer_matrix_2d : layer_matrix_3d;
	uint32_t mask = 0;
	for (int j = 0; j < 32; j++) {
		// A pair collides when both rows allow it (the editor keeps them in step).
		if ((rows[p_layer] & (1u << j)) && (rows[j] & (1u << p_layer))) {
			mask |= 1u << j;
		}
	}
	return mask;
}
