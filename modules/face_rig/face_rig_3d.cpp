/**************************************************************************/
/*  face_rig_3d.cpp                                                       */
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

#include "face_rig_3d.h"

#include "core/config/engine.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/object/object.h"

// ---------------------------------------------------------------------------------------------------------------
// Names of bones

// "mixamorig:LeftEye" -> left, eye; "J_Adj_L_FaceEye" -> j, adj, l, face, eye; "eye.L" -> eye, l.
static Vector<String> _bone_tokens(const String &p_name) {
	Vector<String> tokens;
	String current;
	char32_t previous = 0;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		if (!is_ascii_alphanumeric_char(c)) {
			if (!current.is_empty()) {
				tokens.push_back(current);
				current = String();
			}
			previous = 0;
			continue;
		}
		if (is_ascii_upper_case(c) && (is_ascii_lower_case(previous) || is_digit(previous)) && !current.is_empty()) {
			tokens.push_back(current);
			current = String();
		}
		current += String::chr(is_ascii_upper_case(c) ? c + 32 : c);
		previous = c;
	}
	if (!current.is_empty()) {
		tokens.push_back(current);
	}
	return tokens;
}

// 0 unknown, -1 left, +1 right.
static int _bone_side(const Vector<String> &p_tokens) {
	for (const String &t : p_tokens) {
		if (t == "left" || t == "l") {
			return -1;
		}
		if (t == "right" || t == "r") {
			return 1;
		}
	}
	return 0;
}

static int _find_named_bone(const Skeleton3D *p_skeleton, bool p_eye, int p_side) {
	int best = -1;
	for (int i = 0; i < p_skeleton->get_bone_count(); i++) {
		const Vector<String> tokens = _bone_tokens(p_skeleton->get_bone_name(i));
		bool has_core = false;
		bool excluded = false;
		for (const String &t : tokens) {
			if (p_eye) {
				if (t == "eye" || t == "eyeball") {
					has_core = true;
				} else if (t == "eyelid" || t == "eyelash" || t == "eyebrow" || t == "brow" || t == "lid" || t == "lash" || t == "socket" || t == "pupil" || t == "end" || t == "twist") {
					excluded = true;
				}
			} else {
				if (t == "jaw") {
					has_core = true;
				} else if (t == "end" || t == "line" || t == "twist") {
					excluded = true;
				}
			}
		}
		if (!has_core || excluded) {
			continue;
		}
		if (p_eye && _bone_side(tokens) != p_side) {
			continue;
		}
		// The first match wins; a bone with fewer tokens ("Jaw" over "Jaw_Root_Extra") is the more likely one.
		if (best < 0 || tokens.size() < _bone_tokens(p_skeleton->get_bone_name(best)).size()) {
			best = i;
		}
	}
	return best;
}

// ---------------------------------------------------------------------------------------------------------------
// Construction, notifications

FaceRig3D::FaceRig3D() {
	set_process_priority(10); // After the AnimationPlayer, so bone and shape values we write stay.
}

void FaceRig3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			set_process_internal(true);
		} break;
		case NOTIFICATION_READY: {
			_ensure_scanned();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			scanned = false;
			targets.clear();
			skeleton_id = ObjectID();
			bones_applied = false;
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (is_inside_tree()) {
				_evaluate((float)get_process_delta_time());
			}
		} break;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Finding meshes, shapes and bones

int FaceRig3D::_custom_slot(const String &p_name) {
	const HashMap<String, int>::Iterator it = custom_slots.find(p_name);
	if (it) {
		return it->value;
	}
	const int slot = SHAPE_MAX + (int)custom_names.size();
	custom_names.push_back(p_name);
	custom_slots[p_name] = slot;
	const int slots = _slot_count();
	expr_from.resize_initialized(slots);
	expr_to.resize_initialized(slots);
	smooth.resize_initialized(slots);
	_relink_custom();
	return slot;
}

void FaceRig3D::_scan_meshes(Node *p_node, LocalVector<MeshInstance3D *> &r_meshes, Skeleton3D *&r_skeleton) const {
	if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(p_node)) {
		if (mi->get_mesh().is_valid() && mi->get_blend_shape_count() > 0) {
			r_meshes.push_back(mi);
		}
	} else if (Skeleton3D *sk = Object::cast_to<Skeleton3D>(p_node)) {
		if (!r_skeleton) {
			r_skeleton = sk;
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (child != this) {
			_scan_meshes(child, r_meshes, r_skeleton);
		}
	}
}

void FaceRig3D::_build_target(MeshInstance3D *p_mesh, Target &r_target) {
	r_target.mesh_id = p_mesh->get_instance_id();
	r_target.blend_count = p_mesh->get_blend_shape_count();
	r_target.links.clear();
	r_target.viseme_links.clear();
	r_target.unmatched.clear();
	r_target.unmatched_names.clear();
	r_target.matched = 0;
	r_target.applied.resize(r_target.blend_count);
	Ref<Mesh> mesh = p_mesh->get_mesh();
	for (int i = 0; i < r_target.blend_count; i++) {
		r_target.applied[i] = p_mesh->get_blend_shape_value(i);
		const String name = mesh->get_blend_shape_name(i);
		const int viseme_id = FaceShapes::match_viseme(name);
		if (viseme_id >= 0) {
			r_target.viseme_links.push_back({ viseme_id, i });
			r_target.matched++;
			continue;
		}
		const int shape = FaceShapes::match_shape(name);
		if (shape >= 0) {
			r_target.links.push_back({ shape, i });
			r_target.matched++;
			continue;
		}
		const HashMap<String, int>::Iterator it = custom_slots.find(name);
		if (it) {
			r_target.links.push_back({ it->value, i });
			r_target.matched++;
		} else {
			r_target.unmatched.push_back({ -1, i });
			r_target.unmatched_names.push_back(name);
		}
	}
}

// A custom shape (an expression names a mesh shape that is not an ARKit channel) can appear after the scan.
void FaceRig3D::_relink_custom() {
	for (Target &t : targets) {
		for (uint32_t u = 0; u < t.unmatched.size();) {
			const HashMap<String, int>::Iterator it = custom_slots.find(t.unmatched_names[u]);
			if (it) {
				t.links.push_back({ it->value, t.unmatched[u].blend });
				t.matched++;
				t.unmatched.remove_at(u);
				t.unmatched_names.remove_at(u);
			} else {
				u++;
			}
		}
	}
}

Skeleton3D *FaceRig3D::_get_skeleton() const {
	return Object::cast_to<Skeleton3D>(ObjectDB::get_instance(skeleton_id));
}

void FaceRig3D::_resolve_bones(Skeleton3D *p_skeleton) {
	left_eye_bone = right_eye_bone = jaw_bone = head_bone = -1;
	if (!p_skeleton) {
		return;
	}
	left_eye_bone = left_eye_bone_name.is_empty() ? _find_named_bone(p_skeleton, true, -1) : p_skeleton->find_bone(left_eye_bone_name);
	right_eye_bone = right_eye_bone_name.is_empty() ? _find_named_bone(p_skeleton, true, 1) : p_skeleton->find_bone(right_eye_bone_name);
	jaw_bone = jaw_bone_name.is_empty() ? _find_named_bone(p_skeleton, false, 0) : p_skeleton->find_bone(jaw_bone_name);
	const int eye = left_eye_bone >= 0 ? left_eye_bone : right_eye_bone;
	head_bone = eye >= 0 ? p_skeleton->get_bone_parent(eye) : (jaw_bone >= 0 ? p_skeleton->get_bone_parent(jaw_bone) : -1);
}

