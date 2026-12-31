/**************************************************************************/
/*  unity_animation_converter.cpp                                         */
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

#include "unity_animation_converter.h"

#include "unity_2d_converter.h"
#include "unity_import_report.h"
#include "unity_project.h"

#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/animation/animation_blend_space_1d.h"
#include "scene/animation/animation_blend_space_2d.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"
#include "scene/gui/control.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/packed_scene.h"

// Unity spells the key of a blend tree's motions without the "re"; it is split here so spell checkers stay quiet.
// A 2D scale of exactly zero makes the node's transform impossible to invert (the engine reports "det == 0" whenever something inverts it): the
// importer keeps scene scales of zero as 0.0001 and animated scales are kept off zero the same way (invisible, and animated back later).
static real_t _nonzero_scale(real_t p_value) {
	return Math::abs(p_value) < 0.0001 ? (p_value < 0 ? -0.0001 : 0.0001) : p_value;
}

static const char *BLEND_CHILDREN_KEY = "m_Chi"
										"lds";

namespace {

bool _stepped(const Dictionary &p_key) {
	// Unity marks constant (stepped) keys with an infinite out slope.
	return String(p_key.get("outSlope", "")).to_lower().contains("inf");
}

String _node_prefix(const String &p_path) {
	return p_path.is_empty() ? String(".") : p_path;
}

Array _keys_of(const Variant &p_curve) {
	Variant keys = p_curve;
	if (keys.get_type() == Variant::DICTIONARY) {
		keys = Dictionary(keys).get("m_Curve", Array());
	}
	return keys.get_type() == Variant::ARRAY ? Array(keys) : Array();
}

struct ClipBuilder {
	Ref<Animation> anim;
	const Node *go = nullptr;
	bool is_3d = false;
	UnityPhysicsConverter::Host *host = nullptr;
	real_t max_time = 0;
	int skipped = 0;

	bool node_exists(const String &p_path) const {
		return p_path.is_empty() || go->get_node_or_null(NodePath(p_path)) != nullptr;
	}

	// Adds a value track with keys; p_values converts each key dictionary to the Godot value.
	template <typename F>
	void add_value_track(const String &p_node_path, const String &p_property, const Array &p_keys, bool p_discrete, F p_value) {
		if (p_keys.is_empty()) {
			return;
		}
		const int track = anim->add_track(Animation::TYPE_VALUE);
		anim->track_set_path(track, NodePath(_node_prefix(p_node_path) + ":" + p_property));
		bool stepped = p_discrete;
		for (int i = 0; i < p_keys.size(); i++) {
			Dictionary k = p_keys[i];
			const real_t t = UnityYAML::to_float(k.get("time", 0.0));
			max_time = MAX(max_time, t);
			stepped = stepped || _stepped(k);
			anim->track_insert_key(track, t, p_value(k));
		}
		anim->track_set_interpolation_type(track, stepped ? Animation::INTERPOLATION_NEAREST : Animation::INTERPOLATION_LINEAR);
		if (p_discrete) {
			anim->value_track_set_update_mode(track, Animation::UPDATE_DISCRETE);
		}
	}

	void unsupported(const String &p_what) {
		skipped++;
		UnityImportReport::count("animation:" + p_what);
	}
};

} // namespace

namespace {

Node *find_first_of_class(Node *p_node, const StringName &p_class) {
	if (p_node->is_class(p_class)) {
		return p_node;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *r = find_first_of_class(p_node->get_child(i), p_class);
		if (r) {
			return r;
		}
	}
	return nullptr;
}

// Unique-name paths ("%GeneralSkeleton:Hips") and paths of another model's skeleton are pointed at the skeleton of
// the character that plays the clip. Bones are matched by name, which is how Godot retargets humanoids after import.
void retarget_paths(Animation *p_anim, Node *p_source_root, const Node *p_go) {
	Skeleton3D *target = Object::cast_to<Skeleton3D>(find_first_of_class(const_cast<Node *>(p_go), "Skeleton3D"));
	Skeleton3D *source = Object::cast_to<Skeleton3D>(find_first_of_class(p_source_root, "Skeleton3D"));
	for (int i = 0; i < p_anim->get_track_count(); i++) {
		NodePath np = p_anim->track_get_path(i);
		if (np.get_subname_count() == 0) {
			continue; // Not a property of a bone; node tracks keep their path.
		}
		const String node_part = String(np.get_concatenated_names());
		const bool names_skeleton = node_part.begins_with("%") || (source && node_part == String(p_source_root->get_path_to(source)));
		if (!names_skeleton || !target) {
			continue;
		}
		const String bone = String(np.get_concatenated_subnames());
		p_anim->track_set_path(i, NodePath(String(p_go->get_path_to(target)) + ":" + bone));
	}
}

} // namespace

Ref<Animation> UnityAnimationConverter::clip_from_model(const String &p_path, int64_t p_file_id, const Node *p_go, UnityPhysicsConverter::Host *p_host) {
	Ref<PackedScene> model = ResourceLoader::load(p_path, "PackedScene");
	if (model.is_null()) {
		if (p_host) {
			p_host->warn("Model with animation clips could not be loaded (not imported yet?): " + UnityImportReport::mark(p_path.get_file()));
		}
		return Ref<Animation>();
	}
	Node *inst = model->instantiate();
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(find_first_of_class(inst, "AnimationPlayer"));
	Ref<Animation> result;
	if (player) {
		const String wanted = UnityProject::get_sub_asset_name(p_path, p_file_id);
		LocalVector<StringName> names;
		player->get_animation_list(&names);
		StringName pick;
		for (const StringName &n : names) {
			if (String(n) == wanted) {
				pick = n;
			}
		}
		if (pick == StringName()) {
			// Unity names a clip like the take; imported names may carry a prefix or suffix. Else the only real clip is used.
			Vector<StringName> real;
			for (const StringName &n : names) {
				if (String(n) != "RESET") {
					real.push_back(n);
					if (!wanted.is_empty() && String(n).contains(wanted)) {
						pick = n;
					}
				}
			}
			if (pick == StringName() && real.size() == 1) {
				pick = real[0];
			}
		}
		if (pick != StringName()) {
			result = player->get_animation(pick)->duplicate(true);
			retarget_paths(result.ptr(), inst, p_go);
			// Loop flag of the clip as set in the model's import settings.
			const Dictionary meta = UnityProject::get_meta(p_path);
			Dictionary importer = meta.get("ModelImporter", Dictionary());
			Dictionary animations = importer.get("animations", Dictionary());
			Array ranges = animations.get("clipAnimations", Array());
			for (int i = 0; i < ranges.size(); i++) {
				Dictionary c = ranges[i];
				if (String(c.get("name", "")) == wanted && UnityYAML::to_int(c.get("loopTime", 0)) != 0) {
					result->set_loop_mode(Animation::LOOP_LINEAR);
				}
			}
			UnityImportReport::count("animation:clip taken from a model file (bone tracks)");
		} else if (p_host) {
			p_host->warn("Clip '" + wanted + "' was not found in " + UnityImportReport::mark(p_path.get_file()) + ".");
		}
	} else if (p_host) {
		p_host->warn("The model has no animation clips: " + UnityImportReport::mark(p_path.get_file()));
	}
	memdelete(inst);
	return result;
}

