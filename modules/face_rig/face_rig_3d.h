/**************************************************************************/
/*  face_rig_3d.h                                                         */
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

#include "face_expression.h"
#include "face_shapes.h"

#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/skeleton_3d.h"

// Godot-Noa: drives the face of a 3D character. It finds the blend shapes of the character's meshes by name and maps
// them to the 52 ARKit channels, so one set of values (animation tracks, expressions, lip sync, gaze) works on every
// model that follows that convention, whatever its tool spelled out ("mouthSmile_L", "Eye_Blink_Right", ...).
// Eyes and jaw can also be driven through bones. All of it is optional layers on top of the plain blend shape values.
class FaceRig3D : public Node3D {
	GDCLASS(FaceRig3D, Node3D);

public:
	enum Shape {
#define FACE_RIG_SHAPE_ENUM(m_name, m_string) SHAPE_##m_name,
		FACE_SHAPE_LIST(FACE_RIG_SHAPE_ENUM)
#undef FACE_RIG_SHAPE_ENUM
				SHAPE_MAX
	};

	enum Viseme {
		VISEME_SIL,
		VISEME_PP,
		VISEME_FF,
		VISEME_TH,
		VISEME_DD,
		VISEME_KK,
		VISEME_CH,
		VISEME_SS,
		VISEME_NN,
		VISEME_RR,
		VISEME_AA,
		VISEME_E,
		VISEME_I,
		VISEME_O,
		VISEME_U,
		VISEME_MAX
	};

	enum ModelFacing {
		FACING_PLUS_Z, // glTF and most imported characters.
		FACING_MINUS_Z, // Godot's own convention for a node's forward direction.
	};

	enum EyeMode {
		EYE_MODE_AUTO, // Shapes if the meshes have eyeLook shapes, else bones.
		EYE_MODE_SHAPES,
		EYE_MODE_BONES,
		EYE_MODE_BOTH,
		EYE_MODE_OFF,
	};

	enum JawMode {
		JAW_MODE_AUTO, // Shape jawOpen if a mesh has it, else the jaw bone.
		JAW_MODE_SHAPES,
		JAW_MODE_BONE,
		JAW_MODE_BOTH,
	};

private:
	static_assert((int)SHAPE_MAX == (int)FaceShapes::SHAPE_MAX, "FaceRig3D::Shape must match FaceShapes::Shape.");
	static_assert((int)VISEME_MAX == (int)FaceShapes::VISEME_MAX, "FaceRig3D::Viseme must match FaceShapes::Viseme.");

	struct Link {
		int slot; // Shape, or SHAPE_MAX + index of a custom shape.
		int blend; // Blend shape index in the mesh.
	};

	struct Target {
		ObjectID mesh_id;
		int blend_count = 0;
		LocalVector<Link> links;
		LocalVector<Link> viseme_links; // "slot" holds the viseme here.
		LocalVector<Link> unmatched; // "slot" holds -1; kept for custom shapes of expressions.
		LocalVector<String> unmatched_names;
		LocalVector<float> applied; // Last value written per blend shape.
		int matched = 0;
	};

	// Settings
	TypedArray<NodePath> face_meshes;
	bool auto_find_meshes = true;
	NodePath search_root = NodePath("..");
	NodePath skeleton_path;
	String left_eye_bone_name;
	String right_eye_bone_name;
	String jaw_bone_name;
	ModelFacing facing = FACING_PLUS_Z;
	EyeMode eye_mode = EYE_MODE_AUTO;
	JawMode jaw_mode = JAW_MODE_AUTO;
	NodePath look_target;
	float look_weight = 1.0f;
	Vector2 gaze_degrees;
	Vector2 gaze_limit = Vector2(35, 25);
	Vector3 eye_origin_offset = Vector3(0, 1.6f, 0);
	float lid_follow = 0.3f;
	bool saccades = false;
	float jaw_open_degrees = 20.0f;
	bool auto_blink = false;
	float blink_interval_min = 2.5f;
	float blink_interval_max = 6.0f;
	float blink_duration = 0.18f;
	float smoothing = 0.0f;
	StringName expression = SNAME("neutral");
	float expression_weight = 1.0f;
	Dictionary expressions;

	// Layers
	float manual[SHAPE_MAX] = {};
	float viseme[VISEME_MAX] = {};
	LocalVector<float> expr_from;
	LocalVector<float> expr_to;
	float expr_time = 1.0f;
	float expr_duration = 0.0f;

	// Resolved
	LocalVector<Target> targets;
	HashMap<String, int> custom_slots;
	LocalVector<String> custom_names;
	ObjectID skeleton_id;
	int left_eye_bone = -1;
	int right_eye_bone = -1;
	int jaw_bone = -1;
	int head_bone = -1;
	bool scanned = false;

	// Output
	LocalVector<float> smooth;
	float smooth_viseme_fallback[SHAPE_MAX] = {};
	float smooth_viseme[VISEME_MAX] = {};
	Quaternion applied_left_eye;
	Quaternion applied_right_eye;
	Quaternion applied_jaw;
	bool bones_applied = false;

	// Procedural state
	float blink_wait = 3.0f;
	float blink_progress = -1.0f; // -1: not blinking, else 0..1.
	float blink_length = 0.18f;
	Vector2 saccade_target;
	Vector2 saccade_now;
	float saccade_wait = 0.5f;
	Vector2 gaze_now;
	bool gaze_started = false;

