/**************************************************************************/
/*  unity_scene_converter.h                                               */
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

#include "unity_shader_graph.h"
#include "unity_physics_converter.h"
#include "unity_yaml.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/texture.h"

// Converts a Unity ".unity" scene or ".prefab" into a tree of Godot nodes.
// Components without a Godot counterpart (scripts, animators, ...) are not lost silently:
// scripts are kept as node metadata ("unity_components") and everything else is listed in the warnings.
class Skeleton3D;
class Skin;

class UnitySceneConverter : public UnityPhysicsConverter::Host {
public:
	struct TRS {
		Vector3 position;
		Quaternion rotation;
		Vector3 scale = Vector3(1, 1, 1);
	};

private:
	String path;
	bool is_scene = false;
	int depth = 0;
	Vector<UnityYAML::Document> docs;
	HashMap<int64_t, int> doc_index;

	HashMap<int64_t, Node3D *> go_nodes; // GameObject file id -> node.
	HashMap<int64_t, Node3D *> transform_nodes; // Transform file id -> node.
	HashMap<int64_t, Node3D *> component_nodes; // Component file id (any component of a GameObject) -> its node.
	HashMap<Node3D *, TRS> node_trs;
	HashMap<int64_t, UnitySceneConverter *> instances; // PrefabInstance file id -> converter that built it.
	HashMap<int64_t, Node3D *> instance_roots;
	LocalVector<UnitySceneConverter *> owned_converters;
	HashSet<int64_t> removed_components; // Ids of components an instance removed from this (prefab) file.
	LocalVector<Node *> removed_nodes; // Objects a prefab instance removed; kept until the end so pointers in the maps stay valid.
	HashSet<int64_t> instances_in_progress;
	struct PendingLink {
		Node3D *link = nullptr;
		int64_t start_transform = 0;
		int64_t end_transform = 0;
	};
	LocalVector<PendingLink> pending_links;
	// Skinned meshes whose bones are objects of the file: the skeleton follows them (SkinBoneDriver of the unity_api module).
	struct PendingSkin {
		Skeleton3D *skeleton = nullptr;
		Array bones; // Transform references of m_Bones, in the order of the renderer.
		Ref<Skin> skin; // Bind poses of the mesh in the same order, when the model has them.
	};
	LocalVector<PendingSkin> pending_skins;
	void _resolve_pending_skins();
	struct PendingJoint {
		Node3D *joint = nullptr;
		int64_t connected_body = 0; // Rigidbody component file id.
	};
	LocalVector<PendingJoint> pending_joints;
	// Solid colliders of objects below a Rigidbody, waiting to be attached to that body.
	struct PendingCompound {
		Node3D *node = nullptr;
		Vector<Node3D *> shapes;
		uint32_t layer = 0;
		uint32_t mask = 0;
	};
	LocalVector<PendingCompound> pending_compounds;
	uint32_t loose_layer_out = 0;
	uint32_t loose_mask_out = 0;
	Vector<Node3D *> loose_shapes_out; // Set by _add_components() for the object that was just built.
	UnityPhysicsConverter physics{ this };
	bool _has_rigidbody_ancestor(const UnityYAML::Document &p_go) const;
	void _resolve_pending_joints();
	// Turns {fileID, guid} references in script fields into node paths / asset paths (see unity_components).
	void _resolve_script_references(Node *p_node);
	Variant _resolve_field_value(const Variant &p_value, const Node *p_owner);
	UnitySceneConverter *_converter_owning(int64_t p_id);
	bool _find_object(int64_t p_id, Node3D *&r_node, String &r_type, int64_t &r_component_id) const;
	String _explain_missing(int64_t p_id, int p_level = 0) const;
	void _attach_compound_shapes();
	static Transform3D _global_transform(const Node3D *p_node);
	void _add_navigation(const UnityYAML::Document &p_component, Node3D *&r_primary, const String &p_name);
	void _resolve_pending_links();
	HashMap<String, Ref<Material>> material_cache;
	HashSet<String> shader_graph_reported; // Graph files already counted in the report.
	HashMap<String, UnityShaderGraph::Result> shader_graph_cache; // Shader Graph file -> its translation (one read per graph, not per material).
	HashMap<String, Ref<Resource>> panel_settings_cache; // PanelSettings asset guid -> converted resource
	void _add_ui_document(const Dictionary &p_data, const String &p_name, Node3D *&r_primary);
	bool camera_made_current = false;
	int baked_light_count = 0; // Lights in Mixed or Baked mode; a LightmapGI node is only added when there are some.

	HashSet<String> *warnings = nullptr;
	Node3D *root = nullptr;

	const UnityYAML::Document *_doc(int64_t p_id) const;
	static int64_t _ref_id(const Variant &p_ref);
	static String _ref_guid(const Variant &p_ref);

	void _warn(const String &p_message, bool p_counted = true);
	void _apply_trs(Node3D *p_node);

	Node3D *_build_game_object(const UnityYAML::Document &p_go);
	void _add_components(const UnityYAML::Document &p_go, const String &p_name, Node3D *&r_primary, const Vector<const UnityYAML::Document *> &p_components);
	Node3D *_resolve_transform(int64_t p_transform_id);
	Node3D *_create_instance(int64_t p_instance_id);
	Node3D *_create_model_instance(int64_t p_instance_id, const UnityYAML::Document &p_instance, const String &p_source_path);
	static bool _is_model_file(const String &p_path);
	static void _flatten_model_instance(Node *p_root);
	Node3D *model_root = nullptr; // Set on the helper converter that stands for an instanced model file.
	String model_path;
	void _apply_modifications(const UnityYAML::Document &p_instance, UnitySceneConverter *p_source);

	Ref<Mesh> _load_mesh(const Variant &p_ref);
	// A mesh of a model file together with its skeleton and skin; the skeleton is a copy that belongs to the caller.
	bool _load_skinned_mesh(const Variant &p_ref, Ref<Mesh> &r_mesh, Ref<Skin> &r_skin, Skeleton3D *&r_skeleton);
	void _apply_volumes(Node *p_root);
	void _apply_cinemachine(Node *p_root);
	Ref<Material> _load_material(const Variant &p_ref);
	Ref<Texture2D> _load_texture(const Variant &p_ref);
	Ref<Material> _convert_material(const String &p_mat_path);
	void _add_node(Node3D *&r_primary, Node3D *p_node, const String &p_go_name, const String &p_suffix);

	static void _set_owner(Node *p_node, Node *p_owner);

public:
	// UnityPhysicsConverter::Host
	void warn(const String &p_message) override { _warn(p_message); }
	Ref<Mesh> load_mesh(const Variant &p_ref) override { return _load_mesh(p_ref); }

	// Material conversion is also used by the standalone ".mat" importer.
	static Ref<Material> convert_material_file(const String &p_path, HashSet<String> *r_warnings);

	// Returns the converted tree (caller owns it) or nullptr on failure.
	static Node *convert_file(const String &p_path, Vector<String> &r_warnings);

	Node *convert(const String &p_path, HashSet<String> *p_warnings, int p_depth);
	~UnitySceneConverter();
};