Ref<Animation> UnityAnimationConverter::convert_clip(const String &p_path, const Node *p_go, UnityPhysicsConverter::Host *p_host) {
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(p_path, docs) != OK) {
		if (p_host) {
			p_host->warn("Animation clip could not be read: " + p_path);
		}
		return Ref<Animation>();
	}
	const UnityYAML::Document *clip = nullptr;
	for (const UnityYAML::Document &d : docs) {
		if (d.type_name == "AnimationClip") {
			clip = &d;
			break;
		}
	}
	if (!clip) {
		return Ref<Animation>();
	}
	ClipBuilder b;
	b.anim.instantiate();
	b.go = p_go;
	b.is_3d = Object::cast_to<Node3D>(p_go) != nullptr;
	b.host = p_host;
	const Dictionary &d = clip->data;

	auto vec3 = [](const Dictionary &p_key) { return UnityYAML::to_vector3(p_key.get("value", Variant())); };

	// Transform curves.
	Array list;
	if (b.is_3d) {
		// Unity's left-handed Z axis is mirrored: positions (x, y, -z), rotations (-x, -y, z, w).
		auto mirror_q = [](const Quaternion &p_q) { return Quaternion(-p_q.x, -p_q.y, p_q.z, p_q.w); };
		list = d.get("m_PositionCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node or bone");
				continue;
			}
			b.add_value_track(path, "position", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { Vector3 v = vec3(k); return Variant(Vector3(v.x, v.y, -v.z)); });
		}
		list = d.get("m_EulerCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node or bone");
				continue;
			}
			b.add_value_track(path, "quaternion", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) {
				const Vector3 v = vec3(k);
				// Unity applies z, then x, then y.
				const Quaternion q = Quaternion(Vector3(0, 1, 0), Math::deg_to_rad(v.y)) * Quaternion(Vector3(1, 0, 0), Math::deg_to_rad(v.x)) * Quaternion(Vector3(0, 0, 1), Math::deg_to_rad(v.z));
				return Variant(mirror_q(q));
			});
		}
		list = d.get("m_RotationCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node or bone");
				continue;
			}
			b.add_value_track(path, "quaternion", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { return Variant(mirror_q(UnityYAML::to_quaternion(k.get("value", Variant()))).normalized()); });
		}
		list = d.get("m_ScaleCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node or bone");
				continue;
			}
			b.add_value_track(path, "scale", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { return Variant(vec3(k)); });
		}
	} else {
		list = d.get("m_PositionCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node");
				continue;
			}
			b.add_value_track(path, "position", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { Vector3 v = vec3(k); return Variant(Vector2(v.x, -v.y) * Unity2DConverter::PIXELS_PER_UNIT); });
		}
		list = d.get("m_EulerCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node");
				continue;
			}
			b.add_value_track(path, "rotation", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { return Variant(-Math::deg_to_rad(vec3(k).z)); });
		}
		list = d.get("m_RotationCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node");
				continue;
			}
			b.add_value_track(path, "rotation", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) {
				Quaternion q = UnityYAML::to_quaternion(k.get("value", Variant()));
				return Variant(-2.0 * Math::atan2((double)q.z, (double)q.w));
			});
		}
		list = d.get("m_ScaleCurves", Array());
		for (int i = 0; i < list.size(); i++) {
			Dictionary e = list[i];
			const String path = e.get("path", "");
			if (!b.node_exists(path)) {
				b.unsupported("curve of a missing node");
				continue;
			}
			const bool keep_off_zero = !Object::cast_to<Control>(path.is_empty() ? p_go : p_go->get_node_or_null(NodePath(path)));
			b.add_value_track(path, "scale", _keys_of(e.get("curve", Variant())), false, [&](const Dictionary &k) { Vector3 v = vec3(k); return Variant(keep_off_zero ? Vector2(_nonzero_scale(v.x), _nonzero_scale(v.y)) : Vector2(v.x, v.y)); });
		}
	}

	// Single value curves (properties of components).
	list = d.get("m_FloatCurves", Array());
	for (int i = 0; i < list.size(); i++) {
		Dictionary e = list[i];
		const String path = e.get("path", "");
		const String attr = e.get("attribute", "");
		int class_id = (int)UnityYAML::to_int(e.get("classID", 0));
		if (class_id == 224 && (attr.begins_with("m_LocalScale.") || attr.begins_with("localEulerAnglesRaw.") || attr.begins_with("m_LocalEulerAnglesHint."))) {
			class_id = 4; // The RectTransform of a UI object scales and rotates like a Transform.
		}
		const Array keys = _keys_of(e.get("curve", Variant()));
		auto value = [](const Dictionary &k) { return UnityYAML::to_float(k.get("value", 0.0)); };
		const String sprite_path = path.is_empty() ? String("Sprite") : path + "/Sprite";
		if (!b.node_exists(path)) {
			b.unsupported("curve of a missing node");
		} else if (b.is_3d && class_id == 4 && (attr.begins_with("m_LocalPosition.") || attr.begins_with("m_LocalScale.") || attr.begins_with("localEulerAnglesRaw.") || attr.begins_with("m_LocalEulerAnglesHint."))) {
			// One axis of a transform; the Z axis is mirrored (position z negated, rotation x and y negated).
			const String axis = attr.right(1);
			if (attr.begins_with("m_LocalPosition.")) {
				const real_t sign = axis == "z" ? -1.0 : 1.0;
				b.add_value_track(path, "position:" + axis, keys, false, [&](const Dictionary &k) { return Variant(sign * value(k)); });
			} else if (attr.begins_with("m_LocalScale.")) {
				b.add_value_track(path, "scale:" + axis, keys, false, [&](const Dictionary &k) { return Variant(value(k)); });
			} else {
				const real_t sign = axis == "z" ? 1.0 : -1.0;
				b.add_value_track(path, "rotation:" + axis, keys, false, [&](const Dictionary &k) { return Variant(sign * Math::deg_to_rad(value(k))); });
			}
		} else if (b.is_3d && class_id == 1 && attr == "m_IsActive") {
			b.add_value_track(path, "visible", keys, true, [&](const Dictionary &k) { return Variant(value(k) != 0); });
		} else if (b.is_3d) {
			b.unsupported(vformat("curve of class %d (3D)", class_id));
		} else if (class_id == 4 && (attr == "m_LocalPosition.x" || attr == "m_LocalPosition.y")) {
			const real_t sign = attr.ends_with("y") ? -1.0 : 1.0;
			b.add_value_track(path, String("position:") + attr.right(1), keys, false, [&](const Dictionary &k) { return Variant(sign * value(k) * Unity2DConverter::PIXELS_PER_UNIT); });
		} else if (class_id == 4 && (attr == "localEulerAnglesRaw.z" || attr == "m_LocalEulerAnglesHint.z")) {
			b.add_value_track(path, "rotation", keys, false, [&](const Dictionary &k) { return Variant(-Math::deg_to_rad(value(k))); });
		} else if (class_id == 4 && (attr == "m_LocalScale.x" || attr == "m_LocalScale.y")) {
			const bool keep_off_zero = !Object::cast_to<Control>(path.is_empty() ? p_go : p_go->get_node_or_null(NodePath(path)));
			b.add_value_track(path, String("scale:") + attr.right(1), keys, false, [&](const Dictionary &k) { return Variant(keep_off_zero ? _nonzero_scale(value(k)) : (real_t)value(k)); });
		} else if (class_id == 4 && attr == "m_LocalScale.z") {
			// 2D and UI objects have no depth scale: nothing to animate.
		} else if (class_id == 225 && attr == "m_Alpha") {
			// CanvasGroup: its alpha is the modulate of the node (the group's children inherit it).
			b.add_value_track(path, "modulate:a", keys, false, [&](const Dictionary &k) { return Variant(value(k)); });
		} else if (class_id == 1 && attr == "m_IsActive") {
			b.add_value_track(path, "visible", keys, true, [&](const Dictionary &k) { return Variant(value(k) != 0); });
		} else if (class_id == 212 && b.node_exists(sprite_path)) {
			if (attr == "m_Enabled") {
				b.add_value_track(sprite_path, "visible", keys, true, [&](const Dictionary &k) { return Variant(value(k) != 0); });
			} else if (attr == "m_FlipX" || attr == "m_FlipY") {
				b.add_value_track(sprite_path, attr == "m_FlipX" ? "flip_h" : "flip_v", keys, true, [&](const Dictionary &k) { return Variant(value(k) != 0); });
			} else if (attr == "m_SortingOrder") {
				CanvasItem *item = Object::cast_to<CanvasItem>(p_go->get_node_or_null(NodePath(sprite_path)));
				const bool layered = item && item->get_sorting_layer() != StringName();
				b.add_value_track(sprite_path, layered ? "order_in_layer" : "z_index", keys, true, [&](const Dictionary &k) { return Variant((int)Math::round(value(k))); });
			} else if (attr.begins_with("m_Color.") && attr.length() == 9) {
				b.add_value_track(sprite_path, String("modulate:") + attr.right(1), keys, false, [&](const Dictionary &k) { return Variant(value(k)); });
			} else {
				b.unsupported("curve of the SpriteRenderer property " + attr);
			}
		} else if (class_id == 114) {
			// A field of a script (the sprite picks come from animated fields): the track writes a value on the node, the compat layer
			// copies it into the script's field before LateUpdate.
			Node *target = path.is_empty() ? const_cast<Node *>(p_go) : p_go->get_node_or_null(NodePath(path));
			if (target) {
				PackedStringArray names = target->get_meta("unity_animated_fields", PackedStringArray());
				if (!names.has(attr)) {
					names.push_back(attr);
					target->set_meta("unity_animated_fields", names);
				}
				// A dotted name (m_Color.r) is a part of a struct field: the meta name has no dot, the compat layer splits the name again.
				const String meta_key = "unity_field_" + attr.replace(".", "_");
				if (!target->has_meta(meta_key)) {
					target->set_meta(meta_key, 0.0);
				}
				b.add_value_track(path, "metadata/" + meta_key, keys, false, [&](const Dictionary &k) { return Variant((double)value(k)); });
			}
		} else {
			b.unsupported(vformat("curve of class %d (%s)", class_id, attr));
		}
	}

	// Sprite swaps.
	list = d.get("m_PPtrCurves", Array());
	for (int i = 0; i < list.size(); i++) {
		Dictionary e = list[i];
		const String path = e.get("path", "");
		const String attr = e.get("attribute", "");
		const String sprite_path = path.is_empty() ? String("Sprite") : path + "/Sprite";
		if (attr != "m_Sprite" || !b.node_exists(sprite_path) || !Object::cast_to<Sprite2D>(p_go->get_node_or_null(NodePath(sprite_path)))) {
			b.unsupported("object reference curve " + (attr == "m_Sprite" ? String("on a missing sprite node") : String("(not a sprite)")));
			continue;
		}
		const Array keys = _keys_of(e.get("curve", Variant()));
		HashMap<String, Unity2DConverter::SpriteInfo> infos;
		bool offsets_differ = false;
		Vector2 first_offset;
		for (int k = 0; k < keys.size(); k++) {
			Dictionary key = keys[k];
			Variant ref = key.get("value", Variant());
			const String id = String(Dictionary(ref).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(ref).get("fileID", 0)));
			if (!infos.has(id)) {
				infos[id] = Unity2DConverter::resolve_sprite(ref, p_host);
			}
			const Unity2DConverter::SpriteInfo &si = infos[id];
			const Vector2 off = Vector2((0.5 - si.pivot.x) * si.rect.size.x, (si.pivot.y - 0.5) * si.rect.size.y);
			if (k == 0) {
				first_offset = off;
			} else if (!off.is_equal_approx(first_offset)) {
				offsets_differ = true;
			}
		}
		b.add_value_track(sprite_path, "texture", keys, true, [&](const Dictionary &k) {
			Variant ref = k.get("value", Variant());
			const String id = String(Dictionary(ref).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(ref).get("fileID", 0)));
			return Variant(Unity2DConverter::sprite_texture(infos[id]));
		});
		if (offsets_differ) {
			b.add_value_track(sprite_path, "offset", keys, true, [&](const Dictionary &k) {
				Variant ref = k.get("value", Variant());
				const String id = String(Dictionary(ref).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(ref).get("fileID", 0)));
				const Unity2DConverter::SpriteInfo &si = infos[id];
				return Variant(Vector2((0.5 - si.pivot.x) * si.rect.size.x, (si.pivot.y - 0.5) * si.rect.size.y));
			});
		}
	}

	// Events become calls of UnityAnimationEvents.fire() on a child of the Animator's object; the compat layer, which knows the scripts, passes
	// them on to the methods of that name (Unity: all scripts of the object, with the int, float or string parameter of the event).
	Array events = d.get("m_Events", Array());
	if (!events.is_empty()) {
		NodePath event_target(".");
		if (p_go && ClassDB::class_exists("UnityAnimationEvents")) {
			Node *relay = const_cast<Node *>(p_go)->get_node_or_null(NodePath("UnityAnimationEvents"));
			if (!relay) {
				relay = Object::cast_to<Node>(ClassDB::instantiate("UnityAnimationEvents"));
				if (relay) {
					relay->set_name("UnityAnimationEvents");
					const_cast<Node *>(p_go)->add_child(relay, true);
				}
			}
			if (relay) {
				event_target = NodePath("UnityAnimationEvents");
			}
		}
		const bool relayed = event_target != NodePath(".");
		const int track = b.anim->add_track(Animation::TYPE_METHOD);
		b.anim->track_set_path(track, event_target);
		for (int i = 0; i < events.size(); i++) {
			Dictionary ev = events[i];
			Dictionary call;
			Array args;
			if (relayed) {
				call["method"] = StringName("fire");
				args.push_back(String(ev.get("functionName", "")));
				args.push_back((int)UnityYAML::to_int(ev.get("intParameter", 0)));
				args.push_back((double)UnityYAML::to_float(ev.get("floatParameter", 0.0)));
				args.push_back(String(ev.get("data", "")));
			} else {
				call["method"] = StringName(String(ev.get("functionName", "")));
			}
			call["args"] = args;
			const real_t t = UnityYAML::to_float(ev.get("time", 0.0));
			b.max_time = MAX(b.max_time, t);
			b.anim->track_insert_key(track, t, call);
		}
		UnityImportReport::count("animation:event", events.size());
	}

	Dictionary settings = d.get("m_AnimationClipSettings", Dictionary());
	const real_t stop = UnityYAML::to_float(settings.get("m_StopTime", 0.0));
	b.anim->set_length(MAX(stop, b.max_time) > 0 ? MAX(stop, b.max_time) : 0.1);
	b.anim->set_loop_mode(UnityYAML::to_int(settings.get("m_LoopTime", 0)) != 0 ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
	{
		// A clip that has curves in Unity but no track here: the keys the converter reads did not match the file.
		int listed = 0;
		for (const char *key : { "m_PositionCurves", "m_RotationCurves", "m_ScaleCurves", "m_EulerCurves", "m_FloatCurves", "m_PPtrCurves" }) {
			listed += Array(d.get(key, Array())).size();
		}
		if (listed > 0 && b.anim->get_track_count() == 0) {
			UnityImportReport::count("warning:animation clip with " + itos(listed) + " curves became a clip without tracks");
		}
	}
	if (b.skipped > 0 && p_host) {
		p_host->warn(vformat("Animation clip %s: %d curve(s) could not be converted.", UnityImportReport::mark(p_path.get_file()), b.skipped));
	}
	return b.anim;
}