void FaceRig3D::refresh() {
	scanned = false;
	_ensure_scanned();
}

void FaceRig3D::_ensure_scanned() {
	if (scanned || !is_inside_tree()) {
		return;
	}
	scanned = true;
	targets.clear();
	bones_applied = false;

	LocalVector<MeshInstance3D *> meshes;
	Skeleton3D *skeleton = nullptr;
	if (!face_meshes.is_empty()) {
		for (const Variant &v : face_meshes) {
			if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(get_node_or_null(v))) {
				if (mi->get_mesh().is_valid() && mi->get_blend_shape_count() > 0) {
					meshes.push_back(mi);
				}
			}
		}
	}
	if (meshes.is_empty() && auto_find_meshes) {
		Node *root = search_root.is_empty() ? nullptr : get_node_or_null(search_root);
		_scan_meshes(root ? root : this, meshes, skeleton);
	}
	if (!skeleton_path.is_empty()) {
		skeleton = Object::cast_to<Skeleton3D>(get_node_or_null(skeleton_path));
	}
	if (!skeleton) {
		for (MeshInstance3D *mi : meshes) {
			if (Skeleton3D *sk = Object::cast_to<Skeleton3D>(mi->get_node_or_null(mi->get_skeleton_path()))) {
				skeleton = sk;
				break;
			}
		}
	}
	if (!skeleton) {
		Node *root = search_root.is_empty() ? nullptr : get_node_or_null(search_root);
		LocalVector<MeshInstance3D *> ignored;
		_scan_meshes(root ? root : this, ignored, skeleton);
	}

	targets.resize(meshes.size());
	for (uint32_t i = 0; i < meshes.size(); i++) {
		targets[i] = Target();
		_build_target(meshes[i], targets[i]);
	}
	skeleton_id = skeleton ? skeleton->get_instance_id() : ObjectID();
	_resolve_bones(skeleton);

	const int slots = _slot_count();
	smooth.resize_initialized(slots);
	expr_from.resize_initialized(slots);
	expr_to.resize_initialized(slots);
	// The expression the node was saved with starts as it is, with no fade from nothing.
	_expression_vector(expression, expression_weight, expr_to);
	expr_from = expr_to;
	expr_time = expr_duration = 0.0f;
	update_configuration_warnings();
}

bool FaceRig3D::_any_target_has_slot(int p_first, int p_last) const {
	for (const Target &t : targets) {
		for (const Link &l : t.links) {
			if (l.slot >= p_first && l.slot <= p_last) {
				return true;
			}
		}
	}
	return false;
}

bool FaceRig3D::_eye_shapes_active() const {
	switch (eye_mode) {
		case EYE_MODE_SHAPES:
		case EYE_MODE_BOTH:
			return true;
		case EYE_MODE_AUTO:
			return _any_target_has_slot(SHAPE_EYE_LOOK_DOWN_LEFT, SHAPE_EYE_LOOK_UP_LEFT) || _any_target_has_slot(SHAPE_EYE_LOOK_DOWN_RIGHT, SHAPE_EYE_LOOK_UP_RIGHT);
		default:
			return false;
	}
}

bool FaceRig3D::_eye_bones_active() const {
	if (left_eye_bone < 0 && right_eye_bone < 0) {
		return false;
	}
	switch (eye_mode) {
		case EYE_MODE_BONES:
		case EYE_MODE_BOTH:
			return true;
		case EYE_MODE_AUTO:
			return !_eye_shapes_active();
		default:
			return false;
	}
}

bool FaceRig3D::_jaw_shapes_active() const {
	switch (jaw_mode) {
		case JAW_MODE_SHAPES:
		case JAW_MODE_BOTH:
			return true;
		case JAW_MODE_BONE:
			return false;
		default:
			return _any_target_has_slot(SHAPE_JAW_OPEN, SHAPE_JAW_OPEN) || jaw_bone < 0;
	}
}