	int _slot_count() const { return SHAPE_MAX + (int)custom_names.size(); }
	int _custom_slot(const String &p_name);
	void _expression_vector(const StringName &p_name, float p_weight, LocalVector<float> &r_out);
	Ref<FaceExpression> _find_expression(const StringName &p_name) const;
	void _scan_meshes(Node *p_node, LocalVector<MeshInstance3D *> &r_meshes, Skeleton3D *&r_skeleton) const;
	void _build_target(MeshInstance3D *p_mesh, Target &r_target);
	void _relink_custom();
	void _resolve_bones(Skeleton3D *p_skeleton);
	Skeleton3D *_get_skeleton() const;
	void _ensure_scanned();

	Vector2 _compute_gaze(float p_delta);
	Basis _head_frame_basis() const;
	Vector3 _eye_origin_world() const;
	void _evaluate(float p_delta);
	void _apply_bones(float p_yaw, float p_pitch, float p_jaw, bool p_eyes, bool p_jaw_bone);
	void _rotate_bone(int p_bone, const Quaternion &p_delta_rig, Quaternion &r_applied);

	bool _eye_shapes_active() const;
	bool _eye_bones_active() const;
	bool _jaw_shapes_active() const;
	bool _jaw_bone_active() const;
	bool _any_target_has_slot(int p_first, int p_last) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;
	bool _property_can_revert(const StringName &p_name) const;
	bool _property_get_revert(const StringName &p_name, Variant &r_property) const;
	void _validate_property(PropertyInfo &p_property) const;

public:
	PackedStringArray get_configuration_warnings() const override;

	void set_face_meshes(const TypedArray<NodePath> &p_meshes);
	TypedArray<NodePath> get_face_meshes() const;
	void set_auto_find_meshes(bool p_enabled);
	bool get_auto_find_meshes() const;
	void set_search_root(const NodePath &p_path);
	NodePath get_search_root() const;
	void set_skeleton_path(const NodePath &p_path);
	NodePath get_skeleton_path() const;
	void set_left_eye_bone(const String &p_name);
	String get_left_eye_bone() const;
	void set_right_eye_bone(const String &p_name);
	String get_right_eye_bone() const;
	void set_jaw_bone(const String &p_name);
	String get_jaw_bone() const;
	void set_model_facing(ModelFacing p_facing);
	ModelFacing get_model_facing() const;
	void set_eye_mode(EyeMode p_mode);
	EyeMode get_eye_mode() const;
	void set_jaw_mode(JawMode p_mode);
	JawMode get_jaw_mode() const;
	void set_look_target(const NodePath &p_path);
	NodePath get_look_target() const;
	void set_look_weight(float p_weight);
	float get_look_weight() const;
	void set_gaze_degrees(const Vector2 &p_gaze);
	Vector2 get_gaze_degrees() const;
	void set_gaze_limit(const Vector2 &p_limit);
	Vector2 get_gaze_limit() const;
	void set_eye_origin_offset(const Vector3 &p_offset);
	Vector3 get_eye_origin_offset() const;
	void set_lid_follow(float p_amount);
	float get_lid_follow() const;
	void set_saccades(bool p_enabled);
	bool get_saccades() const;
	void set_jaw_open_degrees(float p_degrees);
	float get_jaw_open_degrees() const;
	void set_auto_blink(bool p_enabled);
	bool get_auto_blink() const;
	void set_blink_interval_min(float p_seconds);
	float get_blink_interval_min() const;
	void set_blink_interval_max(float p_seconds);
	float get_blink_interval_max() const;
	void set_blink_duration(float p_seconds);
	float get_blink_duration() const;
	void set_smoothing(float p_seconds);
	float get_smoothing() const;
	void set_expression(const StringName &p_name);
	StringName get_expression() const;
	void set_expression_weight(float p_weight);
	float get_expression_weight() const;
	void set_expressions(const Dictionary &p_expressions);
	Dictionary get_expressions() const;

	void set_shape_weight(int p_shape, float p_weight);
	float get_shape_weight(int p_shape) const;
	void set_shape_weight_by_name(const String &p_name, float p_weight);
	float get_shape_weight_by_name(const String &p_name) const;
	void reset_shapes();
	void set_shape_weights(const Dictionary &p_weights);
	Dictionary get_shape_weights() const;

	void blend_to_expression(const StringName &p_name, float p_weight = 1.0f, float p_duration = 0.25f);
	void bake_expression_to_shapes(const StringName &p_name, float p_weight = 1.0f);
	PackedStringArray get_expression_names() const;

	void set_viseme_weight(int p_viseme, float p_weight);
	float get_viseme_weight(int p_viseme) const;
	void clear_visemes();
	// The five vowels of a vowel detector ("a", "i", "u", "e", "o" with a weight each) as visemes AA, I, U, E, O.
	void set_vowel_weights(const Dictionary &p_weights);

	void blink(float p_duration = -1.0f);
	void look_at_position(const Vector3 &p_world_position);

	void refresh();
	Dictionary get_report() const;
	int get_matched_shape_count() const;

	static String get_shape_name(int p_shape);
	static int find_shape(const String &p_name);
	static int match_shape_name(const String &p_mesh_shape_name);
	static String get_viseme_name(int p_viseme);
	static int match_viseme_name(const String &p_mesh_shape_name);

	FaceRig3D();
};

VARIANT_ENUM_CAST(FaceRig3D::Shape);
VARIANT_ENUM_CAST(FaceRig3D::Viseme);
VARIANT_ENUM_CAST(FaceRig3D::ModelFacing);
VARIANT_ENUM_CAST(FaceRig3D::EyeMode);
VARIANT_ENUM_CAST(FaceRig3D::JawMode);