String UnityAnimationConverter::variable_name(const String &p_name) {
	// Same rule as AnimatorVariables::sanitize() in the unity_api module.
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (i > 0 && c >= '0' && c <= '9');
		out += ok ? String::chr(c) : String("_");
	}
	return out.is_empty() ? String("_") : out;
}

String UnityAnimationConverter::condition_expression(const Array &p_conditions) {
	Vector<String> parts;
	for (int i = 0; i < p_conditions.size(); i++) {
		Dictionary c = p_conditions[i];
		const String param = variable_name(String(c.get("m_ConditionEvent", "")));
		if (String(c.get("m_ConditionEvent", "")).is_empty()) {
			continue;
		}
		const double threshold = UnityYAML::to_float(c.get("m_EventTreshold", 0.0));
		switch ((int)UnityYAML::to_int(c.get("m_ConditionMode", 1))) {
			case 1:
				parts.push_back(param);
				break;
			case 2:
				parts.push_back("not " + param);
				break;
			case 3:
				parts.push_back(param + " > " + String::num(threshold));
				break;
			case 4:
				parts.push_back(param + " < " + String::num(threshold));
				break;
			case 6:
				parts.push_back(param + " == " + String::num(threshold));
				break;
			case 7:
				parts.push_back(param + " != " + String::num(threshold));
				break;
			default:
				break;
		}
	}
	String out;
	for (int i = 0; i < parts.size(); i++) {
		out += String(i ? " and " : "") + parts[i];
	}
	return out;
}