bool FaceRig3D::_jaw_bone_active() const {
	if (jaw_bone < 0) {
		return false;
	}
	switch (jaw_mode) {
		case JAW_MODE_BONE:
		case JAW_MODE_BOTH:
			return true;
		case JAW_MODE_AUTO:
			return !_any_target_has_slot(SHAPE_JAW_OPEN, SHAPE_JAW_OPEN);
		default:
			return false;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Expressions

Ref<FaceExpression> FaceRig3D::_find_expression(const StringName &p_name) const {
	if (expressions.has(p_name)) {
		return expressions[p_name];
	}
	if (FaceShapes::has_preset(p_name)) {
		return FaceExpression::create_preset(p_name);
	}
	return Ref<FaceExpression>();
}

void FaceRig3D::_expression_vector(const StringName &p_name, float p_weight, LocalVector<float> &r_out) {
	r_out.resize_initialized(_slot_count());
	for (uint32_t i = 0; i < r_out.size(); i++) {
		r_out[i] = 0.0f;
	}
	Ref<FaceExpression> expr = _find_expression(p_name);
	if (expr.is_null()) {
		return;
	}
	const Dictionary weights = expr->get_weights();
	for (const Variant &key : weights.get_key_list()) {
		const String shape_name = key;
		const int shape = FaceShapes::match_shape(shape_name);
		const int slot = shape >= 0 ? shape : _custom_slot(shape_name);
		if (r_out.size() <= (uint32_t)slot) {
			r_out.resize_initialized(slot + 1);
		}
		r_out[slot] += (float)weights[key] * p_weight;
	}
}

void FaceRig3D::blend_to_expression(const StringName &p_name, float p_weight, float p_duration) {
	ERR_FAIL_COND_MSG(_find_expression(p_name).is_null(), vformat("FaceRig3D: no expression named '%s'.", p_name));
	_ensure_scanned();
	// Start from what is shown now, so a change in the middle of a fade does not jump.
	const float t = expr_duration > 0.0f ? CLAMP(expr_time / expr_duration, 0.0f, 1.0f) : 1.0f;
	const float eased = t * t * (3.0f - 2.0f * t);
	LocalVector<float> now;
	now.resize_initialized(_slot_count());
	for (uint32_t i = 0; i < now.size(); i++) {
		const float a = i < expr_from.size() ? expr_from[i] : 0.0f;
		const float b = i < expr_to.size() ? expr_to[i] : 0.0f;
		now[i] = Math::lerp(a, b, eased);
	}
	expression = p_name;
	expression_weight = p_weight;
	_expression_vector(p_name, p_weight, expr_to);
	expr_from = now;
	expr_from.resize_initialized(expr_to.size());
	expr_time = 0.0f;
	expr_duration = MAX(p_duration, 0.0f);
	notify_property_list_changed();
}

void FaceRig3D::set_expression(const StringName &p_name) {
	expression = p_name;
	if (scanned) {
		_expression_vector(expression, expression_weight, expr_to);
		expr_from = expr_to;
		expr_time = expr_duration = 0.0f;
	}
}

StringName FaceRig3D::get_expression() const {
	return expression;
}

void FaceRig3D::set_expression_weight(float p_weight) {
	expression_weight = MAX(p_weight, 0.0f);
	if (scanned) {
		_expression_vector(expression, expression_weight, expr_to);
		expr_from = expr_to;
		expr_time = expr_duration = 0.0f;
	}
}

float FaceRig3D::get_expression_weight() const {
	return expression_weight;
}

void FaceRig3D::set_expressions(const Dictionary &p_expressions) {
	expressions = p_expressions;
	if (scanned) {
		set_expression_weight(expression_weight); // Resolve again.
	}
	notify_property_list_changed();
}

Dictionary FaceRig3D::get_expressions() const {
	return expressions;
}

PackedStringArray FaceRig3D::get_expression_names() const {
	PackedStringArray out;
	for (const String &n : FaceShapes::get_preset_names()) {
		out.push_back(n);
	}
	for (const Variant &key : expressions.get_key_list()) {
		if (!out.has(String(key))) {
			out.push_back(key);
		}
	}
	return out;
}

void FaceRig3D::bake_expression_to_shapes(const StringName &p_name, float p_weight) {
	Ref<FaceExpression> expr = _find_expression(p_name);
	ERR_FAIL_COND_MSG(expr.is_null(), vformat("FaceRig3D: no expression named '%s'.", p_name));
	for (int i = 0; i < SHAPE_MAX; i++) {
		manual[i] = 0.0f;
	}
	const Dictionary weights = expr->get_weights();
	for (const Variant &key : weights.get_key_list()) {
		const int shape = FaceShapes::match_shape(key);
		if (shape >= 0) {
			manual[shape] = CLAMP((float)weights[key] * p_weight, 0.0f, 1.0f);
		}
	}
	notify_property_list_changed();
}

// ---------------------------------------------------------------------------------------------------------------
// Shape values

void FaceRig3D::set_shape_weight(int p_shape, float p_weight) {
	ERR_FAIL_INDEX(p_shape, SHAPE_MAX);
	manual[p_shape] = CLAMP(p_weight, 0.0f, 1.0f);
}

float FaceRig3D::get_shape_weight(int p_shape) const {
	ERR_FAIL_INDEX_V(p_shape, SHAPE_MAX, 0.0f);
	return manual[p_shape];
}

void FaceRig3D::set_shape_weight_by_name(const String &p_name, float p_weight) {
	const int shape = FaceShapes::match_shape(p_name);
	ERR_FAIL_COND_MSG(shape < 0, vformat("FaceRig3D: '%s' is not an ARKit face shape name.", p_name));
	manual[shape] = CLAMP(p_weight, 0.0f, 1.0f);
}

float FaceRig3D::get_shape_weight_by_name(const String &p_name) const {
	const int shape = FaceShapes::match_shape(p_name);
	ERR_FAIL_COND_V_MSG(shape < 0, 0.0f, vformat("FaceRig3D: '%s' is not an ARKit face shape name.", p_name));
	return manual[shape];
}

void FaceRig3D::reset_shapes() {
	for (int i = 0; i < SHAPE_MAX; i++) {
		manual[i] = 0.0f;
	}
	notify_property_list_changed();
}

void FaceRig3D::set_shape_weights(const Dictionary &p_weights) {
	for (const Variant &key : p_weights.get_key_list()) {
		set_shape_weight_by_name(key, p_weights[key]);
	}
	notify_property_list_changed();
}

Dictionary FaceRig3D::get_shape_weights() const {
	Dictionary out;
	for (int i = 0; i < SHAPE_MAX; i++) {
		if (manual[i] != 0.0f) {
			out[FaceShapes::get_shape_name(i)] = manual[i];
		}
	}
	return out;
}

void FaceRig3D::set_viseme_weight(int p_viseme, float p_weight) {
	ERR_FAIL_INDEX(p_viseme, VISEME_MAX);
	viseme[p_viseme] = CLAMP(p_weight, 0.0f, 1.0f);
}

float FaceRig3D::get_viseme_weight(int p_viseme) const {
	ERR_FAIL_INDEX_V(p_viseme, VISEME_MAX, 0.0f);
	return viseme[p_viseme];
}

void FaceRig3D::clear_visemes() {
	for (int i = 0; i < VISEME_MAX; i++) {
		viseme[i] = 0.0f;
	}
}

void FaceRig3D::set_vowel_weights(const Dictionary &p_weights) {
	static const struct {
		const char *key;
		Viseme viseme;
	} vowels[] = { { "a", VISEME_AA }, { "i", VISEME_I }, { "u", VISEME_U }, { "e", VISEME_E }, { "o", VISEME_O } };
	for (const auto &v : vowels) {
		float weight = 0.0f;
		for (const Variant &key : p_weights.get_key_list()) {
			if (String(key).to_lower() == v.key) {
				weight = p_weights[key];
			}
		}
		viseme[v.viseme] = CLAMP(weight, 0.0f, 1.0f);
	}
}

void FaceRig3D::blink(float p_duration) {
	blink_length = p_duration > 0.0f ? p_duration : blink_duration;
	blink_progress = 0.0f;
}

void FaceRig3D::look_at_position(const Vector3 &p_world_position) {
	_ensure_scanned();
	const Vector3 d_world = p_world_position - _eye_origin_world();
	if (d_world.length_squared() < 1e-8f) {
		return;
	}
	const Vector3 d = _head_frame_basis().xform_inv(d_world);
	const Vector3 forward = facing == FACING_PLUS_Z ? Vector3(0, 0, 1) : Vector3(0, 0, -1);
	const Vector3 left = -forward.cross(Vector3(0, 1, 0));
	const float x_f = d.dot(forward);
	const float x_l = d.dot(left);
	gaze_degrees = Vector2(Math::rad_to_deg(Math::atan2(x_l, x_f)), Math::rad_to_deg(Math::atan2(d.y, Math::sqrt(x_f * x_f + x_l * x_l))));
}

// ---------------------------------------------------------------------------------------------------------------
// Gaze and bones

Basis FaceRig3D::_head_frame_basis() const {
	const Basis rig = get_global_transform().basis.orthonormalized();
	const Skeleton3D *skeleton = _get_skeleton();
	if (skeleton && head_bone >= 0 && skeleton->is_inside_tree()) {
		const Basis skeleton_world = skeleton->get_global_transform().basis.orthonormalized();
		const Basis pose = skeleton->get_bone_global_pose(head_bone).basis.orthonormalized();
		const Basis rest = skeleton->get_bone_global_rest(head_bone).basis.orthonormalized();
		return skeleton_world * pose * rest.inverse() * skeleton_world.inverse() * rig;
	}
	return rig;
}

Vector3 FaceRig3D::_eye_origin_world() const {
	const Skeleton3D *skeleton = _get_skeleton();
	if (skeleton && skeleton->is_inside_tree() && (left_eye_bone >= 0 || right_eye_bone >= 0)) {
		Vector3 sum;
		int n = 0;
		for (int bone : { left_eye_bone, right_eye_bone }) {
			if (bone >= 0) {
				sum += skeleton->get_bone_global_pose(bone).origin;
				n++;
			}
		}
		return skeleton->get_global_transform().xform(sum / (float)n);
	}
	return get_global_transform().xform(eye_origin_offset);
}

Vector2 FaceRig3D::_compute_gaze(float p_delta) {
	Vector2 target = gaze_degrees;
	if (!look_target.is_empty()) {
		if (const Node3D *node = Object::cast_to<Node3D>(get_node_or_null(look_target))) {
			if (node->is_inside_tree()) {
				const Vector3 d_world = node->get_global_position() - _eye_origin_world();
				if (d_world.length_squared() > 1e-8f) {
					const Vector3 d = _head_frame_basis().xform_inv(d_world);
					const Vector3 forward = facing == FACING_PLUS_Z ? Vector3(0, 0, 1) : Vector3(0, 0, -1);
					const Vector3 left = -forward.cross(Vector3(0, 1, 0));
					const float x_f = d.dot(forward);
					const float x_l = d.dot(left);
					const Vector2 aimed(Math::rad_to_deg(Math::atan2(x_l, x_f)), Math::rad_to_deg(Math::atan2(d.y, Math::sqrt(x_f * x_f + x_l * x_l))));
					target = gaze_degrees.lerp(aimed, CLAMP(look_weight, 0.0f, 1.0f));
				}
			}
		}
	}
	if (saccades && !Engine::get_singleton()->is_editor_hint()) {
		saccade_wait -= p_delta;
		if (saccade_wait <= 0.0f) {
			saccade_target = Vector2(Math::random(-1.2f, 1.2f), Math::random(-0.7f, 0.7f));
			saccade_wait = Math::random(0.4f, 1.6f);
		}
		saccade_now = saccade_now.lerp(saccade_target, 1.0f - Math::exp(-p_delta * 40.0f));
		target += saccade_now;
	}
	target.x = CLAMP(target.x, -gaze_limit.x, gaze_limit.x);
	target.y = CLAMP(target.y, -gaze_limit.y, gaze_limit.y);
	if (!gaze_started || p_delta <= 0.0f) {
		gaze_now = target;
		gaze_started = true;
	} else {
		gaze_now = gaze_now.lerp(target, 1.0f - Math::exp(-p_delta * 25.0f));
	}
	return gaze_now;
}

// p_delta_rig is a rotation in the character's frame (up is +Y, the front is the model facing). The bone turns by it
// relative to its rest pose, whatever the bone's own axes are.
void FaceRig3D::_rotate_bone(int p_bone, const Quaternion &p_delta_rig, Quaternion &r_applied) {
	Skeleton3D *skeleton = _get_skeleton();
	if (!skeleton || p_bone < 0) {
		return;
	}
	const Basis rig_world = get_global_transform().basis.orthonormalized();
	const Basis skeleton_world = skeleton->get_global_transform().basis.orthonormalized();
	const Basis to_model = skeleton_world.inverse() * rig_world;
	const Basis delta_model = to_model * Basis(p_delta_rig) * to_model.inverse();
	const int parent = skeleton->get_bone_parent(p_bone);
	const Basis parent_rest = parent >= 0 ? skeleton->get_bone_global_rest(parent).basis.orthonormalized() : Basis();
	const Basis delta_parent = parent_rest.inverse() * delta_model * parent_rest;
	const Quaternion result = (Quaternion(delta_parent) * skeleton->get_bone_rest(p_bone).basis.get_rotation_quaternion()).normalized();
	if (!bones_applied || !result.is_equal_approx(r_applied)) {
		skeleton->set_bone_pose_rotation(p_bone, result);
		r_applied = result;
	}
}

void FaceRig3D::_apply_bones(float p_yaw, float p_pitch, float p_jaw, bool p_eyes, bool p_jaw_bone) {
	const Vector3 forward = facing == FACING_PLUS_Z ? Vector3(0, 0, 1) : Vector3(0, 0, -1);
	const Vector3 right = forward.cross(Vector3(0, 1, 0));
	if (p_eyes) {
		const Quaternion eye = Quaternion(Vector3(0, 1, 0), Math::deg_to_rad(p_yaw)) * Quaternion(right, Math::deg_to_rad(p_pitch));
		_rotate_bone(left_eye_bone, eye, applied_left_eye);
		_rotate_bone(right_eye_bone, eye, applied_right_eye);
	}
	if (p_jaw_bone) {
		// The chin goes down: a turn about the character's right axis by a negative angle.
		_rotate_bone(jaw_bone, Quaternion(right, -Math::deg_to_rad(p_jaw * jaw_open_degrees)), applied_jaw);
	}
	bones_applied = true;
}

// ---------------------------------------------------------------------------------------------------------------
// The frame

void FaceRig3D::_evaluate(float p_delta) {
	_ensure_scanned();
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	const int slots = _slot_count();
	if ((int)smooth.size() != slots) {
		smooth.resize_initialized(slots);
	}
	expr_from.resize_initialized(slots);
	expr_to.resize_initialized(slots);

	// Layer 1 and 2: values set by hand or by animation tracks, plus the current expression.
	float eased = 1.0f;
	if (expr_duration > 0.0f) {
		expr_time += p_delta;
		const float t = CLAMP(expr_time / expr_duration, 0.0f, 1.0f);
		eased = t * t * (3.0f - 2.0f * t);
	}
	LocalVector<float> v;
	v.resize_initialized(slots);
	for (int s = 0; s < slots; s++) {
		v[s] = (s < SHAPE_MAX ? manual[s] : 0.0f) + Math::lerp(expr_from[s], expr_to[s], eased);
	}

	// Layer 3: gaze, lids that follow it, blinking.
	const bool eye_shapes = _eye_shapes_active();
	const bool eye_bones = _eye_bones_active();
	const Vector2 gaze = _compute_gaze(p_delta);
	const float yaw_n = gaze_limit.x > 0.0f ? gaze.x / gaze_limit.x : 0.0f;
	const float pitch_n = gaze_limit.y > 0.0f ? gaze.y / gaze_limit.y : 0.0f;
	if (eye_shapes) {
		// Looking to the character's left (yaw > 0) is "out" for the left eye and "in" for the right eye.
		v[yaw_n > 0.0f ? SHAPE_EYE_LOOK_OUT_LEFT : SHAPE_EYE_LOOK_IN_LEFT] += Math::abs(yaw_n);
		v[yaw_n > 0.0f ? SHAPE_EYE_LOOK_IN_RIGHT : SHAPE_EYE_LOOK_OUT_RIGHT] += Math::abs(yaw_n);
		v[pitch_n > 0.0f ? SHAPE_EYE_LOOK_UP_LEFT : SHAPE_EYE_LOOK_DOWN_LEFT] += Math::abs(pitch_n);
		v[pitch_n > 0.0f ? SHAPE_EYE_LOOK_UP_RIGHT : SHAPE_EYE_LOOK_DOWN_RIGHT] += Math::abs(pitch_n);
	}
	if (eye_mode != EYE_MODE_OFF && lid_follow > 0.0f && pitch_n < 0.0f) {
		// The upper lids go down with the eyes. A closed eye does not open because of it (max, not sum).
		const float lid = lid_follow * 0.5f * -pitch_n;
		v[SHAPE_EYE_BLINK_LEFT] = MAX(v[SHAPE_EYE_BLINK_LEFT], lid);
		v[SHAPE_EYE_BLINK_RIGHT] = MAX(v[SHAPE_EYE_BLINK_RIGHT], lid);
	}
	if (auto_blink && !in_editor && blink_progress < 0.0f) {
		blink_wait -= p_delta;
		if (blink_wait <= 0.0f) {
			blink(-1.0f);
			blink_wait = Math::random(MIN(blink_interval_min, blink_interval_max), MAX(blink_interval_min, blink_interval_max));
			if (Math::randf() < 0.1f) {
				blink_wait = 0.25f; // Now and then two in a row.
			}
		}
	}
	if (blink_progress >= 0.0f) {
		blink_progress += blink_length > 0.0f ? p_delta / blink_length : 1.0f;
		if (blink_progress >= 1.0f) {
			blink_progress = -1.0f;
		} else {
			// Quick close in the first 35 %, slower open.
			const float closing = 0.35f;
			float amount;
			if (blink_progress < closing) {
				const float t = blink_progress / closing;
				amount = t * t * (3.0f - 2.0f * t);
			} else {
				const float t = (blink_progress - closing) / (1.0f - closing);
				amount = 1.0f - t * t * (3.0f - 2.0f * t);
			}
			v[SHAPE_EYE_BLINK_LEFT] = MAX(v[SHAPE_EYE_BLINK_LEFT], amount);
			v[SHAPE_EYE_BLINK_RIGHT] = MAX(v[SHAPE_EYE_BLINK_RIGHT], amount);
		}
	}
	for (int s = 0; s < slots; s++) {
		v[s] = CLAMP(v[s], 0.0f, 1.0f);
	}

	// Visemes: a mesh with shapes of its own for them gets those, any other mesh gets the same mouth built from ARKit shapes.
	float fallback[SHAPE_MAX] = {};
	for (int i = 0; i < VISEME_MAX; i++) {
		if (viseme[i] > 0.0f) {
			for (const FaceShapes::ShapeWeight &sw : FaceShapes::get_viseme_shapes(i)) {
				fallback[sw.shape] += sw.weight * viseme[i];
			}
		}
	}

	// Smoothing.
	const float alpha = (smoothing > 0.0f && p_delta > 0.0f) ? 1.0f - Math::exp(-p_delta / smoothing) : 1.0f;
	for (int s = 0; s < slots; s++) {
		smooth[s] = Math::lerp(smooth[s], v[s], alpha);
	}
	for (int s = 0; s < SHAPE_MAX; s++) {
		smooth_viseme_fallback[s] = Math::lerp(smooth_viseme_fallback[s], CLAMP(fallback[s], 0.0f, 1.0f), alpha);
	}
	for (int i = 0; i < VISEME_MAX; i++) {
		smooth_viseme[i] = Math::lerp(smooth_viseme[i], viseme[i], alpha);
	}

	// Meshes.
	const bool jaw_shapes = _jaw_shapes_active();
	for (Target &t : targets) {
		MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(ObjectDB::get_instance(t.mesh_id));
		if (!mi) {
			continue;
		}
		if (mi->get_blend_shape_count() != t.blend_count) {
			scanned = false; // The mesh changed under us: look again next frame.
			return;
		}
		const bool direct_visemes = !t.viseme_links.is_empty();
		for (const Link &l : t.links) {
			if (l.slot == SHAPE_JAW_OPEN && !jaw_shapes) {
				continue;
			}
			float value = smooth[l.slot];
			if (l.slot < SHAPE_MAX && !direct_visemes) {
				value += smooth_viseme_fallback[l.slot];
			}
			value = CLAMP(value, 0.0f, 1.0f);
			if (Math::abs(value - t.applied[l.blend]) > 1e-4f) {
				mi->set_blend_shape_value(l.blend, value);
				t.applied[l.blend] = value;
			}
		}
		for (const Link &l : t.viseme_links) {
			const float value = smooth_viseme[l.slot];
			if (Math::abs(value - t.applied[l.blend]) > 1e-4f) {
				mi->set_blend_shape_value(l.blend, value);
				t.applied[l.blend] = value;
			}
		}
	}

	// Bones.
	const bool jaw_bone_on = _jaw_bone_active();
	if (eye_bones || jaw_bone_on) {
		_apply_bones(gaze.x, gaze.y, CLAMP(smooth[SHAPE_JAW_OPEN] + smooth_viseme_fallback[SHAPE_JAW_OPEN], 0.0f, 1.0f), eye_bones, jaw_bone_on);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Report

int FaceRig3D::get_matched_shape_count() const {
	bool found[SHAPE_MAX] = {};
	for (const Target &t : targets) {
		for (const Link &l : t.links) {
			if (l.slot < SHAPE_MAX) {
				found[l.slot] = true;
			}
		}
	}
	int n = 0;
	for (int i = 0; i < SHAPE_MAX; i++) {
		n += found[i] ? 1 : 0;
	}
	return n;
}

Dictionary FaceRig3D::get_report() const {
	const_cast<FaceRig3D *>(this)->_ensure_scanned();
	Dictionary report;
	Array mesh_list;
	bool found[SHAPE_MAX] = {};
	for (const Target &t : targets) {
		const MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(ObjectDB::get_instance(t.mesh_id));
		if (!mi) {
			continue;
		}
		Dictionary d;
		d["path"] = String(get_path_to(mi));
		d["blend_shapes"] = t.blend_count;
		d["matched"] = t.matched;
		d["viseme_shapes"] = (int)t.viseme_links.size();
		PackedStringArray unmatched;
		for (const String &n : t.unmatched_names) {
			unmatched.push_back(n);
		}
		d["unmatched"] = unmatched;
		mesh_list.push_back(d);
		for (const Link &l : t.links) {
			if (l.slot < SHAPE_MAX) {
				found[l.slot] = true;
			}
		}
	}
	PackedStringArray matched_shapes;
	PackedStringArray missing_shapes;
	for (int i = 0; i < SHAPE_MAX; i++) {
		(found[i] ? matched_shapes : missing_shapes).push_back(FaceShapes::get_shape_name(i));
	}
	const Skeleton3D *skeleton = _get_skeleton();
	report["meshes"] = mesh_list;
	report["matched_shapes"] = matched_shapes;
	report["missing_shapes"] = missing_shapes;
	report["skeleton"] = skeleton ? String(get_path_to(skeleton)) : String();
	report["left_eye_bone"] = (skeleton && left_eye_bone >= 0) ? skeleton->get_bone_name(left_eye_bone) : String();
	report["right_eye_bone"] = (skeleton && right_eye_bone >= 0) ? skeleton->get_bone_name(right_eye_bone) : String();
	report["jaw_bone"] = (skeleton && jaw_bone >= 0) ? skeleton->get_bone_name(jaw_bone) : String();
	report["eyes_driven_by"] = _eye_shapes_active() ? (_eye_bones_active() ? "shapes and bones" : "shapes") : (_eye_bones_active() ? "bones" : "nothing");
	report["jaw_driven_by"] = _jaw_shapes_active() ? (_jaw_bone_active() ? "shape and bone" : "shape") : (_jaw_bone_active() ? "bone" : "nothing");
	return report;
}

PackedStringArray FaceRig3D::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	if (is_inside_tree() && scanned && get_matched_shape_count() == 0) {
		warnings.push_back(RTR("No mesh with blend shapes named like the ARKit face shapes (for example jawOpen, eyeBlinkLeft) was found. Set Face Meshes or Search Root, or check the names with get_report()."));
	}
	return warnings;
}

// ---------------------------------------------------------------------------------------------------------------
// Properties

bool FaceRig3D::_set(const StringName &p_name, const Variant &p_value) {
	const String name = p_name;
	if (name.begins_with("shapes/")) {
		const int shape = FaceShapes::get_shape_by_name(name.substr(7));
		if (shape >= 0) {
			manual[shape] = CLAMP((float)p_value, 0.0f, 1.0f);
			return true;
		}
	}
	return false;
}

bool FaceRig3D::_get(const StringName &p_name, Variant &r_ret) const {
	const String name = p_name;
	if (name.begins_with("shapes/")) {
		const int shape = FaceShapes::get_shape_by_name(name.substr(7));
		if (shape >= 0) {
			r_ret = manual[shape];
			return true;
		}
	}
	return false;
}

void FaceRig3D::_get_property_list(List<PropertyInfo> *p_list) const {
	p_list->push_back(PropertyInfo(Variant::NIL, "Shapes", PROPERTY_HINT_NONE, "shapes/", PROPERTY_USAGE_GROUP));
	for (int i = 0; i < SHAPE_MAX; i++) {
		p_list->push_back(PropertyInfo(Variant::FLOAT, "shapes/" + FaceShapes::get_shape_name(i), PROPERTY_HINT_RANGE, "0,1,0.001"));
	}
}

bool FaceRig3D::_property_can_revert(const StringName &p_name) const {
	return String(p_name).begins_with("shapes/");
}

bool FaceRig3D::_property_get_revert(const StringName &p_name, Variant &r_property) const {
	if (String(p_name).begins_with("shapes/")) {
		r_property = 0.0f;
		return true;
	}
	return false;
}

void FaceRig3D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "expression") {
		p_property.hint = PROPERTY_HINT_ENUM_SUGGESTION;
		p_property.hint_string = String(",").join(get_expression_names());
	}
}

// Plain setters that also invalidate the scan when they change what it looks at.
#define FACE_RIG_SETGET(m_set, m_get, m_in_type, m_out_type, m_member, m_extra) \
	void FaceRig3D::m_set(m_in_type p_value) { \
		m_member = p_value; \
		m_extra \
	} \
	m_out_type FaceRig3D::m_get() const { \
		return m_member; \
	}

FACE_RIG_SETGET(set_auto_find_meshes, get_auto_find_meshes, bool, bool, auto_find_meshes, scanned = false;)
FACE_RIG_SETGET(set_search_root, get_search_root, const NodePath &, NodePath, search_root, scanned = false;)
FACE_RIG_SETGET(set_skeleton_path, get_skeleton_path, const NodePath &, NodePath, skeleton_path, scanned = false;)
FACE_RIG_SETGET(set_left_eye_bone, get_left_eye_bone, const String &, String, left_eye_bone_name, scanned = false;)
FACE_RIG_SETGET(set_right_eye_bone, get_right_eye_bone, const String &, String, right_eye_bone_name, scanned = false;)
FACE_RIG_SETGET(set_jaw_bone, get_jaw_bone, const String &, String, jaw_bone_name, scanned = false;)
FACE_RIG_SETGET(set_model_facing, get_model_facing, ModelFacing, FaceRig3D::ModelFacing, facing, )
FACE_RIG_SETGET(set_eye_mode, get_eye_mode, EyeMode, FaceRig3D::EyeMode, eye_mode, )
FACE_RIG_SETGET(set_jaw_mode, get_jaw_mode, JawMode, FaceRig3D::JawMode, jaw_mode, )
FACE_RIG_SETGET(set_look_target, get_look_target, const NodePath &, NodePath, look_target, )
FACE_RIG_SETGET(set_gaze_degrees, get_gaze_degrees, const Vector2 &, Vector2, gaze_degrees, )
FACE_RIG_SETGET(set_eye_origin_offset, get_eye_origin_offset, const Vector3 &, Vector3, eye_origin_offset, )
FACE_RIG_SETGET(set_saccades, get_saccades, bool, bool, saccades, )
FACE_RIG_SETGET(set_auto_blink, get_auto_blink, bool, bool, auto_blink, )

#undef FACE_RIG_SETGET

void FaceRig3D::set_face_meshes(const TypedArray<NodePath> &p_meshes) {
	face_meshes = p_meshes;
	scanned = false;
}

TypedArray<NodePath> FaceRig3D::get_face_meshes() const {
	return face_meshes;
}

void FaceRig3D::set_look_weight(float p_weight) {
	look_weight = CLAMP(p_weight, 0.0f, 1.0f);
}

float FaceRig3D::get_look_weight() const {
	return look_weight;
}

void FaceRig3D::set_gaze_limit(const Vector2 &p_limit) {
	gaze_limit = p_limit.max(Vector2(0.1f, 0.1f));
}

Vector2 FaceRig3D::get_gaze_limit() const {
	return gaze_limit;
}

void FaceRig3D::set_lid_follow(float p_amount) {
	lid_follow = CLAMP(p_amount, 0.0f, 1.0f);
}

float FaceRig3D::get_lid_follow() const {
	return lid_follow;
}

void FaceRig3D::set_jaw_open_degrees(float p_degrees) {
	jaw_open_degrees = CLAMP(p_degrees, 0.0f, 60.0f);
}

float FaceRig3D::get_jaw_open_degrees() const {
	return jaw_open_degrees;
}

void FaceRig3D::set_blink_interval_min(float p_seconds) {
	blink_interval_min = MAX(p_seconds, 0.1f);
}

float FaceRig3D::get_blink_interval_min() const {
	return blink_interval_min;
}

void FaceRig3D::set_blink_interval_max(float p_seconds) {
	blink_interval_max = MAX(p_seconds, 0.1f);
}

float FaceRig3D::get_blink_interval_max() const {
	return blink_interval_max;
}

void FaceRig3D::set_blink_duration(float p_seconds) {
	blink_duration = MAX(p_seconds, 0.02f);
}

float FaceRig3D::get_blink_duration() const {
	return blink_duration;
}

void FaceRig3D::set_smoothing(float p_seconds) {
	smoothing = MAX(p_seconds, 0.0f);
}

float FaceRig3D::get_smoothing() const {
	return smoothing;
}

// ---------------------------------------------------------------------------------------------------------------
// Static helpers

String FaceRig3D::get_shape_name(int p_shape) {
	return FaceShapes::get_shape_name(p_shape);
}

int FaceRig3D::find_shape(const String &p_name) {
	return FaceShapes::get_shape_by_name(p_name);
}

int FaceRig3D::match_shape_name(const String &p_mesh_shape_name) {
	return FaceShapes::match_shape(p_mesh_shape_name);
}

String FaceRig3D::get_viseme_name(int p_viseme) {
	return FaceShapes::get_viseme_name(p_viseme);
}

int FaceRig3D::match_viseme_name(const String &p_mesh_shape_name) {
	return FaceShapes::match_viseme(p_mesh_shape_name);
}

void FaceRig3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_face_meshes", "meshes"), &FaceRig3D::set_face_meshes);
	ClassDB::bind_method(D_METHOD("get_face_meshes"), &FaceRig3D::get_face_meshes);
	ClassDB::bind_method(D_METHOD("set_auto_find_meshes", "enabled"), &FaceRig3D::set_auto_find_meshes);
	ClassDB::bind_method(D_METHOD("get_auto_find_meshes"), &FaceRig3D::get_auto_find_meshes);
	ClassDB::bind_method(D_METHOD("set_search_root", "path"), &FaceRig3D::set_search_root);
	ClassDB::bind_method(D_METHOD("get_search_root"), &FaceRig3D::get_search_root);
	ClassDB::bind_method(D_METHOD("set_skeleton_path", "path"), &FaceRig3D::set_skeleton_path);
	ClassDB::bind_method(D_METHOD("get_skeleton_path"), &FaceRig3D::get_skeleton_path);
	ClassDB::bind_method(D_METHOD("set_left_eye_bone", "name"), &FaceRig3D::set_left_eye_bone);
	ClassDB::bind_method(D_METHOD("get_left_eye_bone"), &FaceRig3D::get_left_eye_bone);
	ClassDB::bind_method(D_METHOD("set_right_eye_bone", "name"), &FaceRig3D::set_right_eye_bone);
	ClassDB::bind_method(D_METHOD("get_right_eye_bone"), &FaceRig3D::get_right_eye_bone);
	ClassDB::bind_method(D_METHOD("set_jaw_bone", "name"), &FaceRig3D::set_jaw_bone);
	ClassDB::bind_method(D_METHOD("get_jaw_bone"), &FaceRig3D::get_jaw_bone);
	ClassDB::bind_method(D_METHOD("set_model_facing", "facing"), &FaceRig3D::set_model_facing);
	ClassDB::bind_method(D_METHOD("get_model_facing"), &FaceRig3D::get_model_facing);
	ClassDB::bind_method(D_METHOD("set_eye_mode", "mode"), &FaceRig3D::set_eye_mode);
	ClassDB::bind_method(D_METHOD("get_eye_mode"), &FaceRig3D::get_eye_mode);
	ClassDB::bind_method(D_METHOD("set_jaw_mode", "mode"), &FaceRig3D::set_jaw_mode);
	ClassDB::bind_method(D_METHOD("get_jaw_mode"), &FaceRig3D::get_jaw_mode);
	ClassDB::bind_method(D_METHOD("set_look_target", "path"), &FaceRig3D::set_look_target);
	ClassDB::bind_method(D_METHOD("get_look_target"), &FaceRig3D::get_look_target);
	ClassDB::bind_method(D_METHOD("set_look_weight", "weight"), &FaceRig3D::set_look_weight);
	ClassDB::bind_method(D_METHOD("get_look_weight"), &FaceRig3D::get_look_weight);
	ClassDB::bind_method(D_METHOD("set_gaze_degrees", "gaze"), &FaceRig3D::set_gaze_degrees);
	ClassDB::bind_method(D_METHOD("get_gaze_degrees"), &FaceRig3D::get_gaze_degrees);
	ClassDB::bind_method(D_METHOD("set_gaze_limit", "limit"), &FaceRig3D::set_gaze_limit);
	ClassDB::bind_method(D_METHOD("get_gaze_limit"), &FaceRig3D::get_gaze_limit);
	ClassDB::bind_method(D_METHOD("set_eye_origin_offset", "offset"), &FaceRig3D::set_eye_origin_offset);
	ClassDB::bind_method(D_METHOD("get_eye_origin_offset"), &FaceRig3D::get_eye_origin_offset);
	ClassDB::bind_method(D_METHOD("set_lid_follow", "amount"), &FaceRig3D::set_lid_follow);
	ClassDB::bind_method(D_METHOD("get_lid_follow"), &FaceRig3D::get_lid_follow);
	ClassDB::bind_method(D_METHOD("set_saccades", "enabled"), &FaceRig3D::set_saccades);
	ClassDB::bind_method(D_METHOD("get_saccades"), &FaceRig3D::get_saccades);
	ClassDB::bind_method(D_METHOD("set_jaw_open_degrees", "degrees"), &FaceRig3D::set_jaw_open_degrees);
	ClassDB::bind_method(D_METHOD("get_jaw_open_degrees"), &FaceRig3D::get_jaw_open_degrees);
	ClassDB::bind_method(D_METHOD("set_auto_blink", "enabled"), &FaceRig3D::set_auto_blink);
	ClassDB::bind_method(D_METHOD("get_auto_blink"), &FaceRig3D::get_auto_blink);
	ClassDB::bind_method(D_METHOD("set_blink_interval_min", "seconds"), &FaceRig3D::set_blink_interval_min);
	ClassDB::bind_method(D_METHOD("get_blink_interval_min"), &FaceRig3D::get_blink_interval_min);
	ClassDB::bind_method(D_METHOD("set_blink_interval_max", "seconds"), &FaceRig3D::set_blink_interval_max);
	ClassDB::bind_method(D_METHOD("get_blink_interval_max"), &FaceRig3D::get_blink_interval_max);
	ClassDB::bind_method(D_METHOD("set_blink_duration", "seconds"), &FaceRig3D::set_blink_duration);
	ClassDB::bind_method(D_METHOD("get_blink_duration"), &FaceRig3D::get_blink_duration);
	ClassDB::bind_method(D_METHOD("set_smoothing", "seconds"), &FaceRig3D::set_smoothing);
	ClassDB::bind_method(D_METHOD("get_smoothing"), &FaceRig3D::get_smoothing);
	ClassDB::bind_method(D_METHOD("set_expression", "name"), &FaceRig3D::set_expression);
	ClassDB::bind_method(D_METHOD("get_expression"), &FaceRig3D::get_expression);
	ClassDB::bind_method(D_METHOD("set_expression_weight", "weight"), &FaceRig3D::set_expression_weight);
	ClassDB::bind_method(D_METHOD("get_expression_weight"), &FaceRig3D::get_expression_weight);
	ClassDB::bind_method(D_METHOD("set_expressions", "expressions"), &FaceRig3D::set_expressions);
	ClassDB::bind_method(D_METHOD("get_expressions"), &FaceRig3D::get_expressions);

	ClassDB::bind_method(D_METHOD("set_shape_weight", "shape", "weight"), &FaceRig3D::set_shape_weight);
	ClassDB::bind_method(D_METHOD("get_shape_weight", "shape"), &FaceRig3D::get_shape_weight);
	ClassDB::bind_method(D_METHOD("set_shape_weight_by_name", "name", "weight"), &FaceRig3D::set_shape_weight_by_name);
	ClassDB::bind_method(D_METHOD("get_shape_weight_by_name", "name"), &FaceRig3D::get_shape_weight_by_name);
	ClassDB::bind_method(D_METHOD("reset_shapes"), &FaceRig3D::reset_shapes);
	ClassDB::bind_method(D_METHOD("set_shape_weights", "weights"), &FaceRig3D::set_shape_weights);
	ClassDB::bind_method(D_METHOD("get_shape_weights"), &FaceRig3D::get_shape_weights);
	ClassDB::bind_method(D_METHOD("blend_to_expression", "name", "weight", "duration"), &FaceRig3D::blend_to_expression, DEFVAL(1.0f), DEFVAL(0.25f));
	ClassDB::bind_method(D_METHOD("bake_expression_to_shapes", "name", "weight"), &FaceRig3D::bake_expression_to_shapes, DEFVAL(1.0f));
	ClassDB::bind_method(D_METHOD("get_expression_names"), &FaceRig3D::get_expression_names);
	ClassDB::bind_method(D_METHOD("set_viseme_weight", "viseme", "weight"), &FaceRig3D::set_viseme_weight);
	ClassDB::bind_method(D_METHOD("get_viseme_weight", "viseme"), &FaceRig3D::get_viseme_weight);
	ClassDB::bind_method(D_METHOD("clear_visemes"), &FaceRig3D::clear_visemes);
	ClassDB::bind_method(D_METHOD("set_vowel_weights", "weights"), &FaceRig3D::set_vowel_weights);
	ClassDB::bind_method(D_METHOD("blink", "duration"), &FaceRig3D::blink, DEFVAL(-1.0f));
	ClassDB::bind_method(D_METHOD("look_at_position", "world_position"), &FaceRig3D::look_at_position);
	ClassDB::bind_method(D_METHOD("refresh"), &FaceRig3D::refresh);
	ClassDB::bind_method(D_METHOD("get_report"), &FaceRig3D::get_report);
	ClassDB::bind_method(D_METHOD("get_matched_shape_count"), &FaceRig3D::get_matched_shape_count);

	ClassDB::bind_static_method("FaceRig3D", D_METHOD("get_shape_name", "shape"), &FaceRig3D::get_shape_name);
	ClassDB::bind_static_method("FaceRig3D", D_METHOD("find_shape", "name"), &FaceRig3D::find_shape);
	ClassDB::bind_static_method("FaceRig3D", D_METHOD("match_shape_name", "mesh_shape_name"), &FaceRig3D::match_shape_name);
	ClassDB::bind_static_method("FaceRig3D", D_METHOD("get_viseme_name", "viseme"), &FaceRig3D::get_viseme_name);
	ClassDB::bind_static_method("FaceRig3D", D_METHOD("match_viseme_name", "mesh_shape_name"), &FaceRig3D::match_viseme_name);

	ADD_GROUP("Meshes and Bones", "");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "face_meshes", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:%s", Variant::NODE_PATH, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "MeshInstance3D")), "set_face_meshes", "get_face_meshes");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_find_meshes"), "set_auto_find_meshes", "get_auto_find_meshes");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "search_root", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_search_root", "get_search_root");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "skeleton_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Skeleton3D"), "set_skeleton_path", "get_skeleton_path");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "left_eye_bone"), "set_left_eye_bone", "get_left_eye_bone");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "right_eye_bone"), "set_right_eye_bone", "get_right_eye_bone");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "jaw_bone"), "set_jaw_bone", "get_jaw_bone");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "model_facing", PROPERTY_HINT_ENUM, "Plus Z (glTF),Minus Z (Godot)"), "set_model_facing", "get_model_facing");

	ADD_GROUP("Expression", "");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "expression"), "set_expression", "get_expression");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "expression_weight", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_expression_weight", "get_expression_weight");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "expressions", PROPERTY_HINT_DICTIONARY_TYPE, "StringName;FaceExpression"), "set_expressions", "get_expressions");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothing", PROPERTY_HINT_RANGE, "0,1,0.005,or_greater,suffix:s"), "set_smoothing", "get_smoothing");

	ADD_GROUP("Eyes", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "eye_mode", PROPERTY_HINT_ENUM, "Auto,Shapes,Bones,Shapes and Bones,Off"), "set_eye_mode", "get_eye_mode");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "look_target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_look_target", "get_look_target");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_weight", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_look_weight", "get_look_weight");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gaze_degrees", PROPERTY_HINT_NONE, "suffix:°"), "set_gaze_degrees", "get_gaze_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gaze_limit", PROPERTY_HINT_NONE, "suffix:°"), "set_gaze_limit", "get_gaze_limit");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "eye_origin_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_eye_origin_offset", "get_eye_origin_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lid_follow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_lid_follow", "get_lid_follow");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "saccades"), "set_saccades", "get_saccades");

	ADD_GROUP("Jaw", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "jaw_mode", PROPERTY_HINT_ENUM, "Auto,Shape,Bone,Shape and Bone"), "set_jaw_mode", "get_jaw_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "jaw_open_degrees", PROPERTY_HINT_RANGE, "0,60,0.5,suffix:°"), "set_jaw_open_degrees", "get_jaw_open_degrees");

	ADD_GROUP("Blinking", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_blink"), "set_auto_blink", "get_auto_blink");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blink_interval_min", PROPERTY_HINT_RANGE, "0.1,20,0.1,or_greater,suffix:s"), "set_blink_interval_min", "get_blink_interval_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blink_interval_max", PROPERTY_HINT_RANGE, "0.1,20,0.1,or_greater,suffix:s"), "set_blink_interval_max", "get_blink_interval_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blink_duration", PROPERTY_HINT_RANGE, "0.05,1,0.01,or_greater,suffix:s"), "set_blink_duration", "get_blink_duration");
	ADD_GROUP("", "");