namespace {

struct ControllerBuilder {
	UnityPhysicsConverter::Host *host = nullptr;
	Node *go = nullptr;
	HashMap<int64_t, const UnityYAML::Document *> docs;
	Ref<AnimationLibrary> library;
	HashMap<String, Ref<Animation>> clips; // By file path.
	HashMap<String, int> used_names;
	// Godot state name -> the name Unity shows (only where they differ), for the base layer.
	Dictionary state_renames;
	HashMap<int64_t, StringName> state_names;
	HashMap<int64_t, StringName> machine_entry; // Sub state machine file id to its default state.
	HashMap<int64_t, int64_t> machine_default;
	Vector<StringName> all_states;
	HashSet<StringName> layer_anims; // The clips of the layer being built (its filter).
	int total_states = 0; // Over all layers (all_states is per layer).
	int states_without_motion = 0;
	HashMap<StringName, real_t> state_length;
	Dictionary blend_parameters;
	Array blend_targets; // {path, x, y}: tree parameters that follow the Animator parameters of a blend tree.
	String layer_prefix; // "Layer<n>/" when the controller has more than one layer (the layers sit in a blend tree).
	LocalVector<UnityYAML::Document> mask_docs;
	int approximations = 0;
	HashMap<String, Variant> clip_overrides; // "guid:fileID" of an original clip to the clip of an Animator Override Controller.
	int clips_listed = 0, clips_converted = 0;

	const UnityYAML::Document *doc_of(const Variant &p_ref) const {
		if (p_ref.get_type() != Variant::DICTIONARY) {
			return nullptr;
		}
		const int64_t id = UnityYAML::to_int(Dictionary(p_ref).get("fileID", 0));
		const UnityYAML::Document *const *d = docs.getptr(id);
		return d ? *d : nullptr;
	}

	String unique_name(const String &p_base) {
		int &n = used_names[p_base];
		n++;
		return n == 1 ? p_base : vformat("%s_%d", p_base, n);
	}

	// A state without a usable clip (an empty state, a clip that is missing) plays an empty animation: an animation node without an
	// animation makes the whole tree invalid while it is blended in, and nothing of any layer is applied then.
	Ref<AnimationNodeAnimation> clip_node(const Variant &p_original_ref) {
		Ref<AnimationNodeAnimation> node = clip_node_inner(p_original_ref);
		if (node->get_animation() == StringName()) {
			const StringName empty_name("UnityEmptyClip");
			if (!library->has_animation(empty_name)) {
				Ref<Animation> empty;
				empty.instantiate();
				empty->set_length(1.0);
				empty->set_loop_mode(Animation::LOOP_LINEAR);
				library->add_animation(empty_name, empty);
			}
			node->set_animation(empty_name);
		}
		return node;
	}

	Ref<AnimationNodeAnimation> clip_node_inner(const Variant &p_original_ref) {
		Ref<AnimationNodeAnimation> node;
		node.instantiate();
		if (p_original_ref.get_type() != Variant::DICTIONARY) {
			return node;
		}
		Variant p_motion_ref = p_original_ref;
		const String original_key = String(Dictionary(p_original_ref).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(p_original_ref).get("fileID", 0)));
		if (clip_overrides.has(original_key)) {
			p_motion_ref = clip_overrides[original_key];
			if (p_motion_ref.get_type() != Variant::DICTIONARY) {
				return node; // The override leaves the state without a clip.
			}
		}
		clips_listed++;
		const String guid = Dictionary(p_motion_ref).get("guid", "");
		const String path = guid.is_empty() ? String() : Unity2DConverter::path_for_guid(guid);
		if (path.is_empty()) {
			return node;
		}
		const String ext = path.get_extension().to_lower();
		const bool from_model = ext == "fbx" || ext == "gltf" || ext == "glb" || ext == "dae" || ext == "obj" || ext == "blend";
		if (ext != "anim" && !from_model) {
			UnityImportReport::count("animation:clip in an unsupported file type");
			return node;
		}
		const int64_t clip_id = UnityYAML::to_int(Dictionary(p_motion_ref).get("fileID", 0));
		const String clip_key = from_model ? path + ":" + itos(clip_id) : path;
		if (!clips.has(clip_key)) {
			Ref<Animation> a = from_model ? UnityAnimationConverter::clip_from_model(path, clip_id, go, host) : UnityAnimationConverter::convert_clip(path, go, host);
			if (a.is_valid()) {
				String name = path.get_file().get_basename();
				if (from_model) {
					const String clip_name = UnityProject::get_sub_asset_name(path, clip_id);
					name = clip_name.is_empty() ? name : clip_name;
				}
				name = unique_name("clip:" + name).substr(5);
				library->add_animation(name, a);
				a->set_meta("_unity_name", name);
			}
			clips[clip_key] = a;
		}
		Ref<Animation> a = clips[clip_key];
		if (a.is_valid()) {
			clips_converted++;
			node->set_animation(StringName(String(a->get_meta("_unity_name", ""))));
			layer_anims.insert(StringName(String(a->get_meta("_unity_name", ""))));
		}
		return node;
	}

	Ref<AnimationRootNode> motion_node(const Variant &p_motion_ref, const String &p_state, real_t &r_length) {
		const UnityYAML::Document *tree = doc_of(p_motion_ref);
		if (tree && tree->type_name == "BlendTree") {
			return blend_tree_node(*tree, p_state);
		}
		Ref<AnimationNodeAnimation> n = clip_node(p_motion_ref);
		if (n->get_animation() != StringName() && library->has_animation(n->get_animation())) {
			r_length = library->get_animation(n->get_animation())->get_length();
		}
		return n;
	}

	Ref<AnimationRootNode> blend_tree_node(const UnityYAML::Document &p_tree, const String &p_state) {
		const int type = (int)UnityYAML::to_int(p_tree.data.get("m_BlendType", 0));
		Array children = p_tree.data.get(BLEND_CHILDREN_KEY, Array());
		const String param = p_tree.data.get("m_BlendParameter", "");
		const String param_y = p_tree.data.get("m_BlendParameterY", "");
		if (type == 0) {
			Ref<AnimationNodeBlendSpace1D> bs;
			bs.instantiate();
			real_t lo = 0, hi = 0;
			for (int i = 0; i < children.size(); i++) {
				Dictionary c = children[i];
				const real_t th = UnityYAML::to_float(c.get("m_Threshold", 0.0));
				lo = i == 0 ? th : MIN(lo, th);
				hi = i == 0 ? th : MAX(hi, th);
				Ref<AnimationNodeAnimation> n = clip_node(c.get("m_Motion", Variant()));
				bs->add_blend_point(n, th, -1, StringName(vformat("point_%d", i)));
			}
			if (children.size() > 0 && hi > lo) {
				bs->set_min_space(lo);
				bs->set_max_space(hi);
			}
			blend_parameters[p_state] = param;
			{
				Dictionary target;
				target["path"] = "parameters/" + layer_prefix + p_state + "/blend_position";
				target["x"] = param;
				target["y"] = "";
				blend_targets.push_back(target);
			}
			return bs;
		}
		if (type == 1 || type == 2 || type == 3) {
			Ref<AnimationNodeBlendSpace2D> bs;
			bs.instantiate();
			Vector2 lo, hi;
			for (int i = 0; i < children.size(); i++) {
				Dictionary c = children[i];
				const Vector2 pos = UnityYAML::to_vector2(c.get("m_Position", Variant()));
				if (i == 0) {
					lo = hi = pos;
				} else {
					lo = lo.min(pos);
					hi = hi.max(pos);
				}
				bs->add_blend_point(clip_node(c.get("m_Motion", Variant())), pos, -1, StringName(vformat("point_%d", i)));
			}
			if (children.size() > 0 && hi.x > lo.x && hi.y > lo.y) {
				bs->set_min_space(lo);
				bs->set_max_space(hi);
			}
			Dictionary names;
			names["x"] = param;
			names["y"] = param_y;
			blend_parameters[p_state] = names;
			{
				Dictionary target;
				target["path"] = "parameters/" + layer_prefix + p_state + "/blend_position";
				target["x"] = param;
				target["y"] = param_y;
				blend_targets.push_back(target);
			}
			if (type != 1) {
				approximations++;
				UnityImportReport::count("animation:2D blend tree freeform type approximated by a blend space");
			}
			return bs;
		}
		// Direct blend trees and nested trees: the first clip stands in.
		UnityImportReport::count("animation:direct blend tree (first clip used)");
		// (with no children it still needs the empty animation: a node without one invalidates the tree)
		return clip_node(children.is_empty() ? Variant() : Dictionary(children[0]).get("m_Motion", Variant()));
	}
};

} // namespace