#define FACE_RIG_SHAPE_BIND(m_name, m_string) BIND_ENUM_CONSTANT(SHAPE_##m_name);
	FACE_SHAPE_LIST(FACE_RIG_SHAPE_BIND)
#undef FACE_RIG_SHAPE_BIND
	BIND_ENUM_CONSTANT(SHAPE_MAX);

	BIND_ENUM_CONSTANT(VISEME_SIL);
	BIND_ENUM_CONSTANT(VISEME_PP);
	BIND_ENUM_CONSTANT(VISEME_FF);
	BIND_ENUM_CONSTANT(VISEME_TH);
	BIND_ENUM_CONSTANT(VISEME_DD);
	BIND_ENUM_CONSTANT(VISEME_KK);
	BIND_ENUM_CONSTANT(VISEME_CH);
	BIND_ENUM_CONSTANT(VISEME_SS);
	BIND_ENUM_CONSTANT(VISEME_NN);
	BIND_ENUM_CONSTANT(VISEME_RR);
	BIND_ENUM_CONSTANT(VISEME_AA);
	BIND_ENUM_CONSTANT(VISEME_E);
	BIND_ENUM_CONSTANT(VISEME_I);
	BIND_ENUM_CONSTANT(VISEME_O);
	BIND_ENUM_CONSTANT(VISEME_U);
	BIND_ENUM_CONSTANT(VISEME_MAX);

	BIND_ENUM_CONSTANT(FACING_PLUS_Z);
	BIND_ENUM_CONSTANT(FACING_MINUS_Z);

	BIND_ENUM_CONSTANT(EYE_MODE_AUTO);
	BIND_ENUM_CONSTANT(EYE_MODE_SHAPES);
	BIND_ENUM_CONSTANT(EYE_MODE_BONES);
	BIND_ENUM_CONSTANT(EYE_MODE_BOTH);
	BIND_ENUM_CONSTANT(EYE_MODE_OFF);

	BIND_ENUM_CONSTANT(JAW_MODE_AUTO);
	BIND_ENUM_CONSTANT(JAW_MODE_SHAPES);
	BIND_ENUM_CONSTANT(JAW_MODE_BONE);
	BIND_ENUM_CONSTANT(JAW_MODE_BOTH);
}