static void _collect_players(Node *p_node, LocalVector<AnimationPlayer *> &r_players) {
	if (AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(p_node)) {
		r_players.push_back(ap);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_players(p_node->get_child(i), r_players);
	}
}

void UnityAnimationConverter::add_reset_animations(Node *p_root) {
	if (!p_root) {
		return;
	}
	LocalVector<AnimationPlayer *> players;
	_collect_players(p_root, players);
	int added = 0;
	for (AnimationPlayer *player : players) {
		Ref<AnimationLibrary> lib = player->get_animation_library(StringName());
		Node *root = player->get_node_or_null(player->get_root_node());
		if (lib.is_null() || !root || lib->has_animation(SNAME("RESET"))) {
			continue;
		}
		Ref<Animation> reset;
		reset.instantiate();
		reset->set_length(0.001);
		HashSet<String> seen;
		LocalVector<StringName> names;
		lib->get_animation_list(&names);
		for (const StringName &name : names) {
			Ref<Animation> a = lib->get_animation(name);
			for (int t = 0; t < a->get_track_count(); t++) {
				if (a->track_get_type(t) != Animation::TYPE_VALUE) {
					continue;
				}
				const NodePath tp = a->track_get_path(t);
				const String key = String(tp);
				if (seen.has(key)) {
					continue;
				}
				seen.insert(key);
				Node *target = root->get_node_or_null(NodePath(tp.get_concatenated_names()));
				if (!target || tp.get_subname_count() == 0) {
					continue;
				}
				bool valid = false;
				Variant value = target->get_indexed(tp.get_subnames(), &valid);
				if (!valid) {
					continue;
				}
				const int rt = reset->add_track(Animation::TYPE_VALUE);
				reset->track_set_path(rt, tp);
				reset->track_insert_key(rt, 0.0, value);
				added++;
			}
		}
		if (reset->get_track_count() > 0) {
			lib->add_animation(SNAME("RESET"), reset);
		}
	}
	if (added > 0) {
		UnityImportReport::count("animation:RESET animation tracks (scene file value of every animated property)");
	}
}

void UnityAnimationConverter::build_animator(Node *p_go, const Dictionary &p_animator, UnityPhysicsConverter::Host *p_host) {
	Variant ctrl_ref = p_animator.get("m_Controller", Variant());
	if (ctrl_ref.get_type() != Variant::DICTIONARY) {
		return;
	}
	String ctrl_path = Unity2DConverter::path_for_guid(Dictionary(ctrl_ref).get("guid", ""));
	if (ctrl_path.is_empty()) {
		UnityImportReport::count("warning:Animator controller file not found (no states or clips)");
		return;
	}
	HashMap<String, Variant> overrides;
	if (ctrl_path.get_extension().to_lower() == "overridecontroller") {
		// An Animator Override Controller: the states of the controller it overrides, with other clips.
		Vector<UnityYAML::Document> override_docs;
		if (UnityYAML::parse_file(ctrl_path, override_docs) != OK) {
			p_host->warn("Animator override controller could not be read: " + UnityImportReport::mark(ctrl_path.get_file()));
			return;
		}
		String base_path;
		for (const UnityYAML::Document &d : override_docs) {
			if (d.type_name != "AnimatorOverrideController") {
				continue;
			}
			Variant base = d.data.get("m_Controller", Variant());
			if (base.get_type() == Variant::DICTIONARY) {
				base_path = Unity2DConverter::path_for_guid(Dictionary(base).get("guid", ""));
			}
			Array pairs = d.data.get("m_Clips", Array());
			for (int i = 0; i < pairs.size(); i++) {
				Dictionary pair = pairs[i];
				Variant orig = pair.get("m_OriginalClip", Variant());
				if (orig.get_type() != Variant::DICTIONARY) {
					continue;
				}
				const String key = String(Dictionary(orig).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(orig).get("fileID", 0)));
				Variant over = pair.get("m_OverrideClip", Variant());
				const bool has_override = over.get_type() == Variant::DICTIONARY && !String(Dictionary(over).get("guid", "")).is_empty();
				if (has_override) {
					overrides[key] = over;
				}
			}
		}
		if (base_path.is_empty()) {
			UnityImportReport::count("warning:Animator override controller without a base controller (no states or clips)");
			return;
		}
		UnityImportReport::count("converted:Animator override controller (states of the base controller, " + itos(overrides.size()) + " clips replaced)");
		ctrl_path = base_path;
	}
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(ctrl_path, docs) != OK) {
		p_host->warn("Animator controller could not be read: " + UnityImportReport::mark(ctrl_path.get_file()));
		return;
	}
	ControllerBuilder b;
	b.clip_overrides = overrides;
	b.host = p_host;
	b.go = p_go;
	b.library.instantiate();
	const UnityYAML::Document *controller = nullptr;
	for (const UnityYAML::Document &d : docs) {
		b.docs[d.file_id] = &d;
		if (d.type_name == "AnimatorController") {
			controller = &d;
		}
	}
	int unparsed = 0;
	for (const UnityYAML::Document &d : docs) {
		unparsed += d.unparsed_lines;
	}
	if (unparsed > 0) {
		UnityImportReport::count("warning:Animator controller: " + itos(unparsed) + " lines were not read, states or clips may be missing");
	}
	if (!controller) {
		UnityImportReport::count("warning:Animator controller file has no AnimatorController object (no states or clips)");
		return;
	}
	Array layers = controller->data.get("m_AnimatorLayers", Array());
	if (layers.is_empty()) {
		UnityImportReport::count("warning:Animator controller without layers (no states or clips)");
		return;
	}
	const UnityYAML::Document *first_machine = b.doc_of(Dictionary(layers[0]).get("m_StateMachine", Variant()));
	if (!first_machine) {
		UnityImportReport::count("warning:Animator controller: the state machine of the first layer was not found (no states or clips)");
		return;
	}

	Node *variables_node = nullptr;
	if (ClassDB::can_instantiate("AnimatorVariables")) {
		variables_node = Object::cast_to<Node>(ClassDB::instantiate("AnimatorVariables"));
		variables_node->set_name("AnimatorVariables");
		p_go->add_child(variables_node, true);
	}

	// One state machine per layer.
	bool is_base_layer = true;
	auto build_layer = [&](const UnityYAML::Document *root_machine) -> Ref<AnimationNodeStateMachine> {
		b.all_states.clear();
		b.layer_anims.clear();
		HashSet<String> layer_names;
		Ref<AnimationNodeStateMachine> sm;
		sm.instantiate();

		// Pass 1: states of the machine and its sub machines.
		struct Frame {
			const UnityYAML::Document *machine;
			String prefix;
		};
		Vector<Frame> stack;
		stack.push_back({ root_machine, "" });
		Vector<const UnityYAML::Document *> machines;
		while (!stack.is_empty()) {
			Frame f = stack[stack.size() - 1];
			stack.resize(stack.size() - 1);
			machines.push_back(f.machine);
			b.machine_default[f.machine->file_id] = (int64_t)UnityYAML::to_int(Dictionary(f.machine->data.get("m_DefaultState", Dictionary())).get("fileID", 0));
			Array states = f.machine->data.get("m_ChildStates", f.machine->data.get("m_States", Array())); // Unity writes m_ChildStates.
			for (int i = 0; i < states.size(); i++) {
				const UnityYAML::Document *st = b.doc_of(Dictionary(states[i]).get("m_State", Variant()));
				if (!st) {
					continue;
				}
				// A state name must be unique inside its layer's machine, may not hold "/" and may not be "Start" or "End".
				const String unity_name = String(st->data.get("m_Name", "State"));
				String name = (f.prefix + unity_name).replace("/", ".");
				if (name == "Start" || name == "End") {
					name += " state";
				}
				if (layer_names.has(name)) {
					int n = 2;
					while (layer_names.has(vformat("%s_%d", name, n))) {
						n++;
					}
					name = vformat("%s_%d", name, n);
				}
				layer_names.insert(name);
				if (is_base_layer && name != unity_name) {
					b.state_renames[name] = unity_name;
				}
				b.state_names[st->file_id] = StringName(name);
				b.all_states.push_back(StringName(name));
				b.total_states++;
				real_t length = 0;
				Ref<AnimationRootNode> node = b.motion_node(st->data.get("m_Motion", Variant()), name, length);
				b.state_length[StringName(name)] = length;
				if (node.is_null()) {
					b.states_without_motion++;
				}
				// Unity's state speed, speed parameter and time parameter (the float parameter is the normalized time of the motion: the state
				// shows a pose and does not play). The motion goes into a small blend tree "Motion" -> "Speed" -> output; nodes that follow
				// parameters (blend positions) get the extra path level.
				const real_t state_speed = UnityYAML::to_float(st->data.get("m_Speed", 1.0), 1.0);
				const bool speed_param = UnityYAML::to_int(st->data.get("m_SpeedParameterActive", 0), 0) != 0 && !String(st->data.get("m_SpeedParameter", "")).is_empty();
				const bool time_param = UnityYAML::to_int(st->data.get("m_TimeParameterActive", 0), 0) != 0 && !String(st->data.get("m_TimeParameter", "")).is_empty();
				if (node.is_valid() && (!Math::is_equal_approx(state_speed, 1.0) || speed_param || time_param)) {
					if (ClassDB::class_exists("AnimationNodeUnityMotion")) {
						Ref<AnimationNodeBlendTree> wrapper;
						wrapper.instantiate();
						Ref<AnimationNode> speed_node = Ref<AnimationNode>(Object::cast_to<AnimationNode>(ClassDB::instantiate("AnimationNodeUnityMotion")));
						speed_node->set("speed", state_speed);
						speed_node->set("length", length);
						if (speed_param) {
							speed_node->set("speed_parameter", String(st->data.get("m_SpeedParameter", "")));
						}
						if (time_param) {
							speed_node->set("time_parameter", String(st->data.get("m_TimeParameter", "")));
							UnityImportReport::count("animation:state driven by a time parameter (normalized time)");
						}
						wrapper->add_node("Motion", node, Vector2(-300, 0));
						wrapper->add_node("Speed", speed_node, Vector2(0, 0));
						wrapper->connect_node("Speed", 0, "Motion");
						wrapper->connect_node("output", 0, "Speed");
						const String old_path = "parameters/" + b.layer_prefix + name + "/";
						for (int ti = 0; ti < b.blend_targets.size(); ti++) {
							Dictionary target = b.blend_targets[ti];
							const String tp = target["path"];
							if (tp.begins_with(old_path)) {
								target["path"] = old_path + "Motion/" + tp.substr(old_path.length());
								b.blend_targets[ti] = target;
							}
						}
						node = wrapper;
						UnityImportReport::count("animation:state speed, speed parameter or time parameter");
					} else {
						UnityImportReport::count("animation:state speed other than 1 (ignored)");
					}
				}
				Vector2 pos = UnityYAML::to_vector2(Dictionary(states[i]).get("m_Position", Variant()));
				sm->add_node(StringName(name), node, pos);
			}
			Array subs = f.machine->data.get("m_ChildStateMachines", Array());
			for (int i = 0; i < subs.size(); i++) {
				const UnityYAML::Document *sub = b.doc_of(Dictionary(subs[i]).get("m_StateMachine", Variant()));
				if (sub) {
					stack.push_back({ sub, f.prefix + String(sub->data.get("m_Name", "Sub")) + "/" });
					UnityImportReport::count("animation:sub state machine (flattened)");
				}
			}
		}
		for (const UnityYAML::Document *m : machines) {
			// The default state; without one (or one that did not convert) the first entry transition, then the first state.
			StringName entry;
			const int64_t def = b.machine_default[m->file_id];
			if (b.state_names.has(def)) {
				entry = b.state_names[def];
			} else {
				Array entries = m->data.get("m_EntryTransitions", Array());
				for (int i = 0; i < entries.size() && entry == StringName(); i++) {
					const UnityYAML::Document *et = b.doc_of(entries[i]);
					const UnityYAML::Document *dst = et ? b.doc_of(et->data.get("m_DstState", Variant())) : nullptr;
					if (dst && b.state_names.has(dst->file_id)) {
						entry = b.state_names[dst->file_id];
					}
				}
				Array child = m->data.get("m_ChildStates", m->data.get("m_States", Array()));
				for (int i = 0; i < child.size() && entry == StringName(); i++) {
					const UnityYAML::Document *st = b.doc_of(Dictionary(child[i]).get("m_State", Variant()));
					if (st && b.state_names.has(st->file_id)) {
						entry = b.state_names[st->file_id];
					}
				}
				if (entry != StringName()) {
					UnityImportReport::count("animation:no usable default state (first state used)");
				}
			}
			if (entry != StringName()) {
				b.machine_entry[m->file_id] = entry;
			}
		}

		auto make_transition = [&](const UnityYAML::Document &p_t, const StringName &p_from) -> Ref<AnimationNodeStateMachineTransition> {
			Ref<AnimationNodeStateMachineTransition> t;
			t.instantiate();
			t->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
			const bool exit_time = UnityYAML::to_int(p_t.data.get("m_HasExitTime", 0)) != 0;
			t->set_switch_mode(exit_time ? AnimationNodeStateMachineTransition::SWITCH_MODE_AT_END : AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE);
			if (exit_time && UnityYAML::to_float(p_t.data.get("m_ExitTime", 1.0), 1.0) < 0.95) {
				UnityImportReport::count("animation:exit time below 1 (switches at the end of the clip)");
			}
			const real_t duration = UnityYAML::to_float(p_t.data.get("m_TransitionDuration", 0.0));
			real_t seconds = duration;
			if (UnityYAML::to_int(p_t.data.get("m_HasFixedDuration", 1), 1) == 0) {
				const real_t *len = b.state_length.getptr(p_from);
				seconds = duration * (len ? *len : 1.0);
			}
			t->set_xfade_time(seconds);
			const String expr = UnityAnimationConverter::condition_expression(p_t.data.get("m_Conditions", Array()));
			if (!expr.is_empty()) {
				t->set_advance_expression(expr);
			}
			return t;
		};
		// Triggers are consumed when a transition that uses them is taken: tell the variables node about the transitions.
		auto register_triggers = [&](const UnityYAML::Document &p_t, const StringName &p_from, const StringName &p_to) {
			if (!variables_node) {
				return;
			}
			PackedStringArray triggers;
			Array conds = p_t.data.get("m_Conditions", Array());
			for (int i = 0; i < conds.size(); i++) {
				Dictionary c = conds[i];
				if (UnityYAML::to_int(c.get("m_ConditionMode", 1)) == 1) {
					triggers.push_back(String(c.get("m_ConditionEvent", "")));
				}
			}
			variables_node->call("add_transition_info", String(p_from), String(p_to), triggers);
		};
		auto target_of = [&](const UnityYAML::Document &p_t) -> StringName {
			const int64_t dst = UnityYAML::to_int(Dictionary(p_t.data.get("m_DstState", Dictionary())).get("fileID", 0));
			if (dst && b.state_names.has(dst)) {
				return b.state_names[dst];
			}
			const int64_t dst_machine = UnityYAML::to_int(Dictionary(p_t.data.get("m_DstStateMachine", Dictionary())).get("fileID", 0));
			if (dst_machine && b.machine_entry.has(dst_machine)) {
				return b.machine_entry[dst_machine];
			}
			return StringName("End");
		};

		// Unity allows several transitions between two states (any of them may fire); Godot has one per pair, so a second one is
		// joined to the first with "or". Only when both have conditions and none of them waits for the end of the clip.
		auto merge_transition = [&](const StringName &p_from, const StringName &p_to, const UnityYAML::Document &p_t) -> bool {
			Ref<AnimationNodeStateMachineTransition> existing;
			for (int i = 0; i < sm->get_transition_count(); i++) {
				if (sm->get_transition_from(i) == p_from && sm->get_transition_to(i) == p_to) {
					existing = sm->get_transition(i);
				}
			}
			if (existing.is_null()) {
				return false;
			}
			const String added = UnityAnimationConverter::condition_expression(p_t.data.get("m_Conditions", Array()));
			const String current = existing->get_advance_expression();
			const bool exit_time = UnityYAML::to_int(p_t.data.get("m_HasExitTime", 0)) != 0;
			if (added.is_empty() || current.is_empty() || exit_time || existing->get_switch_mode() == AnimationNodeStateMachineTransition::SWITCH_MODE_AT_END) {
				return false;
			}
			existing->set_advance_expression("(" + current + ") or (" + added + ")");
			UnityImportReport::count("animation:second transition between two states joined with or");
			return true;
		};

		// Pass 2: transitions.
		for (const UnityYAML::Document *machine : machines) {
			Array states = machine->data.get("m_ChildStates", machine->data.get("m_States", Array()));
			for (int i = 0; i < states.size(); i++) {
				const UnityYAML::Document *st = b.doc_of(Dictionary(states[i]).get("m_State", Variant()));
				if (!st || !b.state_names.has(st->file_id)) {
					continue;
				}
				const StringName from = b.state_names[st->file_id];
				Array trans = st->data.get("m_Transitions", Array());
				for (int k = 0; k < trans.size(); k++) {
					const UnityYAML::Document *td = b.doc_of(trans[k]);
					if (!td) {
						continue;
					}
					const StringName to = target_of(*td);
					if (from != to && sm->has_transition(from, to) && merge_transition(from, to, *td)) {
						register_triggers(*td, from, to);
						continue;
					}
					if (from == to || sm->has_transition(from, to) || !sm->has_node(from) || (to != StringName("End") && !sm->has_node(to))) {
						UnityImportReport::count("animation:transition not converted (to itself, a second one between two states, or to a state that does not exist)");
						continue;
					}
					sm->add_transition(from, to, make_transition(*td, from));
					register_triggers(*td, from, to);
				}
			}
			// Any State: copied to every state of the machine.
			Array any = machine->data.get("m_AnyStateTransitions", Array());
			if (!any.is_empty()) {
				UnityImportReport::count("animation:Any State transition (copied to every state)", any.size());
			}
			for (int k = 0; k < any.size(); k++) {
				const UnityYAML::Document *td = b.doc_of(any[k]);
				if (!td) {
					continue;
				}
				const StringName to = target_of(*td);
				for (const StringName &from : b.all_states) {
					if (from != to && sm->has_transition(from, to) && merge_transition(from, to, *td)) {
						register_triggers(*td, from, to);
						continue;
					}
					if (from == to || sm->has_transition(from, to) || !sm->has_node(from) || (to != StringName("End") && !sm->has_node(to))) {
						continue;
					}
					sm->add_transition(from, to, make_transition(*td, from));
					register_triggers(*td, from, to);
				}
			}
		}
		// Entry.
		if (b.machine_entry.has(root_machine->file_id) && sm->has_node(b.machine_entry[root_machine->file_id])) {
			Ref<AnimationNodeStateMachineTransition> start;
			start.instantiate();
			start->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
			sm->add_transition(StringName("Start"), b.machine_entry[root_machine->file_id], start);
			if (variables_node) {
				variables_node->call("add_transition_info", String("Start"), String(b.machine_entry[root_machine->file_id]), PackedStringArray());
			}
		}
		return sm;
	};

	// Layer 0 is the base; every further layer is blended over the layers below (Unity: weight, override or additive,
	// optional transform mask).
	b.layer_prefix = layers.size() > 1 ? String("Layer0/") : String();
	Ref<AnimationNodeStateMachine> sm = build_layer(first_machine);
	is_base_layer = false;
	{
		// What the controller had and what became of it: states and clips in Unity, then after the conversion.
		int listed_states = 0;
		for (const KeyValue<int64_t, const UnityYAML::Document *> &kv : b.docs) {
			listed_states += kv.value->type_name == "AnimatorState" ? 1 : 0;
		}
		const int converted_states = b.all_states.size();
		if (listed_states > 0 && converted_states == 0) {
			UnityImportReport::count("warning:Animator controller with " + itos(listed_states) + " states became a state machine without states");
		}
		if (b.clips_listed > 0 && b.clips_converted < b.clips_listed) {
			UnityImportReport::count("warning:Animator controller clips not converted: " + itos(b.clips_listed - b.clips_converted) + " of " + itos(b.clips_listed));
		}
		if (listed_states > 0 && converted_states == 0) {
			// Why: the keys of the first state machine (structure only) and how many of its listed states resolve.
			String keys;
			for (const KeyValue<Variant, Variant> &kv : first_machine->data) {
				keys += (keys.is_empty() ? "" : ",") + String(kv.key);
			}
			print_line(vformat("[trace animator] controller with %d states became empty: first machine keys [%s], child states listed %d, sub machines %d", listed_states, keys, Array(first_machine->data.get("m_ChildStates", Array())).size(), Array(first_machine->data.get("m_ChildStateMachines", Array())).size()));
		}
	}
	Ref<AnimationRootNode> root_node = sm;
	Array layer_info;
	Dictionary mix_weights; // Parameter path of the blend node to the layer's default weight.
	if (layers.size() > 1) {
		Ref<AnimationNodeBlendTree> bt;
		bt.instantiate();
		bt->add_node("Layer0", sm, Vector2(0, 0));
		String previous = "Layer0";
		for (int li = 1; li < layers.size(); li++) {
			Dictionary layer = layers[li];
			const UnityYAML::Document *machine = b.doc_of(layer.get("m_StateMachine", Variant()));
			if (!machine) {
				continue;
			}
			if (UnityYAML::to_int(Dictionary(layer).get("m_SyncedLayerIndex", -1), -1) >= 0) {
				UnityImportReport::count("animation:synced animator layer (own states used)");
			}
			b.layer_prefix = vformat("Layer%d/", li);
			Ref<AnimationNodeStateMachine> layer_sm = build_layer(machine);
			Vector<StringName> layer_anims;
			for (const StringName &an : b.layer_anims) {
				layer_anims.push_back(an);
			}
			const String layer_name = vformat("Layer%d", li);
			const String mix_name = vformat("Mix%d", li);
			const bool additive = UnityYAML::to_int(layer.get("m_BlendingMode", 0)) == 1;
			Ref<AnimationNode> mix;
			AnimationNode *blend2 = nullptr;
			if (additive) {
				Ref<AnimationNodeAdd2> add;
				add.instantiate();
				blend2 = *add;
				mix = add;
			} else {
				Ref<AnimationNodeBlend2> bl;
				bl.instantiate();
				blend2 = *bl;
				mix = bl;
			}
			// Avatar mask: transform elements become the filter of the blend node.
			const UnityYAML::Document *mask = b.doc_of(layer.get("m_Mask", layer.get("m_AvatarMask", Variant())));
			if (!mask) {
				Variant ref = layer.get("m_Mask", layer.get("m_AvatarMask", Variant()));
				if (ref.get_type() == Variant::DICTIONARY && !String(Dictionary(ref).get("guid", "")).is_empty()) {
					const String mask_path = Unity2DConverter::path_for_guid(Dictionary(ref).get("guid", ""));
					Vector<UnityYAML::Document> mask_docs;
					if (!mask_path.is_empty() && UnityYAML::parse_file(mask_path, mask_docs) == OK) {
						for (const UnityYAML::Document &md : mask_docs) {
							if (md.type_name == "AvatarMask") {
								b.mask_docs.push_back(md);
								mask = &b.mask_docs[b.mask_docs.size() - 1];
								break;
							}
						}
					}
				}
			}
			if (mask) {
				Array elements = mask->data.get("m_Elements", Array());
				Array parts = mask->data.get("m_Mask", Array());
				bool body_parts_cut = false;
				for (int pi = 0; pi < parts.size(); pi++) {
					body_parts_cut = body_parts_cut || UnityYAML::to_int(parts[pi]) == 0;
				}
				if (body_parts_cut && elements.is_empty()) {
					UnityImportReport::count("animation:avatar mask with humanoid body parts (the layer applies to all bones)");
				}
				if (!elements.is_empty()) {
					blend2->set_filter_enabled(true);
					for (int ei = 0; ei < elements.size(); ei++) {
						Dictionary el = elements[ei];
						if (UnityYAML::to_float(el.get("m_Weight", 1.0), 1.0) <= 0.0) {
							continue;
						}
						const String mpath = el.get("m_Path", "");
						for (const StringName &an : layer_anims) {
							Ref<Animation> anim = b.library->get_animation(an);
							for (int ti = 0; ti < anim->get_track_count(); ti++) {
								const NodePath tp = anim->track_get_path(ti);
								const String node_part = String(tp.get_concatenated_names());
								if (mpath.is_empty() || node_part == mpath || node_part.begins_with(mpath + "/")) {
									blend2->set_filter_path(tp, true);
								}
							}
						}
					}
				}
			}
			if (!blend2->is_filter_enabled()) {
				// Unity: a layer only overrides what its own clips animate; everything else of the layers below shows through.
				blend2->set_filter_enabled(true);
				for (const StringName &an : layer_anims) {
					Ref<Animation> anim = b.library->get_animation(an);
					for (int ti = 0; ti < anim->get_track_count(); ti++) {
						blend2->set_filter_path(anim->track_get_path(ti), true);
					}
				}
			}
			bt->add_node(layer_name, layer_sm, Vector2(0, 150.0 * li));
			bt->add_node(mix_name, mix, Vector2(300, 75.0 * li));
			bt->connect_node(mix_name, 0, previous);
			bt->connect_node(mix_name, 1, layer_name);
			previous = mix_name;
			Dictionary info;
			info["index"] = li;
			info["name"] = layer.get("m_Name", "");
			info["additive"] = additive;
			info["node"] = mix_name;
			info["weight"] = UnityYAML::to_float(layer.get("m_DefaultWeight", 0.0));
			layer_info.push_back(info);
			info["parameter"] = String("parameters/") + mix_name + (additive ? "/add_amount" : "/blend_amount");
			mix_weights[String("parameters/") + mix_name + (additive ? "/add_amount" : "/blend_amount")] = UnityYAML::to_float(layer.get("m_DefaultWeight", 0.0));
			if (UnityYAML::to_int(layer.get("m_IKPass", 0)) != 0) {
				UnityImportReport::count("animation:animator layer with IK pass");
			}
		}
		bt->connect_node("output", 0, previous);
		root_node = bt;
	}
	if (OS::get_singleton()->get_environment("GODOTN_UNITY_TRACE").contains("animator")) {
		int listed = 0;
		for (const KeyValue<int64_t, const UnityYAML::Document *> &kv : b.docs) {
			listed += kv.value->type_name == "AnimatorState" ? 1 : 0;
		}
		print_line(vformat("[trace animator] %s: states in Unity %d, converted %d (%d without motion); clips referenced %d, converted %d; layers %d; parameters %d",
				String(p_go->get_name()), listed, b.total_states, b.states_without_motion, b.clips_listed, b.clips_converted, layers.size(), Array(controller->data.get("m_AnimatorParameters", Array())).size()));
	}

	AnimationPlayer *player = memnew(AnimationPlayer);
	player->set_name("AnimationPlayer");
	p_go->add_child(player, true);
	player->set_root_node(NodePath(".."));
	player->add_animation_library(StringName(), b.library);
	if (ClassDB::class_exists("UnityAnimationEvents") && !p_go->has_node(NodePath("UnityAnimationEvents"))) {
		// A clip shared with another animator carries event tracks that point at this child: every animator that uses such a clip needs it.
		bool needed = false;
		LocalVector<StringName> clip_names;
		b.library->get_animation_list(&clip_names);
		for (const StringName &cn : clip_names) {
			Ref<Animation> a = b.library->get_animation(cn);
			for (int ti = 0; ti < a->get_track_count() && !needed; ti++) {
				needed = a->track_get_type(ti) == Animation::TYPE_METHOD && a->track_get_path(ti) == NodePath("UnityAnimationEvents");
			}
		}
		if (needed) {
			Node *relay = Object::cast_to<Node>(ClassDB::instantiate("UnityAnimationEvents"));
			if (relay) {
				relay->set_name("UnityAnimationEvents");
				const_cast<Node *>(static_cast<const Node *>(p_go))->add_child(relay, true);
			}
		}
	}

	AnimationTree *tree = memnew(AnimationTree);
	tree->set_name("AnimationTree");
	p_go->add_child(tree, true);
	tree->set_animation_player(NodePath("../AnimationPlayer"));
	tree->set_root_animation_node(root_node);
	tree->set_active(true);
	if (layers.size() > 1 && ClassDB::class_exists("UnityLayerFilter")) {
		// Each layer overrides only what its current state animates (the filters follow the state).
		Node *filter = Object::cast_to<Node>(ClassDB::instantiate("UnityLayerFilter"));
		if (filter) {
			filter->set_name("LayerFilter");
			tree->add_child(filter, true);
		}
	}
	if (!b.state_renames.is_empty()) {
		// States whose Godot name differs from the one in Unity (sub state machine prefix, "Start"/"End", duplicates): scripts
		// still call Play / IsName with the Unity name.
		tree->set_meta("unity_state_names", b.state_renames);
	}

	// Parameters: the expressions read them from an AnimatorVariables node when the unity_api module is there
	// (Animators.set_float() and friends write to it), else from the Animator's own node.
	Array params = controller->data.get("m_AnimatorParameters", Array());
	Array param_info;
	Node *variables = variables_node;
	if (variables) {
		tree->set_advance_expression_base_node(NodePath("../AnimatorVariables"));
	} else {
		tree->set_advance_expression_base_node(NodePath(".."));
		p_host->warn("Animator parameters need the unity_api module; the transition conditions read variables of the Animator's node instead.");
	}
	for (int i = 0; i < params.size(); i++) {
		Dictionary p = params[i];
		Dictionary info;
		info["name"] = p.get("m_Name", "");
		info["type"] = (int)UnityYAML::to_int(p.get("m_Type", 1)); // 1 float, 3 int, 4 bool, 9 trigger.
		info["default_float"] = UnityYAML::to_float(p.get("m_DefaultFloat", 0.0));
		info["default_int"] = (int)UnityYAML::to_int(p.get("m_DefaultInt", 0));
		info["default_bool"] = UnityYAML::to_int(p.get("m_DefaultBool", 0)) != 0;
		param_info.push_back(info);
		if (variables) {
			const int type = (int)UnityYAML::to_int(p.get("m_Type", 1));
			Variant def = type == 1 ? Variant(UnityYAML::to_float(p.get("m_DefaultFloat", 0.0))) : (type == 3 ? Variant(UnityYAML::to_int(p.get("m_DefaultInt", 0))) : Variant(UnityYAML::to_int(p.get("m_DefaultBool", 0)) != 0));
			variables->call("set_value", String(p.get("m_Name", "")), def);
		}
	}
	tree->set_meta("unity_animator_parameters", param_info);
	if (!layer_info.is_empty()) {
		tree->set_meta("unity_layers", layer_info);
		for (const Variant &key : mix_weights.keys()) {
			tree->set(String(key), mix_weights[key]);
		}
	}
	if (!b.blend_parameters.is_empty()) {
		tree->set_meta("unity_blend_parameters", b.blend_parameters);
		tree->set_meta("unity_blend_targets", b.blend_targets);
	}
}

namespace {

void _collect_animators_3d(Node *p_node, Vector<Node *> &r_nodes) {
	if (Object::cast_to<Node3D>(p_node) || Object::cast_to<Control>(p_node)) {
		if (p_node->has_meta("_unity_2d")) {
			Array list = p_node->get_meta("_unity_2d");
			for (int i = 0; i < list.size(); i++) {
				if (String(Dictionary(list[i]).get("type_name", "")) == "Animator") {
					r_nodes.push_back(p_node);
					break;
				}
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_animators_3d(p_node->get_child(i), r_nodes);
	}
}

} // namespace

void UnityAnimationConverter::build_animators_3d(Node *p_root, UnityPhysicsConverter::Host *p_host) {
	Vector<Node *> nodes;
	_collect_animators_3d(p_root, nodes);
	for (Node *n : nodes) {
		Array list = n->get_meta("_unity_2d");
		for (int i = 0; i < list.size(); i++) {
			Dictionary entry = list[i];
			if (String(entry.get("type_name", "")) == "Animator") {
				build_animator(n, entry.get("data", Dictionary()), p_host);
				break;
			}
		}
	}
}
