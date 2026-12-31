/**************************************************************************/
/*  unity_scene_converter.cpp                                             */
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

#include "unity_scene_converter.h"

#include "scene/3d/physics/animatable_body_3d.h"

#include "unity_2d_converter.h"
#include "unity_animation_converter.h"
#include "unity_asset.h"
#include "unity_audio_mixer.h"
#include "unity_camera_stack.h"
#include "unity_class_names.h"
#include "unity_import_report.h"
#include "unity_lighting_converter.h"
#include "unity_line_converter.h"
#include "unity_particle_converter.h"
#include "unity_physics_converter.h"
#include "unity_project.h"
#include "unity_shader_graph.h"
#include "unity_ugui_converter.h"
#include "unity_ui_converter.h"
#include "unity_volume_converter.h"

#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "scene/resources/material.h"
#include "core/object/class_db.h"
#include "scene/2d/physics/collision_object_2d.h"
#include "scene/3d/audio_stream_player_3d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_object_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/3d/remote_transform_3d.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/3d/world_environment.h"
#include "scene/animation/animation_player.h"
#include "scene/gui/control.h"
#include "scene/main/canvas_item.h"
#include "scene/main/canvas_layer.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/3d/skin.h"
#include "scene/resources/3d/sky_material.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/sky.h"

namespace {

// Unity class ids that matter to the converter.
enum {
	CLASS_GAMEOBJECT = 1,
	CLASS_TRANSFORM = 4,
	CLASS_RECT_TRANSFORM = 224,
	CLASS_CAMERA = 20,
	CLASS_MATERIAL = 21,
	CLASS_MESH_RENDERER = 23,
	CLASS_MESH_FILTER = 33,
	CLASS_AUDIO_SOURCE = 82,
	CLASS_NAV_MESH_AGENT = 195,
	CLASS_NAV_MESH_OBSTACLE = 208,
	CLASS_OFF_MESH_LINK = 191,
	CLASS_TRAIL_RENDERER = 96,
	CLASS_LINE_RENDERER = 120,
	CLASS_PARTICLE_SYSTEM = 198,
	CLASS_PARTICLE_RENDERER = 199,
	CLASS_RENDER_SETTINGS = 104,
	CLASS_LIGHT = 108,
	CLASS_MONO_BEHAVIOUR = 114,
	CLASS_UI_DOCUMENT = 1931382934, // UIDocument is a native component in Unity 6 (a MonoBehaviour before).
	CLASS_SKINNED_MESH_RENDERER = 137,
	CLASS_PREFAB_INSTANCE = 1001,
	CLASS_SCENE_ROOTS = 1660057539,
};

const char *BUILTIN_GUID = "0000000000000000e000000000000000";
const int MAX_PREFAB_DEPTH = 16;

// The Unity component types the C# layer can hand out for GetComponent when no Godot node of its own exists (an Animator
// without a controller, a collider without a shape): recorded as node meta "unity_builtin_components".
const char *runtime_component_name(int p_class) {
	switch (p_class) {
		case 20:
			return "Camera";
		case 23:
			return "MeshRenderer";
		case 33:
			return "MeshFilter";
		case 50:
			return "Rigidbody2D";
		case 54:
			return "Rigidbody";
		case 58:
			return "CircleCollider2D";
		case 60:
			return "PolygonCollider2D";
		case 61:
			return "BoxCollider2D";
		case 64:
			return "MeshCollider";
		case 65:
			return "BoxCollider";
		case 68:
			return "EdgeCollider2D";
		case 70:
			return "CapsuleCollider2D";
		case 81:
			return "AudioListener";
		case 82:
			return "AudioSource";
		case 95:
			return "Animator";
		case 96:
			return "TrailRenderer";
		case 108:
			return "Light";
		case 111:
			return "Animation";
		case 120:
			return "LineRenderer";
		case 135:
			return "SphereCollider";
		case 136:
			return "CapsuleCollider";
		case 137:
			return "SkinnedMeshRenderer";
		case 198:
			return "ParticleSystem";
		case 212:
			return "SpriteRenderer";
		case 222:
			return "CanvasRenderer";
		case 223:
			return "Canvas";
		case 225:
			return "CanvasGroup";
		case 331:
			return "SpriteMask";
		default:
			return nullptr;
	}
}

String class_name_for(int p_class) {
	switch (p_class) {
		case 95:
			return "Animator";
		case 111:
			return "Animation";
		case 198:
			return "ParticleSystem";
		case 199:
			return "ParticleSystemRenderer";
		case 212:
			return "SpriteRenderer";
		case 223:
			return "Canvas";
		case 331:
			return "SpriteMask";
		case 224:
			return "RectTransform";
		case 222:
			return "CanvasRenderer";
		case 218:
			return "Terrain";
		case 154:
			return "TerrainCollider";
		case 50:
			return "Rigidbody2D";
		case 61:
			return "BoxCollider2D";
		case 120:
			return "LineRenderer";
		case 96:
			return "TrailRenderer";
		case 205:
			return "LODGroup";
		case 114:
			return "MonoBehaviour";
		case 81:
			return "AudioListener";
		case 25:
			return "Renderer";
		case 55:
			return "PhysicsManager";
		case 56:
		case 57:
			return "Joint";
		case 134:
			return "PhysicMaterial";
		case 114 + 1000:
			return String();
		default: {
			const String known = UnityClassNames::name_of(p_class);
			return known.is_empty() ? "class " + itos(p_class) : known;
		}
	}
}

Vector3 to_godot_position(const Vector3 &p) {
	return Vector3(p.x, p.y, -p.z);
}

Quaternion to_godot_rotation(const Quaternion &q) {
	// Mirroring along Z: the rotation axis is a pseudo vector, so x and y flip.
	return Quaternion(-q.x, -q.y, q.z, q.w);
}

} // namespace

UnitySceneConverter *UnitySceneConverter::_converter_owning(int64_t p_id) {
	if (go_nodes.has(p_id) || component_nodes.has(p_id) || transform_nodes.has(p_id)) {
		return this;
	}
	for (const KeyValue<int64_t, UnitySceneConverter *> &kv : instances) {
		if (kv.value && kv.value != this) {
			if (UnitySceneConverter *c = kv.value->_converter_owning(p_id)) {
				return c;
			}
		}
	}
	return nullptr;
}

UnitySceneConverter::~UnitySceneConverter() {
	for (UnitySceneConverter *c : owned_converters) {
		memdelete(c);
	}
	for (Node *n : removed_nodes) {
		memdelete(n);
	}
}

const UnityYAML::Document *UnitySceneConverter::_doc(int64_t p_id) const {
	const int *idx = doc_index.getptr(p_id);
	return idx ? &docs[*idx] : nullptr;
}

int64_t UnitySceneConverter::_ref_id(const Variant &p_ref) {
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return 0;
	}
	Dictionary d = p_ref;
	return UnityYAML::to_int(d.get("fileID", 0));
}

String UnitySceneConverter::_ref_guid(const Variant &p_ref) {
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return String();
	}
	Dictionary d = p_ref;
	return String(d.get("guid", ""));
}

void UnitySceneConverter::_warn(const String &p_message, bool p_counted) {
	if (p_counted) {
		UnityImportReport::count("warning:" + UnityImportReport::normalize_message(p_message));
	}
	if (warnings) {
		warnings->insert(UnityImportReport::unmark(p_message));
	}
}

void UnitySceneConverter::_apply_trs(Node3D *p_node) {
	const TRS &t = node_trs[p_node];
	Basis b(to_godot_rotation(t.rotation));
	Vector3 scale = t.scale;
	for (int i = 0; i < 3; i++) {
		if (Math::abs(scale[i]) < 1e-6f) {
			// A flat object cannot be inverted (the engine reports "det == 0" for it); Unity draws nothing there either.
			_warn("Scale " + String(Variant(t.scale)) + " of '" + UnityImportReport::mark(String(p_node->get_name())) + "' has a zero axis (in " + UnityImportReport::mark(path.get_file()) + "); a tiny scale is used so that the transform stays valid.");
			// A flat mesh keeps a thin z: 1e-4 of the largest other axis (a z scale of 1e-6 collapsed it to nothing in view).
			real_t other = 0;
			for (int j = 0; j < 3; j++) {
				other = MAX(other, Math::abs(scale[j]));
			}
			const real_t tiny = other > 1e-6f ? other * 1e-4f : 1e-6f;
			scale[i] = scale[i] < 0 ? -tiny : tiny;
		}
	}
	b.scale_local(scale);
	p_node->set_transform(Transform3D(b, to_godot_position(t.position)));
}

void UnitySceneConverter::_add_node(Node3D *&r_primary, Node3D *p_node, const String &p_go_name, const String &p_suffix) {
	UnityImportReport::count("converted:" + p_suffix + " -> " + p_node->get_class());
	if (!r_primary) {
		r_primary = p_node;
		p_node->set_name(p_go_name);
	} else {
		p_node->set_name(p_suffix);
		r_primary->add_child(p_node, true);
	}
}

Ref<Texture2D> UnitySceneConverter::_load_texture(const Variant &p_ref) {
	const String guid = _ref_guid(p_ref);
	if (guid.is_empty()) {
		return Ref<Texture2D>();
	}
	const String tex_path = UnityProject::get_path(guid);
	if (tex_path.is_empty()) {
		if (guid.begins_with("0000000000000000")) {
			UnityImportReport::count("builtin:Unity's built-in texture has no file in the project and stays empty");
			return Ref<Texture2D>();
		}
		_warn("Texture with GUID " + guid + " was not found in the project.");
		return Ref<Texture2D>();
	}
	Ref<Texture2D> tex = ResourceLoader::load(tex_path, "Texture2D");
	if (tex.is_valid()) {
		return tex;
	}
	// Not imported yet (or format unsupported by the importer): read the image directly.
	Ref<Image> img = Image::load_from_file(tex_path);
	if (img.is_valid() && !img->is_empty()) {
		return ImageTexture::create_from_image(img);
	}
	_warn("Texture could not be loaded: " + tex_path);
	return Ref<Texture2D>();
}

Ref<Material> UnitySceneConverter::convert_material_file(const String &p_path, HashSet<String> *r_warnings) {
	UnitySceneConverter conv;
	conv.warnings = r_warnings;
	return conv._convert_material(p_path);
}

Ref<Material> UnitySceneConverter::_convert_material(const String &p_mat_path) {
	if (material_cache.has(p_mat_path)) {
		return material_cache[p_mat_path];
	}
	Vector<UnityYAML::Document> mdocs;
	if (UnityYAML::parse_file(p_mat_path, mdocs) != OK) {
		_warn("Material could not be read: " + p_mat_path);
		return Ref<Material>();
	}
	const UnityYAML::Document *mat = nullptr;
	for (const UnityYAML::Document &d : mdocs) {
		if (d.class_id == CLASS_MATERIAL) {
			mat = &d;
			break;
		}
	}
	if (!mat) {
		_warn("No material data in " + p_mat_path);
		return Ref<Material>();
	}

	Dictionary tex_envs;
	Dictionary floats;
	Dictionary colors;
	Dictionary saved = mat->data.get("m_SavedProperties", Dictionary());
	const char *kinds[3] = { "m_TexEnvs", "m_Floats", "m_Colors" };
	Dictionary *targets[3] = { &tex_envs, &floats, &colors };
	for (int k = 0; k < 3; k++) {
		Variant list = saved.get(kinds[k], Array());
		if (list.get_type() != Variant::ARRAY) {
			continue;
		}
		Array arr = list;
		for (const Variant &item : arr) {
			if (item.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary item_dict = item;
			for (const Variant &key : item_dict.get_key_list()) {
				(*targets[k])[key] = item_dict[key];
			}
		}
	}

	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_name(p_mat_path.get_file().get_basename());

	const String shader_path = UnityProject::get_path(_ref_guid(mat->data.get("m_Shader", Variant())));
	if (!shader_path.is_empty()) {
		UnityImportReport::count("shader:" + String(shader_path.get_extension() == "shadergraph" ? "Shader Graph" : "custom shader") + " replaced by StandardMaterial3D");
		_warn("Custom shader " + shader_path + " (used by " + UnityImportReport::mark(p_mat_path.get_file()) + ") was replaced by a StandardMaterial3D.", false);
	}

	Color albedo(1, 1, 1, 1);
	if (colors.has("_Color")) {
		albedo = UnityYAML::to_color(colors["_Color"]);
	} else if (colors.has("_BaseColor")) {
		albedo = UnityYAML::to_color(colors["_BaseColor"]);
	}
	m->set_albedo(albedo);

	auto tex_for = [&](const char *p_prop, Dictionary *r_env) -> Ref<Texture2D> {
		if (!tex_envs.has(p_prop)) {
			return Ref<Texture2D>();
		}
		Dictionary env = tex_envs[p_prop];
		if (r_env) {
			*r_env = env;
		}
		return _load_texture(env.get("m_Texture", Variant()));
	};

	Dictionary main_env;
	Ref<Texture2D> albedo_tex = tex_for("_MainTex", &main_env);
	if (albedo_tex.is_null()) {
		albedo_tex = tex_for("_BaseMap", &main_env);
	}
	// A custom shader names its main texture differently (_Tex, _BaseTex, _Diffuse ...): use the first picture that is not a normal, metallic, occlusion,
	// emission, detail or mask map, so that the surface is not left flat grey.
	String fallback_prop;
	if (albedo_tex.is_null()) {
		for (const Variant &key : tex_envs.get_key_list()) {
			const String prop = key;
			const String lower = prop.to_lower();
			if (lower.contains("bump") || lower.contains("normal") || lower.contains("metal") || lower.contains("occlusion") || lower.contains("emission") || lower.contains("detail") || lower.contains("mask") || lower.contains("parallax") || lower.contains("spec") || lower.contains("gloss") || lower.contains("height") || lower.contains("noise")) {
				continue;
			}
			Dictionary env = tex_envs[key];
			Ref<Texture2D> candidate = _load_texture(env.get("m_Texture", Variant()));
			if (candidate.is_valid()) {
				albedo_tex = candidate;
				main_env = env;
				fallback_prop = prop;
				break;
			}
		}
	}
	// A Shader Graph: follow the graph from its outputs and write the same fragment function as a Godot shader. A node that cannot be translated
	// keeps the single picture chosen above (and is reported), because stacking pictures without the graph's logic can look worse.
	if (!shader_path.is_empty() && shader_path.get_extension().to_lower() == "shadergraph") {
		// The keywords the material switched on (new files: m_ValidKeywords list, older ones: m_ShaderKeywords text) pick the branches of Keyword nodes,
		// so the translation is cached per graph and keyword set.
		HashSet<String> material_keywords;
		Vector<String> keyword_list;
		Variant valid = mat->data.get("m_ValidKeywords", Variant());
		if (valid.get_type() == Variant::ARRAY) {
			for (const Variant &kv : Array(valid)) {
				keyword_list.push_back(String(kv));
			}
		}
		Variant older = mat->data.get("m_ShaderKeywords", Variant());
		if (older.get_type() == Variant::STRING) {
			for (const String &kw : String(older).split(" ", false)) {
				keyword_list.push_back(kw);
			}
		}
		keyword_list.sort();
		for (const String &kw : keyword_list) {
			material_keywords.insert(kw);
		}
		const String cache_key = shader_path + "|" + String(",").join(keyword_list);
		const bool first_read = !shader_graph_cache.has(cache_key);
		if (first_read) {
			shader_graph_cache[cache_key] = UnityShaderGraph::translate(shader_path, [](const String &p_guid) -> String { return UnityProject::get_path(p_guid); }, &material_keywords);
		}
		const UnityShaderGraph::Result &graph = shader_graph_cache[cache_key];
		const bool first_graph_read = !shader_graph_reported.has(shader_path);
		shader_graph_reported.insert(shader_path);
		if (first_graph_read) {
			for (const String &node_type : graph.node_types) {
				UnityImportReport::count("shadergraph:node " + node_type);
			}
			if (!graph.ok) {
				// Which graph is blocked by which nodes (the portrait graphs can be told apart by the file name).
				Vector<String> blockers;
				for (const String &node_type : graph.unsupported) {
					blockers.push_back(node_type);
				}
				blockers.sort();
				UnityImportReport::count("shadergraph:blocked " + shader_path.get_file() + " by " + String(", ").join(blockers));
			}
		}
		if (graph.ok) {
			Ref<Shader> shader;
			shader.instantiate();
			shader->set_code(graph.code);
			Ref<ShaderMaterial> sm;
			sm.instantiate();
			sm->set_name(p_mat_path.get_file().get_basename());
			sm->set_shader(shader);
			for (const UnityShaderGraph::Uniform &u : graph.uniforms) {
				if (u.type == "float") {
					sm->set_shader_parameter(u.name, floats.has(u.reference) ? UnityYAML::to_float(floats[u.reference]) : (real_t)(double)u.default_value);
				} else if (u.type == "sampler2D") {
					Ref<Texture2D> t;
					if (tex_envs.has(u.reference)) {
						t = _load_texture(Dictionary(tex_envs[u.reference]).get("m_Texture", Variant()));
					}
					if (t.is_null() && !u.default_texture_guid.is_empty()) {
						Dictionary ref;
						ref["guid"] = u.default_texture_guid;
						ref["fileID"] = 2800000;
						t = _load_texture(ref);
					}
					sm->set_shader_parameter(u.name, t);
				} else if (u.type == "color") {
					sm->set_shader_parameter(u.name, colors.has(u.reference) ? UnityYAML::to_color(colors[u.reference]) : (Color)u.default_value);
				} else {
					Vector4 vec = u.default_value;
					if (colors.has(u.reference)) {
						const Color col = UnityYAML::to_color(colors[u.reference]);
						vec = Vector4(col.r, col.g, col.b, col.a);
					}
					if (u.type == "vec2") {
						sm->set_shader_parameter(u.name, Vector2(vec.x, vec.y));
					} else if (u.type == "vec3") {
						sm->set_shader_parameter(u.name, Vector3(vec.x, vec.y, vec.z));
					} else {
						sm->set_shader_parameter(u.name, vec);
					}
				}
			}
			for (const String &ignored : graph.ignored) {
				UnityImportReport::count("shadergraph:output not used: " + ignored);
			}
			UnityImportReport::count("shadergraph:translated to a Godot shader");
			material_cache[p_mat_path] = sm;
			return sm;
		}
		if (first_graph_read && !graph.compile_error.is_empty()) {
			UnityImportReport::count("shadergraph:generated shader rejected: " + graph.compile_error);
		}
		if (first_graph_read) {
			for (const String &node_type : graph.unsupported) {
				UnityImportReport::count("shadergraph:unsupported " + node_type);
			}
		}
		UnityImportReport::count("shadergraph:not translated (one picture kept)");
	}
	if (OS::get_singleton()->get_environment("GODOTN_UNITY_TRACE").contains("materials")) {
		String line = "material " + p_mat_path.get_file() + " shader " + (shader_path.is_empty() ? String("(built-in or unresolved)") : shader_path.get_file()) + ": ";
		for (const Variant &key : tex_envs.get_key_list()) {
			Dictionary env = tex_envs[key];
			Dictionary ref = env.get("m_Texture", Dictionary());
			const String guid = String(ref.get("guid", ""));
			line += String(key) + "=" + (guid.is_empty() || guid == "00000000000000000000000000000000" ? String("none") : (UnityProject::get_path(guid).is_empty() ? String("unresolved guid") : UnityProject::get_path(guid).get_file())) + " ";
		}
		line += "| colors ";
		for (const Variant &key : colors.get_key_list()) {
			line += String(key) + " ";
		}
		line += String("| albedo texture ") + (albedo_tex.is_valid() ? (fallback_prop.is_empty() ? String("main") : "fallback " + fallback_prop) : String("none"));
		print_line("[unity trace] " + line);
	}
	if (albedo_tex.is_valid()) {
		m->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, albedo_tex);
		Vector2 tiling = UnityYAML::to_vector2(main_env.get("m_Scale", Variant()), Vector2(1, 1));
		Vector2 offset = UnityYAML::to_vector2(main_env.get("m_Offset", Variant()), Vector2());
		m->set_uv1_scale(Vector3(tiling.x, tiling.y, 1));
		m->set_uv1_offset(Vector3(offset.x, offset.y, 0));
	}

	m->set_metallic(UnityYAML::to_float(floats.get("_Metallic", 0.0)));
	if (floats.has("_Glossiness")) {
		m->set_roughness(1.0 - UnityYAML::to_float(floats["_Glossiness"], 0.5));
	} else if (floats.has("_Smoothness")) {
		m->set_roughness(1.0 - UnityYAML::to_float(floats["_Smoothness"], 0.5));
	}

	Ref<Texture2D> metal_tex = tex_for("_MetallicGlossMap", nullptr);
	if (metal_tex.is_valid()) {
		m->set_texture(BaseMaterial3D::TEXTURE_METALLIC, metal_tex);
		m->set_metallic_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
		m->set_metallic(1.0);
		_warn("Metallic/smoothness map of " + UnityImportReport::mark(p_mat_path.get_file()) + ": only the metallic (red) channel is used, smoothness is not converted.");
	}

	Ref<Texture2D> normal_tex = tex_for("_BumpMap", nullptr);
	if (normal_tex.is_valid()) {
		m->set_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING, true);
		m->set_texture(BaseMaterial3D::TEXTURE_NORMAL, normal_tex);
		m->set_normal_scale(UnityYAML::to_float(floats.get("_BumpScale", 1.0), 1.0));
	}

	Ref<Texture2D> ao_tex = tex_for("_OcclusionMap", nullptr);
	if (ao_tex.is_valid()) {
		m->set_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION, true);
		m->set_texture(BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, ao_tex);
	}

	Variant keywords = mat->data.get("m_ShaderKeywords", "");
	const String keyword_text = keywords.get_type() == Variant::STRING ? String(keywords) : String();
	Color emission = colors.has("_EmissionColor") ? UnityYAML::to_color(colors["_EmissionColor"], Color(0, 0, 0, 1)) : Color(0, 0, 0, 1);
	Ref<Texture2D> emission_tex = tex_for("_EmissionMap", nullptr);
	if (keyword_text.contains("_EMISSION") || emission_tex.is_valid()) {
		if (emission.r > 0 || emission.g > 0 || emission.b > 0 || emission_tex.is_valid()) {
			m->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
			m->set_emission(Color(emission.r, emission.g, emission.b));
			if (emission_tex.is_valid()) {
				m->set_texture(BaseMaterial3D::TEXTURE_EMISSION, emission_tex);
			}
		}
	}

	const int mode = (int)UnityYAML::to_float(floats.get("_Mode", 0));
	const bool urp_transparent = UnityYAML::to_float(floats.get("_Surface", 0)) > 0.5;
	if (mode == 1 || UnityYAML::to_float(floats.get("_AlphaClip", 0)) > 0.5 || keyword_text.contains("_ALPHATEST_ON")) {
		m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
		m->set_alpha_scissor_threshold(UnityYAML::to_float(floats.get("_Cutoff", 0.5), 0.5));
	} else if (mode >= 2 || urp_transparent || keyword_text.contains("_ALPHABLEND_ON") || keyword_text.contains("_ALPHAPREMULTIPLY_ON")) {
		m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	}

	if (floats.has("_Cull") && UnityYAML::to_int(floats["_Cull"], 2) == 0) {
		m->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	}

	material_cache[p_mat_path] = m;
	return m;
}

Ref<Material> UnitySceneConverter::_load_material(const Variant &p_ref) {
	const String guid = _ref_guid(p_ref);
	if (guid.is_empty() || guid == BUILTIN_GUID || guid == UnityProject::BUILTIN_EXTRA_GUID) {
		return Ref<Material>();
	}
	const String mat_path = UnityProject::get_path(guid);
	if (mat_path.is_empty()) {
		_warn("Material with GUID " + guid + " was not found in the project.");
		return Ref<Material>();
	}
	if (mat_path.get_extension().to_lower() == "mat") {
		return _convert_material(mat_path);
	}
	// A material embedded in a model: let Godot's own import handle it.
	return Ref<Material>();
}

Ref<Mesh> UnitySceneConverter::_load_mesh(const Variant &p_ref) {
	const String guid = _ref_guid(p_ref);
	const int64_t file_id = _ref_id(p_ref);
	if (guid == BUILTIN_GUID) {
		switch (file_id) {
			case 10202: {
				Ref<BoxMesh> m;
				m.instantiate();
				return m;
			}
			case 10206: {
				Ref<CylinderMesh> m;
				m.instantiate();
				m->set_height(2.0);
				m->set_top_radius(0.5);
				m->set_bottom_radius(0.5);
				return m;
			}
			case 10207: {
				Ref<SphereMesh> m;
				m.instantiate();
				m->set_radius(0.5);
				m->set_height(1.0);
				return m;
			}
			case 10208: {
				Ref<CapsuleMesh> m;
				m.instantiate();
				m->set_radius(0.5);
				m->set_height(2.0);
				return m;
			}
			case 10209: {
				Ref<PlaneMesh> m;
				m.instantiate();
				m->set_size(Size2(10, 10));
				return m;
			}
			case 10210: {
				Ref<QuadMesh> m;
				m.instantiate();
				m->set_size(Size2(1, 1));
				return m;
			}
			default:
				_warn("Unknown built-in Unity mesh " + itos(file_id));
				return Ref<Mesh>();
		}
	}
	if (guid.is_empty()) {
		return Ref<Mesh>();
	}
	const String mesh_path = UnityProject::get_path(guid);
	if (mesh_path.is_empty()) {
		_warn("Mesh with GUID " + guid + " was not found in the project.");
		return Ref<Mesh>();
	}
	Ref<PackedScene> model = ResourceLoader::load(mesh_path, "PackedScene");
	Ref<Mesh> direct = ResourceLoader::load(mesh_path, "Mesh");
	if (direct.is_valid()) {
		return direct;
	}
	if (model.is_null()) {
		_warn("Model could not be loaded (not imported yet or unsupported format): " + mesh_path);
		return Ref<Mesh>();
	}
	Node *inst = model->instantiate();
	Vector<MeshInstance3D *> meshes;
	LocalVector<Node *> stack;
	stack.push_back(inst);
	while (!stack.is_empty()) {
		Node *n = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n);
		if (mi && mi->get_mesh().is_valid()) {
			meshes.push_back(mi);
		}
		for (int i = n->get_child_count() - 1; i >= 0; i--) {
			stack.push_back(n->get_child(i));
		}
	}
	Ref<Mesh> result;
	const String wanted = UnityProject::get_sub_asset_name(mesh_path, file_id);
	for (MeshInstance3D *mi : meshes) {
		if (!wanted.is_empty() && (String(mi->get_name()) == wanted || mi->get_mesh()->get_name() == wanted)) {
			result = mi->get_mesh();
			break;
		}
	}
	if (result.is_null() && !meshes.is_empty()) {
		// Fall back to the mesh index encoded in the file id (4300000 + 2 * index).
		int64_t index = (file_id - 4300000) / 2;
		if (index < 0 || index >= meshes.size()) {
			index = 0;
		}
		result = meshes[index]->get_mesh();
		if (!wanted.is_empty() || meshes.size() > 1) {
			_warn("Mesh '" + wanted + "' was not found by name in " + mesh_path + "; used mesh #" + itos(index) + " instead.");
		}
	}
	if (result.is_valid()) {
		result = result->duplicate(true);
	} else {
		_warn("No mesh found in " + mesh_path);
	}
	memdelete(inst);
	return result;
}

bool UnitySceneConverter::_load_skinned_mesh(const Variant &p_ref, Ref<Mesh> &r_mesh, Ref<Skin> &r_skin, Skeleton3D *&r_skeleton) {
	r_skeleton = nullptr;
	const String guid = _ref_guid(p_ref);
	const int64_t file_id = _ref_id(p_ref);
	if (guid.is_empty() || guid == BUILTIN_GUID) {
		return false;
	}
	const String mesh_path = UnityProject::get_path(guid);
	if (mesh_path.is_empty()) {
		return false;
	}
	Ref<PackedScene> model = ResourceLoader::load(mesh_path, "PackedScene");
	if (model.is_null()) {
		return false;
	}
	Node *inst = model->instantiate();
	Vector<MeshInstance3D *> meshes;
	LocalVector<Node *> stack;
	stack.push_back(inst);
	while (!stack.is_empty()) {
		Node *n = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n);
		if (mi && mi->get_mesh().is_valid()) {
			meshes.push_back(mi);
		}
		for (int i = n->get_child_count() - 1; i >= 0; i--) {
			stack.push_back(n->get_child(i));
		}
	}
	MeshInstance3D *chosen = nullptr;
	const String wanted = UnityProject::get_sub_asset_name(mesh_path, file_id);
	for (MeshInstance3D *mi : meshes) {
		if (!wanted.is_empty() && (String(mi->get_name()) == wanted || mi->get_mesh()->get_name() == wanted)) {
			chosen = mi;
			break;
		}
	}
	if (!chosen && !meshes.is_empty()) {
		int64_t index = (file_id - 4300000) / 2;
		if (index < 0 || index >= meshes.size()) {
			index = 0;
		}
		chosen = meshes[index];
	}
	bool ok = false;
	Skeleton3D *source = chosen && chosen->get_skin().is_valid() ? Object::cast_to<Skeleton3D>(chosen->get_node_or_null(chosen->get_skeleton_path())) : nullptr;
	if (source && source->get_bone_count() > 0) {
		Skeleton3D *copy = memnew(Skeleton3D);
		for (int i = 0; i < source->get_bone_count(); i++) {
			copy->add_bone(source->get_bone_name(i));
		}
		for (int i = 0; i < source->get_bone_count(); i++) {
			copy->set_bone_parent(i, source->get_bone_parent(i));
			copy->set_bone_rest(i, source->get_bone_rest(i));
			copy->set_bone_pose_position(i, source->get_bone_rest(i).origin);
			copy->set_bone_pose_rotation(i, source->get_bone_rest(i).basis.get_rotation_quaternion());
			copy->set_bone_pose_scale(i, source->get_bone_rest(i).basis.get_scale());
		}
		// The place of the skeleton inside the model (armature nodes carry the unit scale of some formats).
		Transform3D place;
		for (Node *n = source; n && n != inst; n = n->get_parent()) {
			Node3D *n3 = Object::cast_to<Node3D>(n);
			if (n3) {
				place = n3->get_transform() * place;
			}
		}
		copy->set_transform(place);
		r_skeleton = copy;
		r_skin = chosen->get_skin()->duplicate();
		r_mesh = chosen->get_mesh()->duplicate(true);
		ok = true;
	}
	memdelete(inst);
	return ok;
}

static void _collect_volumes(Node *p_node, Vector<Dictionary> &r_out) {
	if (p_node->has_meta("unity_volume")) {
		r_out.push_back(p_node->get_meta("unity_volume"));
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_volumes(p_node->get_child(i), r_out);
	}
}

static void _collect_vcams(Node *p_node, Vector<Node3D *> &r_out) {
	if (p_node->has_meta("unity_vcam")) {
		if (Node3D *n = Object::cast_to<Node3D>(p_node)) {
			r_out.push_back(n);
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_vcams(p_node->get_child(i), r_out);
	}
}

static Camera3D *_first_camera(Node *p_node) {
	if (Camera3D *c = Object::cast_to<Camera3D>(p_node)) {
		return c;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		if (Camera3D *c = _first_camera(p_node->get_child(i))) {
			return c;
		}
	}
	return nullptr;
}

static bool _active_in_hierarchy(const Node3D *p_node, const Node *p_root) {
	for (const Node *n = p_node; n && n != p_root->get_parent(); n = n->get_parent()) {
		if (const Node3D *n3 = Object::cast_to<Node3D>(n)) {
			if (!n3->is_visible()) {
				return false;
			}
		}
	}
	return true;
}

// The virtual camera with the highest priority among the active ones is live at the start: its pose and lens go to the scene's
// camera, and its follow target is stored on the camera as a path (meta unity_follow; 2D scenes turn it into a RemoteTransform2D).
void UnitySceneConverter::_apply_cinemachine(Node *p_root) {
	Vector<Node3D *> vcams;
	_collect_vcams(p_root, vcams);
	if (vcams.is_empty()) {
		return;
	}
	Node3D *live = nullptr;
	int best = INT_MIN;
	for (Node3D *n : vcams) {
		const Dictionary v = n->get_meta("unity_vcam");
		if (!(bool)v.get("enabled", true) || !_active_in_hierarchy(n, p_root)) {
			continue;
		}
		if ((int)v.get("priority", 0) > best) {
			best = v.get("priority", 0);
			live = n;
		}
	}
	Camera3D *cam = _first_camera(p_root);
	if (!live) {
		UnityImportReport::count("warning:Cinemachine: no active virtual camera, the scene camera keeps its own pose");
		return;
	}
	if (!cam) {
		UnityImportReport::count("warning:Cinemachine: the scene has virtual cameras but no camera object");
		return;
	}
	const Dictionary v = live->get_meta("unity_vcam");
	if (live->is_inside_tree() && cam->is_inside_tree()) {
		cam->set_global_transform(live->get_global_transform());
	} else {
		// Not in a tree yet: compose the transforms up to the root by hand.
		auto world = [&](const Node3D *p_n) {
			Transform3D t;
			for (const Node *n = p_n; n && n != p_root->get_parent(); n = n->get_parent()) {
				if (const Node3D *n3 = Object::cast_to<Node3D>(n)) {
					t = n3->get_transform() * t;
				}
			}
			return t;
		};
		const Transform3D target = world(live);
		const Node3D *parent = Object::cast_to<Node3D>(cam->get_parent());
		cam->set_transform((parent ? world(parent) : Transform3D()).affine_inverse() * target);
	}
	cam->set_near(v.get("near", 0.3));
	cam->set_far(v.get("far", 1000.0));
	if (cam->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
		cam->set_size((double)v.get("ortho_size", 5.0) * 2.0);
	} else {
		cam->set_fov(v.get("fov", 60.0));
	}
	UnityImportReport::count("converted:Cinemachine live virtual camera -> scene camera pose and lens");
	const int64_t follow = v.get("follow", 0);
	if (follow != 0) {
		Node3D **t = transform_nodes.getptr(follow);
		if (t && *t) {
			cam->set_meta("unity_follow", String(p_root->get_path_to(*t)));
			UnityImportReport::count("converted:Cinemachine follow target (2D scenes: the camera follows it; damping, dead zone and offsets are not converted)");
		}
	}
}

// Global volumes in priority order (the highest wins) change the scene's environment: bloom, tone mapper, color adjustments.
void UnitySceneConverter::_apply_volumes(Node *p_root) {
	Vector<Dictionary> volumes;
	_collect_volumes(p_root, volumes);
	struct ByPriority {
		bool operator()(const Dictionary &a, const Dictionary &b) const {
			return (double)a.get("priority", 0.0) < (double)b.get("priority", 0.0);
		}
	};
	volumes.sort_custom<ByPriority>();
	WorldEnvironment *we = Object::cast_to<WorldEnvironment>(p_root->find_child("WorldEnvironment", false, false));
	for (const Dictionary &v : volumes) {
		const String profile = v.get("profile", "");
		if (!(bool)v.get("global", true) || !(bool)v.get("enabled", true) || (double)v.get("weight", 1.0) <= 0.0 || profile.is_empty()) {
			if (!(bool)v.get("global", true)) {
				UnityImportReport::count("component:Volume local volume (blend by position is not converted)");
			}
			continue;
		}
		if (!we) {
			Ref<Environment> env;
			env.instantiate();
			we = memnew(WorldEnvironment);
			we->set_name("WorldEnvironment");
			we->set_environment(env);
			p_root->add_child(we, true);
		}
		Ref<CameraAttributesPractical> attrs = Ref<CameraAttributesPractical>(we->get_camera_attributes());
		Ref<Resource> post;
		UnityVolumeConverter::apply_profile(profile, we->get_environment(), attrs, post);
		if (attrs.is_valid() && we->get_camera_attributes() != attrs) {
			we->set_camera_attributes(attrs);
		}
		if (post.is_valid() && ClassDB::class_exists("PostProcessVolume3D")) {
			// Vignette, chromatic aberration and film grain: one volume node per Unity volume, with its priority and weight.
			Node3D *pv = Object::cast_to<Node3D>(ClassDB::instantiate("PostProcessVolume3D"));
			if (pv) {
				pv->set_name("PostProcessVolume");
				pv->set("global", true);
				pv->set("priority", v.get("priority", 0.0));
				pv->set("weight", v.get("weight", 1.0));
				pv->set("profile", post);
				p_root->add_child(pv, true);
			}
		}
	}
}

void UnitySceneConverter::_set_owner(Node *p_node, Node *p_owner) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *c = p_node->get_child(i);
		c->set_owner(p_owner);
		_set_owner(c, p_owner);
	}
}

Node3D *UnitySceneConverter::_build_game_object(const UnityYAML::Document &p_go) {
	const String go_name = String(p_go.data.get("m_Name", "GameObject"));

	Vector<const UnityYAML::Document *> comps;
	Variant list = p_go.data.get("m_Component", Array());
	if (list.get_type() == Variant::ARRAY) {
		Array arr = list;
		for (const Variant &entry : arr) {
			if (entry.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary e = entry;
			const UnityYAML::Document *c = _doc(_ref_id(e.get("component", Variant())));
			if (c && !removed_components.has(c->file_id)) {
				comps.push_back(c);
			}
		}
	}

	Node3D *primary = nullptr;
	loose_shapes_out.clear();
	_add_components(p_go, go_name, primary, comps);
	if (!primary) {
		primary = memnew(Node3D);
		primary->set_name(go_name);
	}
	if (!loose_shapes_out.is_empty()) {
		PendingCompound pc;
		pc.node = primary;
		pc.shapes = loose_shapes_out;
		pc.layer = loose_layer_out;
		pc.mask = loose_mask_out;
		pending_compounds.push_back(pc);
		loose_shapes_out.clear();
	}
	if (UnityYAML::to_int(p_go.data.get("m_IsActive", 1), 1) == 0) {
		primary->set_visible(false);
		primary->set_process_mode(Node::PROCESS_MODE_DISABLED); // An inactive object has no physics and no scripts either.
	}
	{
		Array builtin;
		for (const UnityYAML::Document *c : comps) {
			if (const char *name = runtime_component_name(c->class_id)) {
				builtin.push_back(String(name));
			}
		}
		if (!builtin.is_empty()) {
			primary->set_meta("unity_builtin_components", builtin);
		}
	}
	if (p_go.data.has("m_TagString")) {
		const String tag = p_go.data["m_TagString"];
		if (tag != "Untagged") {
			primary->set_meta("unity_tag", tag);
			primary->add_to_group(tag, true); // Also a Godot group, so the tag can be looked up either way.
		}
	}
	if (p_go.data.has("m_Layer")) {
		primary->set_meta("unity_layer", UnityYAML::to_int(p_go.data["m_Layer"]));
	}

	TRS trs;
	for (const UnityYAML::Document *c : comps) {
		if (c->class_id == CLASS_TRANSFORM || c->class_id == CLASS_RECT_TRANSFORM) {
			trs.position = UnityYAML::to_vector3(c->data.get("m_LocalPosition", Variant()));
			trs.rotation = UnityYAML::to_quaternion(c->data.get("m_LocalRotation", Variant()));
			trs.scale = UnityYAML::to_vector3(c->data.get("m_LocalScale", Variant()), Vector3(1, 1, 1));
			transform_nodes[c->file_id] = primary;
		}
	}
	if (trs.scale.x == 0.0 || trs.scale.y == 0.0 || trs.scale.z == 0.0) {
		// Unity files hide parts by scaling them to zero (an animation scales them up again): kept as a meta for the probes and named in the report.
		primary->set_meta("unity_file_scale", trs.scale);
		static int reported = 0;
		if (reported++ < 40) {
			UnityImportReport::count("warning:3D object with a scale of zero in the scene file: " + UnityImportReport::mark(String(primary->get_name())) + " " + String(Variant(trs.scale)));
		}
	}
	node_trs[primary] = trs;
	_apply_trs(primary);
	go_nodes[p_go.file_id] = primary;
	for (const UnityYAML::Document *c : comps) {
		component_nodes[c->file_id] = primary;
	}
	return primary;
}

void UnitySceneConverter::_add_components(const UnityYAML::Document &p_go, const String &p_name, Node3D *&r_primary, const Vector<const UnityYAML::Document *> &p_components) {
	// Physics: bodies, colliders, joints (see UnityPhysicsConverter).
	{
		const int layer = (int)UnityYAML::to_int(p_go.data.get("m_Layer", 0));
		UnityPhysicsConverter::Result3D phys = physics.convert_3d(p_components, p_name, layer, _has_rigidbody_ancestor(p_go));
		if (phys.body) {
			_add_node(r_primary, phys.body, p_name, phys.body_suffix);
		}
		loose_shapes_out = phys.loose_shapes;
		loose_layer_out = phys.loose_layer;
		loose_mask_out = phys.loose_mask;
		for (const UnityYAML::Document *c : p_components) {
			if (c->class_id != UnityPhysicsConverter::CLASS_HINGE_JOINT) {
				continue;
			}
			if (!Object::cast_to<RigidBody3D>(r_primary)) {
				_warn("HingeJoint on '" + p_name + "' needs a Rigidbody on the same object; skipped.");
				continue;
			}
			PendingJoint pj;
			pj.joint = physics.convert_hinge_joint(*c, pj.connected_body);
			pj.joint->set_name("HingeJoint3D");
			r_primary->add_child(pj.joint, true);
			pending_joints.push_back(pj);
		}
		for (const UnityYAML::Document *c : p_components) {
			if (c->class_id != UnityPhysicsConverter::CLASS_WHEEL_COLLIDER) {
				continue;
			}
			if (!r_primary) {
				r_primary = memnew(Node3D);
				r_primary->set_name(p_name);
			}
			const bool has_body = Object::cast_to<RigidBody3D>(r_primary) || _has_rigidbody_ancestor(p_go);
			r_primary->add_child(physics.convert_wheel_collider(*c, p_name, has_body), true);
		}
	}

	// Rendering, lights, cameras, audio.
	Vector<const UnityYAML::Document *> components_2d; // Stashed for the 2D rebuild, see Unity2DConverter.
	for (const UnityYAML::Document *c : p_components) {
		switch (c->class_id) {
			case CLASS_MESH_FILTER: {
				// Handled together with the renderer below.
			} break;
			case CLASS_MESH_RENDERER:
			case CLASS_SKINNED_MESH_RENDERER: {
				Ref<Mesh> mesh;
				Skeleton3D *skeleton = nullptr;
				Ref<Skin> skin;
				if (c->class_id == CLASS_SKINNED_MESH_RENDERER) {
					if (_load_skinned_mesh(c->data.get("m_Mesh", Variant()), mesh, skin, skeleton)) {
						UnityImportReport::count("converted:SkinnedMeshRenderer -> Skeleton3D + MeshInstance3D with skin");
						_warn("SkinnedMeshRenderer on '" + p_name + "': the model's skeleton and skin come from the model file; the bone GameObjects of the prefab drive the pose where their names match the skeleton's bones.", false);
					} else {
						mesh = _load_mesh(c->data.get("m_Mesh", Variant()));
						UnityImportReport::count("converted:SkinnedMeshRenderer (no skeleton found in the model) -> MeshInstance3D");
						_warn("SkinnedMeshRenderer on '" + p_name + "': imported as a static mesh (no skinned model found for it).");
					}
				} else {
					for (const UnityYAML::Document *f : p_components) {
						if (f->class_id == CLASS_MESH_FILTER) {
							mesh = _load_mesh(f->data.get("m_Mesh", Variant()));
						}
					}
				}
				MeshInstance3D *mi = memnew(MeshInstance3D);
				if (mesh.is_valid()) {
					mi->set_mesh(mesh);
				}
				Variant mats = c->data.get("m_Materials", Array());
				if (mats.get_type() == Variant::ARRAY) {
					Array arr = mats;
					for (int i = 0; i < arr.size(); i++) {
						Ref<Material> mat = _load_material(arr[i]);
						if (mat.is_valid() && (mesh.is_null() || i < mesh->get_surface_count())) {
							mi->set_surface_override_material(i, mat);
						}
					}
				}
				if (UnityYAML::to_int(c->data.get("m_CastShadows", 1), 1) == 0) {
					mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
				}
				if (UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) == 0) {
					mi->set_visible(false);
				}
				{
					Vector<String> gi_notes;
					UnityLightingConverter::apply_renderer(mi, p_go.data, c->data, gi_notes);
					for (const String &n : gi_notes) {
						_warn(n + " (" + p_name + ")");
					}
				}
				if (skeleton && c->class_id == CLASS_SKINNED_MESH_RENDERER) {
					Array bone_refs = c->data.get("m_Bones", Array());
					if (!bone_refs.is_empty()) {
						PendingSkin ps;
						ps.skeleton = skeleton;
						ps.bones = bone_refs;
						ps.skin = skin;
						pending_skins.push_back(ps);
					}
					Array blend_weights = c->data.get("m_BlendShapeWeights", Array());
					if (!blend_weights.is_empty()) {
						UnityImportReport::count("warning:SkinnedMeshRenderer with blend shape weights (the weights are not driven)");
					}
				}
				if (skeleton) {
					mi->set_name("Mesh");
					mi->set_skin(skin);
					skeleton->add_child(mi, true);
					mi->set_skeleton_path(NodePath(".."));
					_add_node(r_primary, skeleton, p_name, "Skeleton");
				} else {
					_add_node(r_primary, mi, p_name, "Mesh");
				}
			} break;
			case CLASS_LIGHT: {
				const int type = (int)UnityYAML::to_int(c->data.get("m_Type", 2), 2);
				Light3D *light = nullptr;
				if (type == 1) {
					light = memnew(DirectionalLight3D);
				} else if (type == 0) {
					SpotLight3D *s = memnew(SpotLight3D);
					s->set_param(Light3D::PARAM_SPOT_ANGLE, UnityYAML::to_float(c->data.get("m_SpotAngle", 30.0), 30.0) * 0.5);
					s->set_param(Light3D::PARAM_RANGE, UnityYAML::to_float(c->data.get("m_Range", 10.0), 10.0));
					light = s;
				} else {
					OmniLight3D *o = memnew(OmniLight3D);
					o->set_param(Light3D::PARAM_RANGE, UnityYAML::to_float(c->data.get("m_Range", 10.0), 10.0));
					light = o;
					if (type == 3 || type == 4) {
						_warn("Area light on '" + p_name + "' was converted to an omni light.");
					}
				}
				light->set_color(UnityYAML::to_color(c->data.get("m_Color", Variant())));
				light->set_param(Light3D::PARAM_ENERGY, UnityYAML::to_float(c->data.get("m_Intensity", 1.0), 1.0));
				Dictionary shadows = c->data.get("m_Shadows", Dictionary());
				light->set_shadow(UnityYAML::to_int(shadows.get("m_Type", 0)) != 0);
				{
					Vector<String> gi_notes;
					if (UnityLightingConverter::apply_light(light, c->data, gi_notes)) {
						baked_light_count++;
					}
					for (const String &n : gi_notes) {
						_warn(n + " (" + p_name + ")");
					}
				}
				_add_node(r_primary, light, p_name, "Light");
			} break;
			case CLASS_CAMERA: {
				Camera3D *cam = memnew(Camera3D);
				cam->set_near(UnityYAML::to_float(c->data.get("near clip plane", 0.3), 0.3));
				cam->set_far(UnityYAML::to_float(c->data.get("far clip plane", 1000.0), 1000.0));
				if (UnityYAML::to_int(c->data.get("orthographic", 0)) != 0) {
					cam->set_projection(Camera3D::PROJECTION_ORTHOGONAL);
					cam->set_size(UnityYAML::to_float(c->data.get("orthographic size", 5.0), 5.0) * 2.0);
				} else {
					cam->set_fov(UnityYAML::to_float(c->data.get("field of view", 60.0), 60.0));
				}
				// What the camera draws and how: kept for the 2D rebuild and the compatibility layer. A URP overlay camera and a camera
				// that renders into a texture are not the view of the scene.
				Dictionary cam_info;
				cam_info["clear_flags"] = (int)UnityYAML::to_int(c->data.get("m_ClearFlags", 1), 1);
				cam_info["orthographic"] = cam->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
				cam_info["ortho_size"] = UnityYAML::to_float(c->data.get("orthographic size", 5.0), 5.0);
				cam_info["fov"] = UnityYAML::to_float(c->data.get("field of view", 60.0), 60.0);
				cam_info["depth"] = UnityYAML::to_float(c->data.get("m_Depth", 0.0), 0.0);
				cam_info["enabled"] = UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) != 0;
				if (c->data.has("m_BackGroundColor") && c->data["m_BackGroundColor"].get_type() == Variant::DICTIONARY) {
					const Dictionary bg = c->data["m_BackGroundColor"];
					cam_info["background"] = Color(UnityYAML::to_float(bg.get("r", 0.0), 0.0), UnityYAML::to_float(bg.get("g", 0.0), 0.0), UnityYAML::to_float(bg.get("b", 0.0), 0.0), 1.0);
					// Unity's default camera colour has alpha 0, and a window or an ordinary screen ignores it; only a texture target keeps it.
					cam_info["background_alpha"] = UnityYAML::to_float(bg.get("a", 1.0), 1.0);
				}
				if (c->data.has("m_CullingMask") && c->data["m_CullingMask"].get_type() == Variant::DICTIONARY) {
					cam_info["culling_mask"] = UnityYAML::to_int(Dictionary(c->data["m_CullingMask"]).get("m_Bits", 0xFFFFFFFF));
				}
				const Variant target_texture = c->data.get("m_TargetTexture", Variant());
				bool renders_to_texture = target_texture.get_type() == Variant::DICTIONARY && !_ref_guid(target_texture).is_empty();
				cam_info["target_texture"] = target_texture.get_type() == Variant::DICTIONARY ? ("guid " + (_ref_guid(target_texture).is_empty() ? String("none") : _ref_guid(target_texture)) + ", file id " + itos(_ref_id(target_texture))) : String("not in the scene file");
				bool overlay = false;
				cam_info["file_id"] = (int64_t)c->file_id;
				for (const UnityYAML::Document *other : p_components) {
					if (other->class_id == CLASS_MONO_BEHAVIOUR && _ref_guid(other->data.get("m_Script", Variant())) == "a79441f348de89743a2939f4d699eac1") {
						// The URP camera data: camera type, the stack of a base camera, and what an overlay does.
						overlay = UnityYAML::to_int(other->data.get("m_CameraType", 0), 0) == 1;
						cam_info["clear_depth"] = UnityYAML::to_int(other->data.get("m_ClearDepth", 1), 1) != 0;
						cam_info["render_shadows"] = UnityYAML::to_int(other->data.get("m_RenderShadows", 1), 1) != 0;
						cam_info["post_processing"] = UnityYAML::to_int(other->data.get("m_RenderPostProcessing", 0), 0) != 0;
						const Variant stack_list = other->data.get("m_Cameras", Variant());
						if (stack_list.get_type() == Variant::ARRAY) {
							Array ids;
							for (const Variant &entry : Array(stack_list)) {
								const int64_t id = _ref_id(entry);
								if (id != 0) {
									ids.push_back(id);
								}
							}
							if (!ids.is_empty()) {
								cam_info["stack"] = ids;
							}
						}
					}
				}
				cam_info["overlay"] = overlay;
				cam_info["render_texture"] = renders_to_texture;
				cam->set_meta("unity_camera", cam_info);
				if (!overlay) {
					// What the camera shows where it sees nothing (m_ClearFlags). An overlay never clears colour, so its background stays unset.
					const int clear_flags = cam_info["clear_flags"];
					Color bg_color = cam_info.has("background") ? (Color)cam_info["background"] : Color(0.19, 0.3, 0.47, 1);
					if (renders_to_texture && cam_info.has("background_alpha")) {
						bg_color.a = cam_info["background_alpha"];
					}
					cam->set_background_color(bg_color);
					if (clear_flags == 1) {
						cam->set_background_mode(Camera3D::BACKGROUND_SKY);
					} else if (clear_flags == 2) {
						cam->set_background_mode(Camera3D::BACKGROUND_COLOR);
					} else {
						UnityImportReport::count("warning:camera clear flags Depth only / Don't clear on a base camera: one camera draws per view here, so the view is cleared as usual (flags kept in meta unity_camera)");
					}
				}
				if (renders_to_texture) {
					if (!overlay && ClassDB::class_exists("UnityRenderTextureLink")) {
						// The camera draws into a SubViewport (tagged with the asset's guid, shown by the RawImages that use it); a RemoteTransform3D
						// moves the real camera with this one. This node stays as the object and is never current.
						const String rt_guid = _ref_guid(target_texture);
						Vector2i rt_size(256, 256);
						Vector<UnityYAML::Document> rt_docs;
						const String rt_path = UnityProject::get_path(rt_guid);
						if (!rt_path.is_empty() && UnityYAML::parse_file(rt_path, rt_docs) == OK) {
							for (const UnityYAML::Document &rd : rt_docs) {
								if (rd.data.has("m_Width") && rd.data.has("m_Height")) {
									rt_size = Vector2i(MAX(1, (int)UnityYAML::to_int(rd.data["m_Width"], 256)), MAX(1, (int)UnityYAML::to_int(rd.data["m_Height"], 256)));
									break;
								}
							}
						}
						SubViewport *rt_view = memnew(SubViewport);
						rt_view->set_name("RenderTexture");
						rt_view->set_size(rt_size);
						rt_view->set_transparent_background(true);
						rt_view->set_update_mode(SubViewport::UPDATE_ALWAYS);
						rt_view->set_meta("unity_render_texture", rt_guid);
						Camera3D *rt_cam = Object::cast_to<Camera3D>(cam->duplicate());
						rt_cam->set_name("Camera");
						rt_cam->set_current(true);
						rt_view->add_child(rt_cam);
						cam->add_child(rt_view, true);
						RemoteTransform3D *link = memnew(RemoteTransform3D);
						link->set_name("CameraLink");
						cam->add_child(link, true);
						link->set_remote_node(NodePath("../RenderTexture/Camera"));
						UnityImportReport::count("converted:camera with a Render Texture -> SubViewport with the camera");
					} else {
						UnityImportReport::count("warning:camera renders into a texture (m_TargetTexture): not the view of the scene");
					}
				}
				if (overlay && UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) == 0) {
					cam->set_visible(false); // A disabled overlay camera is off until a script enables it.
				}
				if (!camera_made_current && !overlay && !renders_to_texture && UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) != 0) {
					cam->set_current(true);
					camera_made_current = true;
				}
				_add_node(r_primary, cam, p_name, "Camera");
			} break;
			case UnityLightingConverter::CLASS_LIGHT_PROBE_GROUP: {
				Node3D *probes = UnityLightingConverter::make_probe_group(c->data, p_name);
				if (probes) {
					_add_node(r_primary, probes, p_name, "Probes");
				}
			} break;
			case CLASS_NAV_MESH_AGENT:
			case CLASS_NAV_MESH_OBSTACLE:
			case CLASS_OFF_MESH_LINK: {
				_add_navigation(*c, r_primary, p_name);
			} break;
			case CLASS_AUDIO_SOURCE: {
				AudioStreamPlayer3D *a = memnew(AudioStreamPlayer3D);
				const String clip_guid = _ref_guid(c->data.get("m_audioClip", Variant()));
				const String clip_path = UnityProject::get_path(clip_guid);
				if (!clip_path.is_empty()) {
					Ref<AudioStream> stream = ResourceLoader::load(clip_path, "AudioStream");
					if (stream.is_valid()) {
						a->set_stream(stream);
					} else {
						_warn("Audio clip could not be loaded: " + clip_path);
					}
				}
				a->set_autoplay(UnityYAML::to_int(c->data.get("m_PlayOnAwake", 1), 1) != 0);
				a->set_volume_db(Math::linear_to_db(UnityYAML::to_float(c->data.get("m_Volume", 1.0), 1.0)));
				// AudioSource keeps these fields without the "m_" prefix in Unity files.
				if (UnityYAML::to_int(c->data.get("Mute", 0)) != 0) {
					a->set_volume_db(-80.0);
				}
				a->set_pitch_scale(MAX(0.01, UnityYAML::to_float(c->data.get("m_Pitch", 1.0), 1.0)));
				a->set_unit_size(MAX(0.1, UnityYAML::to_float(c->data.get("MinDistance", 1.0), 1.0)));
				a->set_max_distance(MAX(0.0, UnityYAML::to_float(c->data.get("MaxDistance", 500.0), 500.0)));
				if (UnityYAML::to_int(c->data.get("Loop", 0)) != 0 && a->get_stream().is_valid()) {
					Ref<AudioStream> looped = a->get_stream();
					bool has_loop = false;
					List<PropertyInfo> stream_props;
					looped->get_property_list(&stream_props);
					for (const PropertyInfo &pi : stream_props) {
						has_loop = has_loop || pi.name == "loop";
					}
					if (has_loop) {
						looped->set("loop", true);
					} else {
						_warn("Audio source loops in Unity, but its clip type has no loop switch; it plays once.");
					}
				}
				// The mixer group the source plays through becomes the bus (see UnityAudioMixer).
				Variant output_group = c->data.get("OutputAudioMixerGroup", c->data.get("m_OutputAudioMixerGroup", Variant()));
				if (output_group.get_type() == Variant::DICTIONARY) {
					const String mixer_path = UnityProject::get_path(_ref_guid(output_group));
					const int64_t group_id = UnityYAML::to_int(Dictionary(output_group).get("fileID", 0));
					const String bus = mixer_path.is_empty() ? String() : UnityAudioMixer::get_bus_name(mixer_path, group_id);
					if (!bus.is_empty()) {
						a->set_bus(bus);
					} else if (group_id != 0) {
						// Say which step failed: the mixer file, its conversion, or the group inside it.
						if (mixer_path.is_empty()) {
							if (_ref_guid(output_group).is_empty()) {
								UnityImportReport::count("warning:Audio source: its mixer group reference has no file guid (plays on Master)");
							} else {
								UnityImportReport::count("warning:Audio source: the mixer file of its group (guid " + _ref_guid(output_group) + ") was not found in the project (plays on Master)");
							}
						} else if (!UnityAudioMixer::has_mixer(mixer_path)) {
							UnityImportReport::count("warning:Audio source: the mixer file of its group could not be converted (plays on Master)");
						} else {
							UnityImportReport::count("warning:Audio source: its group is not in the converted mixer (plays on Master)");
						}
					}
				}
				_add_node(r_primary, a, p_name, "Audio");
			} break;
			case CLASS_TRAIL_RENDERER:
			case CLASS_LINE_RENDERER: {
				UnityLineConverter::Inputs inputs;
				inputs.component = c;
				inputs.name = p_name;
				Variant mats = c->data.get("m_Materials", Array());
				if (mats.get_type() == Variant::ARRAY && Array(mats).size() > 0) {
					Array arr = mats;
					inputs.material = _load_material(arr[0]);
				}
				Node3D *line = c->class_id == CLASS_TRAIL_RENDERER ? UnityLineConverter::convert_trail(inputs, warnings) : UnityLineConverter::convert_line(inputs, warnings);
				if (line) {
					_add_node(r_primary, line, p_name, c->class_id == CLASS_TRAIL_RENDERER ? "Trail" : "Line");
				}
			} break;
			case CLASS_MONO_BEHAVIOUR: {
				if (UnityLineConverter::is_spline_container(c->data)) {
					UnityLineConverter::Inputs inputs;
					inputs.component = c;
					inputs.name = p_name;
					Node3D *spline = UnityLineConverter::convert_spline_container(inputs, warnings);
					if (spline) {
						_add_node(r_primary, spline, p_name, "Spline");
					}
				}
			} break;
			case CLASS_PARTICLE_SYSTEM: {
				const UnityYAML::Document *renderer = nullptr;
				for (const UnityYAML::Document *r : p_components) {
					if (r->class_id == CLASS_PARTICLE_RENDERER) {
						renderer = r;
					}
				}
				UnityParticleConverter::Inputs inputs;
				inputs.system = c;
				inputs.renderer = renderer;
				inputs.name = p_name;
				if (renderer) {
					Variant mats = renderer->data.get("m_Materials", Array());
					if (mats.get_type() == Variant::ARRAY && Array(mats).size() > 0) {
						Array arr = mats;
						inputs.material = _load_material(arr[0]);
						inputs.material_path = UnityProject::get_path(_ref_guid(arr[0]));
						if (Array(mats).size() > 1) {
							_warn("ParticleSystem on '" + p_name + "': only the first material of the renderer is used (trail material and extra materials are not converted).");
						}
					}
					if (UnityYAML::to_int(renderer->data.get("m_RenderMode", 0)) == 4) {
						inputs.mesh = _load_mesh(renderer->data.get("m_Mesh", Variant()));
					}
				}
				Node3D *particles = UnityParticleConverter::convert(inputs, warnings);
				if (particles) {
					_add_node(r_primary, particles, p_name, "Particles");
				}
			} break;
			case CLASS_PARTICLE_RENDERER: {
				// Handled together with the particle system.
			} break;
			default:
				break;
		}
	}

	// Scripts and unsupported components are recorded on the primary node.
	Array script_info;
	for (const UnityYAML::Document *c : p_components) {
		if (c->class_id == CLASS_MONO_BEHAVIOUR && UnityLineConverter::is_spline_container(c->data)) {
			continue; // Converted to a Path3D above.
		}
		if ((c->class_id == CLASS_MONO_BEHAVIOUR || c->class_id == CLASS_UI_DOCUMENT) && UnityUIConverter::is_ui_document(c->data)) {
			_add_ui_document(c->data, p_name, r_primary);
			continue; // Converted to a UIDocument node.
		}
		if (c->class_id == CLASS_UI_DOCUMENT) {
			// A document of the UI Toolkit that does not carry the fields of a UIDocument (Unity 6.3's PanelRenderer keeps its own): name them.
			String keys;
			int shown = 0;
			for (const Variant &k : c->data.get_key_list()) {
				if (shown++ < 12) {
					keys += (shown > 1 ? ", " : "") + String(k);
				}
			}
			UnityImportReport::count("component:UI Toolkit document without UXML or panel settings fields (not converted): fields " + keys);
			_warn("A UI Toolkit component on '" + p_name + "' has no UXML or PanelSettings field that was recognised (fields: " + keys + "); it was skipped.", false);
			continue;
		}
		if (UnityUGUIConverter::kind_of(*c) != UnityUGUIConverter::NONE) {
			if (!r_primary) {
				r_primary = memnew(Node3D);
				r_primary->set_name(p_name);
			}
			UnityUGUIConverter::stash(r_primary, *c);
			continue;
		}
		String compat_class;
		if (c->class_id == CLASS_MONO_BEHAVIOUR && UnityProject::get_path(_ref_guid(c->data.get("m_Script", Variant()))).is_empty()) {
			// A script of one of Unity's packages: it has no file in the project, and it is not a missing script.
			const UnityPackageScripts::Entry *known = UnityUGUIConverter::package_script_of(c->data);
			if (known) {
				const String known_name = known->name;
				if (known_name == "Light2D" || known_name == "ShadowCaster2D") {
					// Handed to the 2D conversion, which turns them into PointLight2D and LightOccluder2D.
					if (!r_primary) {
						r_primary = memnew(Node3D);
						r_primary->set_name(p_name);
					}
					Unity2DConverter::stash(r_primary, *c, (int)UnityYAML::to_int(p_go.data.get("m_Layer", 0)));
					continue;
				}
				if (known_name == "CinemachineCamera" || known_name == "CinemachineVirtualCamera") {
					// The virtual camera that is live at the start sets the scene camera (see _apply_cinemachine); the rest of the
					// Cinemachine behaviour (blends, damping, noise, confiner) is not converted.
					if (!r_primary) {
						r_primary = memnew(Node3D);
						r_primary->set_name(p_name);
					}
					const bool v3 = known_name == "CinemachineCamera";
					const Variant lens_v = c->data.get(v3 ? "Lens" : "m_Lens", Variant());
					const Dictionary lens = lens_v.get_type() == Variant::DICTIONARY ? Dictionary(lens_v) : Dictionary();
					Dictionary vcam;
					int priority = 0;
					int64_t follow = 0;
					if (v3) {
						const Variant pr = c->data.get("Priority", Variant());
						if (pr.get_type() == Variant::DICTIONARY && UnityYAML::to_int(Dictionary(pr).get("Enabled", 0), 0) != 0) {
							priority = (int)UnityYAML::to_int(Dictionary(pr).get("m_Value", 0), 0);
						}
						const Variant tg = c->data.get("Target", Variant());
						if (tg.get_type() == Variant::DICTIONARY) {
							follow = _ref_id(Dictionary(tg).get("TrackingTarget", Variant()));
						}
					} else {
						priority = (int)UnityYAML::to_int(c->data.get("m_Priority", 10), 10);
						follow = _ref_id(c->data.get("m_Follow", Variant()));
					}
					vcam["priority"] = priority;
					vcam["enabled"] = UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) != 0;
					vcam["follow"] = follow;
					vcam["fov"] = UnityYAML::to_float(lens.get("FieldOfView", 60.0), 60.0);
					vcam["ortho_size"] = UnityYAML::to_float(lens.get("OrthographicSize", 5.0), 5.0);
					vcam["near"] = UnityYAML::to_float(lens.get("NearClipPlane", 0.3), 0.3);
					vcam["far"] = UnityYAML::to_float(lens.get("FarClipPlane", 1000.0), 1000.0);
					r_primary->set_meta("unity_vcam", vcam);
					UnityImportReport::count("script:package script " + String(known->package) + " " + known_name + " (live camera sets the scene camera and follows its target; blends, damping and noise are not converted)");
					// Also attached as a class of the compatibility layer (below): its follow target and priority are read at run time.
				}
				if (known_name == "Volume") {
					// Global volumes are applied to the scene's environment at the end (see _apply_volumes).
					if (!r_primary) {
						r_primary = memnew(Node3D);
						r_primary->set_name(p_name);
					}
					Dictionary vol;
					vol["global"] = UnityYAML::to_int(c->data.get("m_IsGlobal", c->data.get("isGlobal", 1)), 1) != 0;
					vol["priority"] = UnityYAML::to_float(c->data.get("priority", 0.0), 0.0);
					vol["weight"] = UnityYAML::to_float(c->data.get("weight", 1.0), 1.0);
					vol["enabled"] = UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) != 0;
					vol["profile"] = UnityProject::get_path(_ref_guid(c->data.get("sharedProfile", Variant())));
					r_primary->set_meta("unity_volume", vol);
					UnityImportReport::count("script:package script Volume (global volumes are applied to the environment)");
					continue;
				}
				if (known_name != "PlayerInput" && known_name != "OnScreenStick" && known_name != "OnScreenButton" && known_name != "CinemachineCamera" && known_name != "CinemachineVirtualCamera" && known_name != "CinemachineBrain" && known_name != "CinemachineConfiner2D") {
					UnityImportReport::count(String("script:package script ") + known->package + " " + known->name + " (not converted)");
					continue;
				}
				// Input System components have a class of the same name in the compatibility layer: attached like a script.
				compat_class = known_name;
			}
		}
		if (c->class_id == CLASS_MONO_BEHAVIOUR) {
			Dictionary info;
			const String script_guid = _ref_guid(c->data.get("m_Script", Variant()));
			const String script_path = UnityProject::get_path(script_guid);
			info["script"] = !compat_class.is_empty() ? compat_class + ".cs" : script_path.is_empty() ? "guid:" + script_guid
																									  : script_path;
			info["id"] = c->file_id;
			info["enabled"] = UnityYAML::to_int(c->data.get("m_Enabled", 1), 1) != 0;
			Dictionary fields;
			for (const Variant &k : c->data.get_key_list()) {
				const String key = k;
				// The component's own bookkeeping starts with m_; a compat class keeps the serialized m_ fields it declares.
				static const char *unity_own[] = { "m_ObjectHideFlags", "m_CorrespondingSourceObject", "m_PrefabInstance", "m_PrefabAsset", "m_GameObject", "m_Enabled", "m_EditorHideFlags", "m_Script", "m_Name", "m_EditorClassIdentifier" };
				bool own = key.begins_with("m_") && compat_class.is_empty();
				for (const char *o : unity_own) {
					own = own || key == o;
				}
				if (!own) {
					fields[key] = c->data[k];
				}
			}
			info["fields"] = fields;
			script_info.push_back(info);
			if (!compat_class.is_empty()) {
				UnityImportReport::count("script:package script " + compat_class + " (attached as a class of the compatibility layer)");
			} else if (script_path.is_empty()) {
				// The GUID and the first serialized fields tell which package the script comes from (Unity's own packages keep
				// their GUIDs and field names), so the report lists them one by one.
				String field_names;
				int shown = 0;
				for (const Variant &fk : fields.get_key_list()) {
					if (shown++ < 4) {
						field_names += (shown > 1 ? ", " : "") + String(fk);
					}
				}
				UnityImportReport::count("script:script file not found (not attached): GUID " + script_guid + (field_names.is_empty() ? String(", no fields") : ", fields " + field_names));
				_warn("Script guid:" + script_guid + " on '" + p_name + "' was not found in the project; it is not attached.", false);
			} else {
				UnityImportReport::count("script:C# script attached (runs through the UnityEngine compatibility layer)");
			}
		} else {
			switch (c->class_id) {
				case CLASS_TRANSFORM:
				case CLASS_MESH_FILTER:
				case CLASS_MESH_RENDERER:
				case CLASS_SKINNED_MESH_RENDERER:
				case CLASS_LIGHT:
				case CLASS_CAMERA:
				case CLASS_AUDIO_SOURCE:
				case CLASS_NAV_MESH_AGENT:
				case CLASS_NAV_MESH_OBSTACLE:
				case CLASS_OFF_MESH_LINK:
				case CLASS_TRAIL_RENDERER:
				case CLASS_LINE_RENDERER:
				case CLASS_PARTICLE_SYSTEM:
				case CLASS_PARTICLE_RENDERER:
				case UnityLightingConverter::CLASS_LIGHT_PROBE_GROUP:
				case 81: // AudioListener is implicit in Godot.
					break;
				default:
					if (UnityPhysicsConverter::is_handled_3d_class(c->class_id)) {
						break;
					}
					if (Unity2DConverter::is_2d_component(*c)) {
						components_2d.push_back(c);
						break;
					}
					UnityImportReport::count("component:" + class_name_for(c->class_id));
					_warn("Component " + class_name_for(c->class_id) + " on '" + p_name + "' is not supported and was skipped.", false);
					break;
			}
		}
	}
	if (!components_2d.is_empty()) {
		if (!r_primary) {
			r_primary = memnew(Node3D);
			r_primary->set_name(p_name);
		}
		const int layer = (int)UnityYAML::to_int(p_go.data.get("m_Layer", 0));
		for (const UnityYAML::Document *c : components_2d) {
			Unity2DConverter::stash(r_primary, *c, layer);
		}
	}
	if (!script_info.is_empty()) {
		if (!r_primary) {
			r_primary = memnew(Node3D);
			r_primary->set_name(p_name);
		}
		r_primary->set_meta("unity_components", script_info);
	}
}

// UIDocument: docs/godot-noa/UI_TOOLKIT.md, section "Unity import".
void UnitySceneConverter::_add_ui_document(const Dictionary &p_data, const String &p_name, Node3D *&r_primary) {
	if (!UnityUIConverter::is_available()) {
		_warn("UIDocument on '" + p_name + "' needs the ui_toolkit module, which is not part of this build; skipped.");
		return;
	}
	Vector<String> doc_warnings;
	const String uxml_guid = _ref_guid(p_data.get(UnityUIConverter::source_key(p_data), Variant()));
	const String uxml_path = UnityProject::get_path(uxml_guid);
	if (!uxml_guid.is_empty() && uxml_path.is_empty()) {
		_warn("The UXML file (GUID " + uxml_guid + ") of the UIDocument on '" + p_name + "' was not found in the project.");
	}
	Ref<Resource> panel;
	const String panel_guid = _ref_guid(p_data.get(UnityUIConverter::panel_key(p_data), Variant()));
	if (!panel_guid.is_empty()) {
		if (panel_settings_cache.has(panel_guid)) {
			panel = panel_settings_cache[panel_guid];
		} else {
			const String panel_path = UnityProject::get_path(panel_guid);
			if (panel_path.is_empty()) {
				_warn("The PanelSettings asset (GUID " + panel_guid + ") of the UIDocument on '" + p_name + "' was not found in the project.");
			} else {
				Vector<UnityYAML::Document> panel_docs;
				UnityYAML::parse_file(panel_path, panel_docs);
				for (const UnityYAML::Document &pd : panel_docs) {
					if (UnityUIConverter::is_panel_settings(pd.data)) {
						const String theme_path = UnityProject::get_path(_ref_guid(pd.data.get("themeUss", Variant())));
						panel = UnityUIConverter::convert_panel_settings(pd.data, theme_path, doc_warnings);
						break;
					}
				}
				if (panel.is_null()) {
					_warn("The file " + panel_path + " is not a PanelSettings asset that could be read.");
				}
			}
			panel_settings_cache[panel_guid] = panel;
		}
	}
	Node *doc = UnityUIConverter::convert_ui_document(p_data, uxml_path, panel, doc_warnings);
	for (const String &w : doc_warnings) {
		_warn(w);
	}
	if (!doc) {
		return;
	}
	if (!r_primary) {
		r_primary = memnew(Node3D);
		r_primary->set_name(p_name);
	}
	doc->set_name("UIDocument");
	r_primary->add_child(doc, true);
}

// True if both nodes hang below the same topmost node, so that a path between them exists.
static bool _same_tree(const Node *p_a, const Node *p_b) {
	const Node *a = p_a;
	while (a->get_parent()) {
		a = a->get_parent();
	}
	const Node *b = p_b;
	while (b->get_parent()) {
		b = b->get_parent();
	}
	return a == b;
}

// Says why an object of a prefab instance has no node (for the report: which file in the chain lacks what).
String UnitySceneConverter::_explain_missing(int64_t p_id, int p_level) const {
	if (p_level > 8) {
		return "chain too deep";
	}
	const String file = path.get_file();
	const String hex = "0x" + String::num_uint64(uint64_t(p_id), 16);
	const UnityYAML::Document *d = _doc(p_id);
	if (!d) {
		int objects = 0;
		for (const UnityYAML::Document &doc : docs) {
			objects += doc.class_id == CLASS_GAMEOBJECT ? 1 : 0;
		}
		String out = "id " + hex + " is no document of " + file + " (" + itos(docs.size()) + " documents, " + itos(objects) + " objects, " + itos(instances.size()) + " nested instances)";
		for (const KeyValue<int64_t, UnitySceneConverter *> &kv : instances) {
			if (kv.value && kv.value != this) {
				out += "; in " + kv.value->path.get_file() + " (instance 0x" + String::num_uint64(uint64_t(kv.key), 16) + ") as plain id: " + kv.value->_explain_missing(p_id, p_level + 1);
				const int64_t mixed = p_id ^ kv.key;
				out += "; xor instance id: " + kv.value->_explain_missing(mixed, p_level + 1);
			}
		}
		return out;
	}
	if (!d->stripped) {
		return "document of class " + itos(d->class_id) + " in " + file + " but no node was built for it";
	}
	const int64_t inst = _ref_id(d->data.get("m_PrefabInstance", Variant()));
	const int64_t src = _ref_id(d->data.get("m_CorrespondingSourceObject", Variant()));
	UnitySceneConverter *const *conv = instances.getptr(inst);
	if (!conv || !*conv) {
		return "placeholder in " + file + " points at an instance without a converter";
	}
	return "placeholder in " + file + " -> " + (*conv)->_explain_missing(src, p_level + 1);
}

bool UnitySceneConverter::_find_object(int64_t p_id, Node3D *&r_node, String &r_type, int64_t &r_component_id) const {
	r_component_id = 0;
	if (p_id == 0) {
		return false;
	}
	if (Node3D *const *g = go_nodes.getptr(p_id)) {
		r_node = *g;
		r_type = "GameObject";
		return true;
	}
	if (Node3D *const *c = component_nodes.getptr(p_id)) {
		r_node = *c;
		const UnityYAML::Document *d = _doc(p_id);
		r_component_id = p_id;
		if (d && d->class_id == CLASS_MONO_BEHAVIOUR) {
			r_type = "script:" + UnityProject::get_path(_ref_guid(d->data.get("m_Script", Variant())));
		} else {
			r_type = d ? (d->type_name.is_empty() ? class_name_for(d->class_id) : d->type_name) : String("Component");
		}
		return true;
	}
	// A stripped placeholder for an object inside a prefab instance of this file.
	const UnityYAML::Document *d = _doc(p_id);
	if (d && d->stripped) {
		const int64_t inst = _ref_id(d->data.get("m_PrefabInstance", Variant()));
		const int64_t src = _ref_id(d->data.get("m_CorrespondingSourceObject", Variant()));
		if (UnitySceneConverter *const *conv = instances.getptr(inst)) {
			if (*conv && *conv != this) {
				return (*conv)->_find_object(src, r_node, r_type, r_component_id);
			}
		}
	}
	// A prefab variant has no documents of the objects it inherits: their ids belong to the prefab it is an instance of
	// (and so on down the chain), so ask the nested instances of this file.
	if (!d || d->stripped) {
		for (const KeyValue<int64_t, UnitySceneConverter *> &kv : instances) {
			if (kv.value && kv.value != this && kv.value->_find_object(p_id, r_node, r_type, r_component_id)) {
				return true;
			}
		}
		// An object of a prefab that is nested in a prefab this file is a variant of is named by the id of the object in the
		// nested prefab combined (XOR) with the id of the nested prefab instance.
		for (const KeyValue<int64_t, UnitySceneConverter *> &kv : instances) {
			if (!kv.value || kv.value == this) {
				continue;
			}
			const int64_t mixed = p_id ^ kv.key;
			for (const int64_t candidate : { mixed, int64_t(mixed & 0x7FFFFFFFFFFFFFFFLL) }) {
				if (candidate != 0 && candidate != p_id && kv.value->_find_object(candidate, r_node, r_type, r_component_id)) {
					return true;
				}
			}
		}
	}
	return false;
}

// A property override of a prefab instance that targets a uGUI component or RectTransform (anchors, text, colors, sprites).
static bool _apply_ui_override(Node3D *p_node, int64_t p_target, const String &p_prop, const Variant &p_value, const Variant &p_object) {
	Array list = p_node->get_meta(UnityUGUIConverter::STASH_META);
	for (int i = 0; i < list.size(); i++) {
		Dictionary entry = list[i];
		if (int64_t(entry.get("file_id", 0)) != p_target) {
			continue;
		}
		Dictionary data = entry.get("data", Dictionary());
		Vector<String> parts = p_prop.split(".");
		if (parts.is_empty() || p_prop.contains("Array.")) {
			return false;
		}
		Variant val = p_value;
		if (p_object.get_type() == Variant::DICTIONARY && UnityYAML::to_int(Dictionary(p_object).get("fileID", 0)) != 0) {
			val = p_object;
		}
		Dictionary cur = data;
		Vector<Dictionary> chain;
		for (int k = 0; k < parts.size() - 1; k++) {
			Dictionary next = cur.get(parts[k], Dictionary());
			chain.push_back(cur);
			cur[parts[k]] = next;
			cur = next;
		}
		cur[parts[parts.size() - 1]] = val;
		entry["data"] = data;
		list[i] = entry;
		p_node->set_meta(UnityUGUIConverter::STASH_META, list);
		return true;
	}
	return false;
}

Variant UnitySceneConverter::_resolve_field_value(const Variant &p_value, const Node *p_owner) {
	if (p_value.get_type() == Variant::ARRAY) {
		Array out;
		for (const Variant &v : Array(p_value)) {
			out.push_back(_resolve_field_value(v, p_owner));
		}
		return out;
	}
	if (p_value.get_type() != Variant::DICTIONARY) {
		return p_value;
	}
	Dictionary d = p_value;
	if (d.has("fileID")) {
		Dictionary ref;
		ref["__ref"] = "none";
		const int64_t id = UnityYAML::to_int(d["fileID"]);
		if (d.has("guid")) {
			const String asset = UnityProject::get_path(String(d["guid"]));
			if (!asset.is_empty()) {
				ref["__ref"] = "asset";
				ref["path"] = asset;
				ref["id"] = id;
				const Dictionary sprite = UnityAsset::sprite_data(asset, id);
				if (!sprite.is_empty()) {
					ref["sprite"] = sprite;
				}
			}
		} else if (id != 0) {
			Node3D *target = nullptr;
			String type;
			int64_t comp_id = 0;
			const bool found = _find_object(id, target, type, comp_id) && target;
			if (found && p_owner && _same_tree(p_owner, target)) {
				ref["__ref"] = "scene";
				ref["path"] = String(p_owner->get_path_to(target));
				ref["type"] = type;
				ref["id"] = comp_id;
			} else if (found) {
				// The object exists but hangs in another tree than the script (not attached yet, or in another prefab).
				UnityImportReport::count("script:field reference to an object outside this prefab or scene (" + type + ")");
				_warn("A script field refers to an object outside its own prefab or scene (fileID " + itos(id) + ", " + type + ").");
			} else {
				// Grouped by the Unity class of the document, so a component type that is never registered shows up by name.
				const UnityYAML::Document *missing = _doc(id);
				String what = "no such object in " + path.get_file();
				if (missing) {
					what = missing->stripped ? String("stripped placeholder") : String("Unity class ") + itos(missing->class_id) + " " + (missing->type_name.is_empty() ? class_name_for(missing->class_id) : missing->type_name);
				}
				UnityImportReport::count("script:field reference to a missing object (" + what + ")");
				_warn("A script field refers to an object that was not converted (fileID " + itos(id) + ", " + what + ").");
			}
		}
		return ref;
	}
	Dictionary out;
	for (const Variant &k : d.get_key_list()) {
		out[k] = _resolve_field_value(d[k], p_owner);
	}
	return out;
}

void UnitySceneConverter::_resolve_script_references(Node *p_node) {
	if (p_node->has_meta("unity_components") && Object::cast_to<Node3D>(p_node)) {
		Array infos = p_node->get_meta("unity_components");
		for (int i = 0; i < infos.size(); i++) {
			Dictionary info = infos[i];
			if (info.get("resolved", false)) {
				continue;
			}
			Dictionary fields = info.get("fields", Dictionary());
			fields = _resolve_field_value(fields, p_node);
			info["fields"] = fields;
			info["resolved"] = true;
			infos[i] = info;
		}
		p_node->set_meta("unity_components", infos);
	}
	if (p_node->has_meta(UnityUGUIConverter::STASH_META) && Object::cast_to<Node3D>(p_node)) {
		Array list = p_node->get_meta(UnityUGUIConverter::STASH_META);
		for (int i = 0; i < list.size(); i++) {
			Dictionary entry = list[i];
			if (entry.get("resolved", false)) {
				continue;
			}
			Dictionary data = entry.get("data", Dictionary());
			for (const String &key : UnityUGUIConverter::reference_keys()) {
				if (data.has(key)) {
					data[key] = _resolve_field_value(data[key], p_node);
				}
			}
			entry["data"] = data;
			entry["resolved"] = true;
			list[i] = entry;
		}
		p_node->set_meta(UnityUGUIConverter::STASH_META, list);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_resolve_script_references(p_node->get_child(i));
	}
}

// Mapping table: docs/godot-noa/NAVIGATION.md. The Godot nodes are created by class name, so the importer also
// builds when the navigation modules are not part of the build (the component is then reported and skipped).
void UnitySceneConverter::_add_navigation(const UnityYAML::Document &p_component, Node3D *&r_primary, const String &p_name) {
	const char *class_name = p_component.class_id == CLASS_NAV_MESH_AGENT ? "NavigationMover3D" : (p_component.class_id == CLASS_NAV_MESH_OBSTACLE ? "NavigationObstacle3D" : "NavigationLink3D");
	if (!ClassDB::can_instantiate(class_name)) {
		_warn(vformat("%s on '%s' needs the class %s, which is not in this build; skipped.", class_name_for(p_component.class_id), p_name, class_name));
		return;
	}
	Node *created = Object::cast_to<Node>(ClassDB::instantiate(class_name));
	if (!created) {
		return;
	}
	const Dictionary &d = p_component.data;
	if (p_component.class_id == CLASS_NAV_MESH_AGENT) {
		created->set("speed", UnityYAML::to_float(d.get("m_Speed", 3.5), 3.5));
		created->set("angular_speed", UnityYAML::to_float(d.get("m_AngularSpeed", 120.0), 120.0));
		created->set("acceleration", UnityYAML::to_float(d.get("m_Acceleration", 8.0), 8.0));
		created->set("stopping_distance", UnityYAML::to_float(d.get("m_StoppingDistance", 0.0)));
		created->set("auto_braking", UnityYAML::to_int(d.get("m_AutoBraking", 1), 1) != 0);
		created->set("radius", UnityYAML::to_float(d.get("m_Radius", 0.5), 0.5));
		created->set("height", UnityYAML::to_float(d.get("m_Height", 2.0), 2.0));
		// Unity: 0 is the most important priority (default 50); Godot: higher is more important.
		const double priority = UnityYAML::to_float(d.get("m_AvoidancePriority", 50.0), 50.0);
		created->set("avoidance_priority", CLAMP(1.0 - priority / 99.0, 0.0, 1.0));
		created->set("avoidance_enabled", UnityYAML::to_int(d.get("m_ObstacleAvoidanceType", 4), 4) != 0);
		const int64_t mask = UnityYAML::to_int(d.get("m_WalkableMask", -1), -1);
		created->set("navigation_layers", (int64_t)(uint32_t)mask);
		if (UnityYAML::to_int(d.get("m_AgentTypeID", 0)) != 0) {
			_warn("NavMeshAgent on '" + p_name + "' uses a non-default agent type; its name lives in Unity's NavMesh settings and was not imported (agent_type stays default).");
		}
		const double offset = UnityYAML::to_float(d.get("m_BaseOffset", 0.0));
		if (offset != 0.0) {
			created->set("path_height_offset", offset);
			_warn("NavMeshAgent base offset on '" + p_name + "' was copied to path_height_offset; the sign has not been verified against a real project.");
		}
	} else if (p_component.class_id == CLASS_NAV_MESH_OBSTACLE) {
		const bool box = UnityYAML::to_int(d.get("m_Shape", 0)) == 1;
		if (box) {
			// Current Unity files store half sizes in m_Extents; older ones the full size in m_Size.
			Vector3 extents;
			if (d.has("m_Extents")) {
				extents = UnityYAML::to_vector3(d["m_Extents"], Vector3(0.5, 0.5, 0.5));
			} else {
				extents = UnityYAML::to_vector3(d.get("m_Size", Variant()), Vector3(1, 1, 1)) * 0.5;
			}
			created->set("radius", MAX(extents.x, extents.z));
			created->set("height", extents.y * 2.0);
			_warn("Box-shaped NavMeshObstacle on '" + p_name + "' became a round obstacle (radius from the larger horizontal half size).");
		} else {
			created->set("radius", UnityYAML::to_float(d.get("m_Radius", 0.5), 0.5));
			created->set("height", UnityYAML::to_float(d.get("m_Height", 2.0), 2.0));
		}
		// The obstacle node itself carries the shape's center.
		if (Node3D *obstacle_3d = Object::cast_to<Node3D>(created)) {
			obstacle_3d->set_position(to_godot_position(UnityYAML::to_vector3(d.get("m_Center", Variant()))));
		}
		created->set("affect_navigation_mesh", UnityYAML::to_int(d.get("m_Carve", 0)) != 0);
	} else {
		created->set("bidirectional", UnityYAML::to_int(d.get("m_BiDirectional", 1), 1) != 0);
		created->set("enabled", UnityYAML::to_int(d.get("m_Activated", 1), 1) != 0);
		// Unity's cost override replaces the area cost for this link (-1 = use the area); travel_cost is the closest match.
		const double cost = UnityYAML::to_float(d.get("m_CostOverride", -1.0), -1.0);
		if (cost >= 0.0) {
			created->set("travel_cost", cost);
			_warn("OffMeshLink cost override on '" + p_name + "' was mapped to travel_cost (a multiplier on the link length in Godot, an absolute cost override in Unity; check the value).");
		}
	}

	Node3D *node3d = Object::cast_to<Node3D>(created);
	if (p_component.class_id == CLASS_OFF_MESH_LINK) {
		if (!node3d) {
			memdelete(created);
			return;
		}
		PendingLink link;
		link.link = node3d;
		link.start_transform = _ref_id(d.get("m_Start", Variant()));
		link.end_transform = _ref_id(d.get("m_End", Variant()));
		pending_links.push_back(link);
		_add_node(r_primary, node3d, p_name, "NavigationLink");
		return;
	}
	// Agent and obstacle are plain children (the mover drives its parent node).
	if (!r_primary) {
		r_primary = memnew(Node3D);
		r_primary->set_name(p_name);
	}
	created->set_name(p_component.class_id == CLASS_NAV_MESH_AGENT ? "NavigationMover3D" : "NavigationObstacle3D");
	r_primary->add_child(created, true);
}

bool UnitySceneConverter::_has_rigidbody_ancestor(const UnityYAML::Document &p_go) const {
	// Walks up the hierarchy that is visible in this file (nested prefab instances are not followed).
	const UnityYAML::Document *go = &p_go;
	for (int guard = 0; guard < 128 && go; guard++) {
		const UnityYAML::Document *transform = nullptr;
		Variant list = go->data.get("m_Component", Array());
		if (list.get_type() == Variant::ARRAY) {
			Array arr = list;
			for (const Variant &entry : arr) {
				if (entry.get_type() != Variant::DICTIONARY) {
					continue;
				}
				Dictionary e = entry;
				const UnityYAML::Document *c = _doc(_ref_id(e.get("component", Variant())));
				if (c && (c->class_id == CLASS_TRANSFORM || c->class_id == CLASS_RECT_TRANSFORM)) {
					transform = c;
				}
			}
		}
		if (!transform) {
			return false;
		}
		const UnityYAML::Document *father = _doc(_ref_id(transform->data.get("m_Father", Variant())));
		if (!father || father->stripped) {
			return false;
		}
		go = _doc(_ref_id(father->data.get("m_GameObject", Variant())));
		if (!go) {
			return false;
		}
		Variant parent_list = go->data.get("m_Component", Array());
		if (parent_list.get_type() == Variant::ARRAY) {
			Array arr = parent_list;
			for (const Variant &entry : arr) {
				if (entry.get_type() != Variant::DICTIONARY) {
					continue;
				}
				Dictionary e = entry;
				const UnityYAML::Document *c = _doc(_ref_id(e.get("component", Variant())));
				if (c && c->class_id == UnityPhysicsConverter::CLASS_RIGIDBODY) {
					return true;
				}
			}
		}
	}
	return false;
}

void UnitySceneConverter::_attach_compound_shapes() {
	for (const PendingCompound &pc : pending_compounds) {
		RigidBody3D *body = nullptr;
		for (Node *p = pc.node->get_parent(); p; p = p->get_parent()) {
			body = Object::cast_to<RigidBody3D>(p);
			if (body) {
				break;
			}
		}
		if (body) {
			// Shapes keep their place in the world: body-local transform = inverse(body) * object * shape.
			const Transform3D to_body = _global_transform(body).affine_inverse() * _global_transform(pc.node);
			// A child collider on another Unity layer than the body keeps its own layer and mask: its shapes go to a kinematic body that moves
			// with the Rigidbody (the shapes of one body can have one layer and mask only).
			AnimatableBody3D *own = nullptr;
			if (!pc.shapes.is_empty() && body->get_collision_layer() == 0 && body->get_collision_mask() == 0) {
				// A Rigidbody without shapes of its own takes the layer of its first child collider.
				body->set_collision_layer(pc.layer);
				body->set_collision_mask(pc.mask);
			}
			if (!pc.shapes.is_empty() && (pc.layer != body->get_collision_layer() || pc.mask != body->get_collision_mask())) {
				own = memnew(AnimatableBody3D);
				own->set_name(String(pc.node->get_name()) + " Collider");
				own->set_collision_layer(pc.layer);
				own->set_collision_mask(pc.mask);
				body->add_child(own, true);
				if (Node *ignore = Object::cast_to<Node>(ClassDB::instantiate("UnityCollisionIgnore"))) {
					// Unity ignores contacts between the colliders of one Rigidbody.
					own->add_child(ignore, true);
				}
				UnityImportReport::count("physics:child collider on another layer than its Rigidbody keeps its own layer and mask (kinematic child body)");
			}
			for (Node3D *shape : pc.shapes) {
				shape->set_transform(to_body * shape->get_transform());
				(own ? static_cast<Node *>(own) : static_cast<Node *>(body))->add_child(shape, true);
			}
		} else {
			// The Rigidbody lives in another file (or does not exist): the object keeps its own static body.
			StaticBody3D *fallback = memnew(StaticBody3D);
			fallback->set_name("Body");
			pc.node->add_child(fallback, true);
			for (Node3D *shape : pc.shapes) {
				fallback->add_child(shape, true);
			}
			_warn("'" + String(pc.node->get_name()) + "' is below a Rigidbody that was not found in this file; its colliders became a static body.");
		}
	}
	pending_compounds.clear();
}

void UnitySceneConverter::_resolve_pending_joints() {
	for (const PendingJoint &pj : pending_joints) {
		if (pj.connected_body == 0) {
			continue; // Connected to the world.
		}
		const UnityYAML::Document *rb = _doc(pj.connected_body);
		Node3D *target = nullptr;
		if (rb) {
			if (Node3D **n = go_nodes.getptr(_ref_id(rb->data.get("m_GameObject", Variant())))) {
				target = *n;
			}
		}
		if (!target || !Object::cast_to<PhysicsBody3D>(target) || !_same_tree(pj.joint, target)) {
			_warn("HingeJoint '" + String(pj.joint->get_parent() ? pj.joint->get_parent()->get_name() : StringName()) + "': the connected Rigidbody was not found in this file; the joint is attached to the world.");
			continue;
		}
		pj.joint->set("node_b", pj.joint->get_path_to(target));
	}
	pending_joints.clear();
}

Transform3D UnitySceneConverter::_global_transform(const Node3D *p_node) {
	Transform3D t = p_node->get_transform();
	for (const Node3D *p = Object::cast_to<Node3D>(p_node->get_parent()); p; p = Object::cast_to<Node3D>(p->get_parent())) {
		t = p->get_transform() * t;
	}
	return t;
}

// The bone name to compare: the importers replace characters a node name cannot hold.
static String _bone_key(const String &p_name) {
	String key = p_name;
	for (const char *bad : { ":", ".", "/", "@", "%" }) {
		key = key.replace(bad, "_");
	}
	return key.to_lower();
}

void UnitySceneConverter::_resolve_pending_skins() {
	if (pending_skins.is_empty()) {
		return;
	}
	if (!ClassDB::class_exists("SkinBoneDriver")) {
		pending_skins.clear();
		return;
	}
	for (const PendingSkin &ps : pending_skins) {
		if (!ps.skeleton) {
			continue;
		}
		HashMap<String, Node3D *> by_name;
		Vector<Node3D *> in_order;
		for (int i = 0; i < ps.bones.size(); i++) {
			Node3D *n = _resolve_transform(_ref_id(ps.bones[i]));
			in_order.push_back(n);
			if (n) {
				by_name[_bone_key(String(n->get_name()))] = n;
			}
		}
		Node *driver = Object::cast_to<Node>(ClassDB::instantiate("SkinBoneDriver"));
		if (!driver) {
			continue;
		}
		driver->set_name("SkinBoneDriver");
		ps.skeleton->add_child(driver, true);
		Array paths;
		paths.resize(ps.skeleton->get_bone_count());
		for (int i = 0; i < paths.size(); i++) {
			paths[i] = NodePath();
		}
		int matched = 0;
		int by_index = 0;
		// First by position: m_Bones is ordered like the bind poses of the mesh, and so is the skin of the model.
		if (ps.skin.is_valid()) {
			for (int i = 0; i < in_order.size() && i < ps.skin->get_bind_count(); i++) {
				int bone = ps.skin->get_bind_bone(i);
				if (bone < 0 || bone >= paths.size()) {
					bone = ps.skeleton->find_bone(ps.skin->get_bind_name(i));
				}
				if (bone >= 0 && bone < paths.size() && in_order[i] && NodePath(paths[bone]).is_empty()) {
					paths[bone] = driver->get_path_to(in_order[i]);
					matched++;
					by_index++;
				}
			}
		}
		// Then by name for the bones that are left.
		for (int i = 0; i < ps.skeleton->get_bone_count(); i++) {
			if (!NodePath(paths[i]).is_empty()) {
				continue;
			}
			Node3D **n = by_name.getptr(_bone_key(ps.skeleton->get_bone_name(i)));
			if (n && *n) {
				paths[i] = driver->get_path_to(*n);
				matched++;
			}
		}
		if (by_index > 0) {
			UnityImportReport::count(vformat("skin:bones matched by position in the skin of the model: %d", by_index));
		}
		driver->set("bone_nodes", paths);
		UnityImportReport::count(vformat("skin:bones of a skinned mesh driven by prefab objects: %d of %d skeleton bones", matched, ps.skeleton->get_bone_count()));
	}
	pending_skins.clear();
}

void UnitySceneConverter::_resolve_pending_links() {
	for (const PendingLink &l : pending_links) {
		Node3D *start = _resolve_transform(l.start_transform);
		Node3D *end = _resolve_transform(l.end_transform);
		if (!start || !end) {
			_warn("OffMeshLink '" + String(l.link->get_name()) + "': start or end transform was not found.");
			continue;
		}
		const Transform3D inverse = _global_transform(l.link).affine_inverse();
		l.link->set("start_position", inverse.xform(_global_transform(start).origin));
		l.link->set("end_position", inverse.xform(_global_transform(end).origin));
	}
	pending_links.clear();
}

Node3D *UnitySceneConverter::_resolve_transform(int64_t p_transform_id) {
	if (p_transform_id == 0) {
		return nullptr;
	}
	if (Node3D **n = transform_nodes.getptr(p_transform_id)) {
		return *n;
	}
	const UnityYAML::Document *t = _doc(p_transform_id);
	if (!t || !t->stripped) {
		return nullptr;
	}
	// A stripped transform stands for an object inside a nested prefab instance.
	const int64_t instance_id = _ref_id(t->data.get("m_PrefabInstance", Variant()));
	const int64_t source_id = _ref_id(t->data.get("m_CorrespondingSourceObject", Variant()));
	_create_instance(instance_id);
	UnitySceneConverter **inst = instances.getptr(instance_id);
	if (inst && *inst) {
		// The object may live in a prefab nested inside the instance's prefab (variants, prefabs of prefabs): ids are those of
		// the innermost file.
		UnitySceneConverter *owner = (*inst)->_converter_owning(source_id);
		if (owner) {
			if (Node3D **n = owner->transform_nodes.getptr(source_id)) {
				return *n;
			}
		}
	}
	return nullptr;
}

Node3D *UnitySceneConverter::_create_instance(int64_t p_instance_id) {
	if (Node3D **existing = instance_roots.getptr(p_instance_id)) {
		return *existing;
	}
	if (instances_in_progress.has(p_instance_id)) {
		UnityImportReport::count("warning:prefab instance not created (it contains itself) in " + UnityImportReport::mark(path.get_file()));
		return nullptr;
	}
	const UnityYAML::Document *inst = _doc(p_instance_id);
	if (!inst || inst->class_id != CLASS_PREFAB_INSTANCE) {
		return nullptr;
	}
	instances_in_progress.insert(p_instance_id);

	Dictionary mod = inst->data.get("m_Modification", Dictionary());
	const Variant source_ref = inst->data.get("m_SourcePrefab", Variant());
	if (source_ref.get_type() == Variant::NIL) {
		UnityImportReport::count("warning:prefab instance not created (it has no source prefab) in " + UnityImportReport::mark(path.get_file()));
		instances_in_progress.erase(p_instance_id);
		return nullptr;
	}
	const String source_path = UnityProject::get_path(_ref_guid(source_ref));
	if (source_path.is_empty()) {
		_warn("Prefab with GUID " + _ref_guid(source_ref) + " was not found in the project.");
		UnityImportReport::count("warning:prefab instance not created (prefab file not found) in " + UnityImportReport::mark(path.get_file()));
		instances_in_progress.erase(p_instance_id);
		return nullptr;
	}

	if (_is_model_file(source_path)) {
		Node3D *model_root = _create_model_instance(p_instance_id, *inst, source_path);
		instances_in_progress.erase(p_instance_id);
		return model_root;
	}

	UnitySceneConverter *conv = memnew(UnitySceneConverter);
	owned_converters.push_back(conv);
	// Components this instance removes (Override > Removed Component) are not built at all, whatever they would become
	// (a UI document, a collider, a renderer, a script); removals of the outer files apply to the nested ones too.
	conv->removed_components = removed_components;
	{
		Variant removed = mod.get("m_RemovedComponents", Array());
		if (removed.get_type() == Variant::ARRAY) {
			for (const Variant &r : Array(removed)) {
				const int64_t rid = _ref_id(r);
				if (rid != 0) {
					conv->removed_components.insert(rid);
				}
			}
		}
	}
	Node *converted = conv->convert(source_path, warnings, depth + 1);
	baked_light_count += conv->baked_light_count;
	instances[p_instance_id] = conv;
	Node3D *root3d = Object::cast_to<Node3D>(converted);
	if (!root3d) {
		UnityImportReport::count("warning:prefab instance not created (" + String(converted ? "its root is not a 3D node" : "the prefab could not be converted") + "): " + UnityImportReport::mark(source_path.get_file()));
		if (converted) {
			memdelete(converted);
		}
		instances_in_progress.erase(p_instance_id);
		return nullptr;
	}
	instance_roots[p_instance_id] = root3d;
	_apply_modifications(*inst, conv);

	Node3D *parent = _resolve_transform(_ref_id(mod.get("m_TransformParent", Variant())));
	if (parent) {
		parent->add_child(root3d, true);
	} else if (_ref_id(mod.get("m_TransformParent", Variant())) != 0) {
		UnityImportReport::count("warning:prefab instance not attached (its parent object was not found): " + UnityImportReport::mark(source_path.get_file()) + " in " + UnityImportReport::mark(path.get_file()));
	}
	instances_in_progress.erase(p_instance_id);
	return root3d;
}

bool UnitySceneConverter::_is_model_file(const String &p_path) {
	const String ext = p_path.get_extension().to_lower();
	return ext == "fbx" || ext == "gltf" || ext == "glb" || ext == "dae" || ext == "obj" || ext == "blend";
}

// The model's nodes become plain nodes of the converted scene (not a nested scene instance), so that the nodes added
// next to them (Animator, scripts) and the model's own nodes are saved once. Unique names ("%GeneralSkeleton") are
// local to the model, so two characters of the same model would clash; they are turned into plain relative paths,
// also inside the model's own animations.
void UnitySceneConverter::_flatten_model_instance(Node *p_root) {
	p_root->set_scene_file_path(String());
	HashMap<String, Node *> unique;
	LocalVector<Node *> stack;
	LocalVector<AnimationPlayer *> players;
	stack.push_back(p_root);
	while (!stack.is_empty()) {
		Node *n = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		if (n != p_root && n->is_unique_name_in_owner()) {
			unique[String(n->get_name())] = n;
			n->set_unique_name_in_owner(false);
		}
		if (AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(n)) {
			players.push_back(ap);
		}
		for (int i = 0; i < n->get_child_count(); i++) {
			stack.push_back(n->get_child(i));
		}
	}
	for (AnimationPlayer *ap : players) {
		Node *base = ap->get_node_or_null(ap->get_root_node());
		if (!base) {
			continue;
		}
		LocalVector<StringName> lib_names;
		ap->get_animation_library_list(&lib_names);
		for (const StringName &ln : lib_names) {
			Ref<AnimationLibrary> old_lib = ap->get_animation_library(ln);
			Ref<AnimationLibrary> new_lib;
			new_lib.instantiate();
			LocalVector<StringName> anim_names;
			old_lib->get_animation_list(&anim_names);
			for (const StringName &an : anim_names) {
				Ref<Animation> a = old_lib->get_animation(an)->duplicate(true);
				for (int t = 0; t < a->get_track_count(); t++) {
					const NodePath np = a->track_get_path(t);
					const String first = np.get_name_count() > 0 ? String(np.get_name(0)) : String();
					if (!first.begins_with("%")) {
						continue;
					}
					Node **target = unique.getptr(first.substr(1));
					if (!target) {
						continue;
					}
					Vector<StringName> subnames;
					for (int k = 0; k < np.get_subname_count(); k++) {
						subnames.push_back(np.get_subname(k));
					}
					a->track_set_path(t, NodePath(String(base->get_path_to(*target)) + (subnames.is_empty() ? String() : String(":") + np.get_concatenated_subnames())));
				}
				new_lib->add_animation(an, a);
			}
			ap->remove_animation_library(ln);
			ap->add_animation_library(ln, new_lib);
		}
	}
}

// A model file (FBX, glTF...) placed in a scene: Unity stores it as a prefab instance whose source is the model.
// The imported model scene (meshes, skeleton, skinning, its own clips) is instanced as it is, and the overrides in
// the instance (name, root transform, Animator controller) are applied on top of it.
Node3D *UnitySceneConverter::_create_model_instance(int64_t p_instance_id, const UnityYAML::Document &p_instance, const String &p_source_path) {
	Ref<PackedScene> model = ResourceLoader::load(p_source_path, "PackedScene");
	if (model.is_null()) {
		_warn("Model could not be loaded (not imported yet or unsupported format): " + p_source_path);
		return nullptr;
	}
	Node3D *root3d = Object::cast_to<Node3D>(model->instantiate());
	if (!root3d) {
		return nullptr;
	}
	_flatten_model_instance(root3d);
	UnitySceneConverter *conv = memnew(UnitySceneConverter);
	owned_converters.push_back(conv);
	conv->path = p_source_path;
	conv->warnings = warnings;
	conv->depth = depth + 1;
	// The Unity ids of the model's parts come from its .meta file; unknown ids of a Transform or GameObject are the root.
	conv->node_trs[root3d] = TRS();
	conv->model_root = root3d;
	conv->model_path = p_source_path;
	instance_roots[p_instance_id] = root3d;
	instances[p_instance_id] = conv;
	_apply_modifications(p_instance, conv);

	Dictionary mod = p_instance.data.get("m_Modification", Dictionary());
	Node3D *parent = _resolve_transform(_ref_id(mod.get("m_TransformParent", Variant())));
	if (parent) {
		parent->add_child(root3d, true);
	}
	UnityImportReport::count("model instance (kept with its skeleton, skinning and clips)");
	return root3d;
}

// Sets a value inside a script's serialized fields by a Unity property path: "speed", "settings.speed", "items.Array.data[2]",
// "items.Array.size". Missing dictionaries and list entries are created.
static bool _set_field_path(Dictionary &r_fields, const String &p_path, const Variant &p_value) {
	Vector<String> parts = p_path.split(".");
	if (parts.is_empty()) {
		return false;
	}
	// A stack of containers, so that arrays (copied by value in Variant) are written back.
	struct Step {
		bool is_index = false;
		String key;
		int index = 0;
		bool is_size = false;
	};
	Vector<Step> steps;
	for (int i = 0; i < parts.size(); i++) {
		const String &seg = parts[i];
		if (seg == "Array" && i + 1 < parts.size()) {
			const String &next = parts[i + 1];
			Step st;
			if (next == "size") {
				st.is_size = true;
			} else if (next.begins_with("data[") && next.ends_with("]")) {
				st.is_index = true;
				st.index = next.substr(5, next.length() - 6).to_int();
			} else {
				return false;
			}
			steps.push_back(st);
			i++;
			continue;
		}
		Step st;
		st.key = seg;
		steps.push_back(st);
	}
	if (steps.is_empty() || steps[0].is_index || steps[0].is_size) {
		return false;
	}
	for (const Step &st : steps) {
		if (st.is_index && (st.index < 0 || st.index > 100000)) {
			return false;
		}
	}
	// Recursive writer.
	struct Writer {
		static bool write(Variant &r_target, const Vector<Step> &p_steps, int p_at, const Variant &p_value) {
			const Step &st = p_steps[p_at];
			const bool last = p_at == p_steps.size() - 1;
			if (st.is_size) {
				if (r_target.get_type() != Variant::ARRAY || !last) {
					return false;
				}
				Array a = r_target;
				a.resize(MAX(0, (int)UnityYAML::to_int(p_value, 0)));
				r_target = a;
				return true;
			}
			if (st.is_index) {
				if (r_target.get_type() != Variant::ARRAY) {
					return false;
				}
				Array a = r_target;
				if (st.index >= a.size()) {
					a.resize(st.index + 1);
				}
				Variant elem = a[st.index];
				if (last) {
					a[st.index] = p_value;
				} else {
					const bool next_is_list = p_steps[p_at + 1].is_index || p_steps[p_at + 1].is_size;
					// A list of lists (collider paths): the element is a list when the next step indexes it.
					if (elem.get_type() == Variant::DICTIONARY && Dictionary(elem).is_empty() && next_is_list) {
						elem = Array();
					}
					if (elem.get_type() != Variant::DICTIONARY && elem.get_type() != Variant::ARRAY) {
						elem = next_is_list ? Variant(Array()) : Variant(Dictionary());
					}
					if (!write(elem, p_steps, p_at + 1, p_value)) {
						return false;
					}
					a[st.index] = elem;
				}
				r_target = a;
				return true;
			}
			if (r_target.get_type() != Variant::DICTIONARY) {
				return false;
			}
			Dictionary d = r_target;
			if (last) {
				d[st.key] = p_value;
				r_target = d;
				return true;
			}
			Variant child = d.get(st.key, Variant());
			// An empty list is saved as `{}` by some Unity versions: it is a list as soon as an entry or its size is set.
			if (child.get_type() == Variant::DICTIONARY && Dictionary(child).is_empty() && (p_steps[p_at + 1].is_index || p_steps[p_at + 1].is_size)) {
				child = Array();
			}
			if (child.get_type() != Variant::DICTIONARY && child.get_type() != Variant::ARRAY) {
				child = p_steps[p_at + 1].is_index || p_steps[p_at + 1].is_size ? Variant(Array()) : Variant(Dictionary());
			}
			if (!write(child, p_steps, p_at + 1, p_value)) {
				return false;
			}
			d[st.key] = child;
			r_target = d;
			return true;
		}
	};
	Variant root = r_fields;
	if (!Writer::write(root, steps, 0, p_value)) {
		return false;
	}
	r_fields = root;
	return true;
}

void UnitySceneConverter::_apply_modifications(const UnityYAML::Document &p_instance, UnitySceneConverter *p_source) {
	Dictionary mod = p_instance.data.get("m_Modification", Dictionary());
	Variant list = mod.get("m_Modifications", Array());
	if (list.get_type() != Variant::ARRAY) {
		return;
	}
	HashSet<Node3D *> dirty;
	HashMap<Node3D *, UnitySceneConverter *> dirty_owner;
	Array arr = list;
	int unsupported = 0;
	int applied_2d = 0;
	HashMap<String, int> list_sizes; // Lists whose size the instance set, by property path.
	// Why overrides were not applied, by property (the first name of its path): the report shows them for the next check.
	HashMap<String, int> skipped;
	auto skip = [&](const String &p_reason, const String &p_prop) {
		skipped[p_reason + " (" + p_prop.get_slice(".", 0) + ")"]++;
	};
	// Components and objects the instance removed from its prefab (Unity: "Removed Component" / "Removed GameObject").
	{
		Variant removed_gos = mod.get("m_RemovedGameObjects", Array());
		if (removed_gos.get_type() == Variant::ARRAY) {
			for (const Variant &r : Array(removed_gos)) {
				UnitySceneConverter *owner = p_source->_converter_owning(_ref_id(r));
				Node3D **gn = (owner ? owner : p_source)->go_nodes.getptr(_ref_id(r));
				if (gn && *gn && (*gn)->get_parent()) {
					Node3D *go = *gn;
					go->get_parent()->remove_child(go);
					removed_nodes.push_back(go);
				}
			}
		}
	}
	for (const Variant &entry : arr) {
		if (entry.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary e = entry;
		const int64_t target = _ref_id(e.get("target", Variant()));
		// The target may live in a prefab nested inside the source prefab (the ids are those of the innermost file).
		UnitySceneConverter *src = p_source->_converter_owning(target);
		if (!src) {
			src = p_source;
		}
		const String prop = e.get("propertyPath", "");
		const Variant value = e.get("value", Variant());

		if (p_source->model_root) {
			// Overrides of a model instance: the Animator's controller, and properties of the root.
			if (prop == "m_Controller") {
				UnityYAML::Document animator;
				animator.class_id = 95;
				animator.type_name = "Animator";
				animator.file_id = target;
				Dictionary data;
				data["m_Controller"] = e.get("objectReference", Variant());
				animator.data = data;
				Unity2DConverter::stash(p_source->model_root, animator, 0);
				continue;
			}
			if (!src->transform_nodes.has(target) && !src->go_nodes.has(target) && (target / 100000 == 4 || target / 100000 == 1)) {
				// Parts of the model are found by the name the .meta gives their id; anything else is the root.
				Node3D *part = p_source->model_root;
				const String part_name = UnityProject::get_sub_asset_name(p_source->model_path, target);
				if (!part_name.is_empty() && part_name != String(p_source->model_root->get_name())) {
					Node3D *found = Object::cast_to<Node3D>(p_source->model_root->find_child(part_name, true, false));
					if (found) {
						part = found;
						if (!p_source->node_trs.has(found)) {
							const Transform3D xf = found->get_transform();
							TRS t;
							t.position = to_godot_position(xf.origin); // The conversion is its own inverse (Z mirror).
							t.rotation = to_godot_rotation(xf.basis.get_rotation_quaternion());
							t.scale = xf.basis.get_scale();
							p_source->node_trs[found] = t;
						}
					}
				}
				src->transform_nodes[target] = part;
			}
		}
		if (Node3D **un = src->component_nodes.getptr(target)) {
			if ((*un)->has_meta(UnityUGUIConverter::STASH_META) && _apply_ui_override(*un, target, prop, value, e.get("objectReference", Variant()))) {
				continue;
			}
		}
		Node3D *node = nullptr;
		if (Node3D **n = src->transform_nodes.getptr(target)) {
			node = *n;
		} else if (Node3D **g = src->go_nodes.getptr(target)) {
			node = *g;
		}
		if (!node) {
			Node3D **cn = src->component_nodes.getptr(target);
			// A 2D component (tilemap, sprite renderer, collider...): the override is written into its stashed data, which the 2D
			// conversion reads once the whole scene is built, so tiles set on a prefab instance end up in the Tilemap.
			if (cn && (*cn)->has_meta("_unity_2d")) {
				Array stash_list = (*cn)->get_meta("_unity_2d");
				bool done = false;
				bool leftover = false;
				for (int i = 0; i < stash_list.size() && !done; i++) {
					Dictionary entry_doc = stash_list[i];
					if (int64_t(entry_doc.get("file_id", 0)) != target) {
						continue;
					}
					const Variant ref = e.get("objectReference", Variant());
					const bool is_object = ref.get_type() == Variant::DICTIONARY && (_ref_id(ref) != 0 || !_ref_guid(ref).is_empty());
					// Entries after the size that the instance set are leftovers of a longer list: they do not grow it.
					const int arr_at = prop.find(".Array.");
					if (arr_at >= 0) {
						const String list_path = itos(target) + ":" + prop.left(arr_at); // Per component: many tilemaps use the same path.
						if (prop.ends_with(".Array.size")) {
							list_sizes[itos(target) + ":" + prop.left(prop.length() - 11)] = (int)UnityYAML::to_int(value, 0);
						} else if (prop.substr(arr_at).begins_with(".Array.data[") && list_sizes.has(list_path)) {
							const int idx = prop.substr(arr_at + 12).to_int();
							// A tilemap list saved with size 0 and entries after it (every override of a prefab whose tilemaps start empty) still
							// holds those entries in Unity: the tiles exist only there. The size is ignored when it is 0.
							const bool zero_tile_list = list_sizes[list_path] == 0 && prop.begins_with("m_Tile");
							if (idx >= list_sizes[list_path] && !zero_tile_list) {
								skip("entry beyond the size of its list", prop);
								leftover = true;
								break;
							}
						}
					}
					Dictionary data = entry_doc.get("data", Dictionary());
					if (!entry_doc.has("own_copy")) {
						// The first override takes a private copy, so other instances of the same prefab are not changed.
						data = data.duplicate(true);
						entry_doc["own_copy"] = true;
					}
					if (_set_field_path(data, prop, is_object ? ref : value)) {
						entry_doc["data"] = data;
						stash_list[i] = entry_doc;
						done = true;
					}
					break;
				}
				if (done) {
					(*cn)->set_meta("_unity_2d", stash_list);
					applied_2d++;
					continue;
				}
				if (leftover) {
					continue;
				}
			}
			if (cn && prop == "m_Enabled") {
				// A 3D collider switched on or off by the instance: its shape (the only shape of the object) follows.
				const UnityYAML::Document *cdoc = src->_doc(target);
				if (cdoc && cdoc->type_name.ends_with("Collider")) {
					CollisionShape3D *only = nullptr;
					int shapes = 0;
					for (int k = 0; k < (*cn)->get_child_count(); k++) {
						if (CollisionShape3D *cs = Object::cast_to<CollisionShape3D>((*cn)->get_child(k))) {
							only = cs;
							shapes++;
						}
					}
					if (only && shapes == 1) {
						only->set_disabled(UnityYAML::to_int(value, 1) == 0);
						continue;
					}
				}
			}
			if (cn && prop.begins_with("m_Materials.Array.data[") && prop.ends_with("]")) {
				// A renderer's material list: the instance replaces material number N.
				MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(*cn);
				for (int k = 0; !mi && k < (*cn)->get_child_count(); k++) {
					mi = Object::cast_to<MeshInstance3D>((*cn)->get_child(k));
				}
				const int slot = prop.substr(23, prop.length() - 24).to_int();
				Ref<Material> mat = _load_material(e.get("objectReference", Variant()));
				if (mi && mat.is_valid() && slot >= 0 && (mi->get_mesh().is_null() || slot < mi->get_mesh()->get_surface_count())) {
					mi->set_surface_override_material(slot, mat);
					continue;
				}
			}
			// A script component of the prefab: serialized field or enabled flag.
			if (cn && (*cn)->has_meta("unity_components")) {
				Array infos = (*cn)->get_meta("unity_components");
				bool applied = false;
				for (int i = 0; i < infos.size() && !applied; i++) {
					Dictionary info = infos[i];
					if (int64_t(info.get("id", 0)) != target) {
						continue;
					}
					const Variant ref = e.get("objectReference", Variant());
					if (prop == "m_Enabled") {
						info["enabled"] = UnityYAML::to_int(value, 1) != 0;
						applied = true;
					} else if (!prop.begins_with("m_")) {
						// A serialized field, also nested ("settings.speed") or inside a list ("items.Array.data[2]", "items.Array.size").
						// An object reference is kept raw: the file that contains the instance resolves it once the prefab is in its tree.
						const bool is_object = ref.get_type() == Variant::DICTIONARY && (_ref_id(ref) != 0 || !_ref_guid(ref).is_empty());
						const bool is_none = ref.get_type() == Variant::DICTIONARY && !is_object && String(value).is_empty() && Dictionary(ref).has("fileID");
						Dictionary fields = info.get("fields", Dictionary());
						if (_set_field_path(fields, prop, (is_object || is_none) ? ref : value)) {
							info["fields"] = fields;
							if (is_object) {
								info["resolved"] = false;
							}
							applied = true;
						}
					}
					infos[i] = info;
				}
				if (applied) {
					(*cn)->set_meta("unity_components", infos);
					continue;
				}
			}
			unsupported++;
			skip(cn == nullptr ? "target component not found in the prefab" : (*cn)->has_meta("_unity_2d") ? "2D component data did not accept the path"
																										   : "component has nothing to override",
					prop);
			continue;
		}
		if (prop == "m_Name") {
			node->set_name(String(value));
		} else if (prop == "m_TagString") {
			if (String(value) == "Untagged" || String(value).is_empty()) {
				node->remove_meta("unity_tag");
			} else {
				node->set_meta("unity_tag", String(value));
				node->add_to_group(String(value), true);
			}
		} else if (prop == "m_Layer") {
			const int layer = UnityYAML::to_int(value);
			node->set_meta("unity_layer", layer);
			if (node->has_meta("_unity_layer")) {
				node->set_meta("_unity_layer", layer); // Not converted to 2D bodies yet: they are made with this layer.
			}
			// The bodies and areas of this object follow the new layer (and the collision matrix row of it).
			Vector<Node *> bodies;
			bodies.push_back(node);
			for (int i = 0; i < node->get_child_count(); i++) {
				if (!node->get_child(i)->has_meta("unity_go")) {
					bodies.push_back(node->get_child(i));
				}
			}
			for (Node *b : bodies) {
				if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(b)) {
					if (co->get_collision_layer() != 0) {
						co->set_collision_layer(UnityPhysicsConverter::layer_bit(layer));
					}
					if (co->get_collision_mask() != 0) {
						co->set_collision_mask(UnityPhysicsConverter::collision_mask(layer, false));
					}
				} else if (CollisionObject2D *co2 = Object::cast_to<CollisionObject2D>(b)) {
					if (co2->get_collision_layer() != 0) {
						co2->set_collision_layer(UnityPhysicsConverter::layer_bit(layer));
					}
					if (co2->get_collision_mask() != 0) {
						co2->set_collision_mask(UnityPhysicsConverter::collision_mask(layer, true));
					}
				}
			}
		} else if (prop == "m_IsActive") {
			const bool active = UnityYAML::to_int(value, 1) != 0;
			node->set_visible(active);
			node->set_process_mode(active ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
		} else if (prop.begins_with("m_LocalPosition.") || prop.begins_with("m_LocalRotation.") || prop.begins_with("m_LocalScale.")) {
			TRS &t = src->node_trs[node];
			dirty_owner[node] = src;
			const String axis = prop.get_extension();
			const double v = UnityYAML::to_float(value);
			Vector3 *vec = nullptr;
			if (prop.begins_with("m_LocalPosition.")) {
				vec = &t.position;
			} else if (prop.begins_with("m_LocalScale.")) {
				vec = &t.scale;
			}
			if (vec) {
				if (axis == "x") {
					vec->x = v;
				} else if (axis == "y") {
					vec->y = v;
				} else if (axis == "z") {
					vec->z = v;
				}
			} else {
				Quaternion q = t.rotation;
				if (axis == "x") {
					q.x = v;
				} else if (axis == "y") {
					q.y = v;
				} else if (axis == "z") {
					q.z = v;
				} else if (axis == "w") {
					q.w = v;
				}
				t.rotation = q;
			}
			dirty.insert(node);
		} else if (prop.begins_with("m_LocalEulerAnglesHint") || prop == "m_RootOrder" || prop.begins_with("m_ConstrainProportionsScale")) {
			// Editor-only hints.
		} else {
			unsupported++;
			skip("property of the object itself", prop);
		}
	}
	for (Node3D *n : dirty) {
		UnitySceneConverter *owner = dirty_owner.has(n) ? dirty_owner[n] : p_source;
		TRS &t = owner->node_trs[n];
		if (t.rotation.length_squared() > CMP_EPSILON) {
			t.rotation = t.rotation.normalized();
		}
		owner->_apply_trs(n);
	}
	if (applied_2d > 0) {
		UnityImportReport::count("converted:prefab overrides applied to 2D components", applied_2d);
		UnityImportReport::count("converted:prefab overrides applied in " + UnityImportReport::mark(p_source->path.get_file()), applied_2d);
	}
	for (const KeyValue<String, int> &kv : skipped) {
		UnityImportReport::count("warning:prefab override not applied: " + kv.key, kv.value);
		UnityImportReport::count("warning:prefab overrides skipped in " + UnityImportReport::mark(p_source->path.get_file()), kv.value);
	}
	if (unsupported > 0) {
		_warn(itos(unsupported) + " property override(s) of prefab instances (components, materials, added objects) were not applied.");
	}
}

// Canvas layers and Controls below a 3D object (or below a layer) do not follow the visibility of the objects above them: a document
// of an inactive game object would be shown. Each such node keeps its own flag (meta "unity_self_active"), and is hidden while
// an object above it is hidden; SetActive in the C# layer refreshes it the other way round.
static bool _ancestors_visible(const Node *p_node) {
	for (const Node *a = p_node->get_parent(); a; a = a->get_parent()) {
		if (const Node3D *n3 = Object::cast_to<Node3D>(a)) {
			if (!n3->is_visible()) {
				return false;
			}
		} else if (const CanvasItem *ci = Object::cast_to<CanvasItem>(a)) {
			if (!ci->is_visible()) {
				return false;
			}
		} else if (const CanvasLayer *cl = Object::cast_to<CanvasLayer>(a)) {
			if (!cl->is_visible()) {
				return false;
			}
		}
	}
	return true;
}

// Unity's layer of an object is also its render layer: a camera draws what its culling mask contains. Godot has 20 render layers
// (bit = layer number, so layer 5 is bit 5). 2D parents that draw nothing themselves carry the layers of everything below
// them, because Godot hides the children of a canvas item that a camera does not see, Unity does not.
static uint32_t _apply_render_layers(Node *p_node, int p_layer, bool p_camera_canvas = false) {
	if (Object::cast_to<CanvasLayer>(p_node)) {
		// The nearest canvas decides how its Controls are filtered (see below).
		p_camera_canvas = p_node->has_meta("unity_canvas_camera");
	}
	if (p_node->has_meta("unity_layer")) {
		p_layer = (int)UnityYAML::to_int(p_node->get_meta("unity_layer"));
	}
	uint32_t own = 0;
	if (p_layer >= 0 && p_layer < 20) {
		own = 1u << p_layer;
	} else if (p_layer >= 20) {
		UnityImportReport::count("warning:layer " + itos(p_layer) + " is above the 20 render layers of GodotN, objects on it stay on layer 0 for cameras");
		own = 1;
	}
	uint32_t below = 0;
	for (int i = 0; i < p_node->get_child_count(); i++) {
		below |= _apply_render_layers(p_node->get_child(i), p_layer, p_camera_canvas);
	}
	if (own == 0) {
		own = 1;
	}
	if (VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(p_node)) {
		vi->set_layer_mask(own);
	}
	if (CanvasItem *ci = Object::cast_to<CanvasItem>(p_node)) {
		const String cls = ci->get_class();
		if (Object::cast_to<Control>(ci) && !p_camera_canvas) {
			// User interface of a Screen Space - Overlay canvas: ignores the cameras' culling masks in Unity (and the default UI layer 5
			// would otherwise hide the HUD from a view that an overlay camera claims that layer for). Controls stay on the first layer
			// and add nothing to the layers of their parents. The Controls of a canvas bound to a camera keep their layer: that camera's
			// culling mask filters them, and the camera stack hands the canvas to that camera's overlay view.
			ci->set_visibility_layer(1);
			return 0;
		}
		const bool container = cls == "Node2D" || cls == "Control";
		const uint32_t mask = container ? (own | below) : own;
		ci->set_visibility_layer(mask);
		return mask;
	}
	if (Camera3D *cam = Object::cast_to<Camera3D>(p_node)) {
		if (cam->has_meta("unity_camera")) {
			Dictionary d = cam->get_meta("unity_camera");
			if (d.has("culling_mask")) {
				cam->set_cull_mask((uint32_t)(UnityYAML::to_int(d["culling_mask"]) & 0xFFFFF));
			}
		}
	}
	return below | own;
}

static void _apply_ui_visibility(Node *p_node) {
	CanvasLayer *layer = Object::cast_to<CanvasLayer>(p_node);
	Control *control = Object::cast_to<Control>(p_node);
	const bool boundary = layer || (control && p_node->get_parent() && !Object::cast_to<CanvasItem>(p_node->get_parent()) && !Object::cast_to<CanvasLayer>(p_node->get_parent()));
	if (boundary) {
		const bool self_visible = layer ? layer->is_visible() : control->is_visible();
		p_node->set_meta("unity_self_active", self_visible);
		if (self_visible && !_ancestors_visible(p_node)) {
			if (layer) {
				layer->set_visible(false);
			} else {
				control->set_visible(false);
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_apply_ui_visibility(p_node->get_child(i));
	}
}

Node *UnitySceneConverter::convert(const String &p_path, HashSet<String> *p_warnings, int p_depth) {
	path = p_path;
	warnings = p_warnings;
	depth = p_depth;
	is_scene = p_path.get_extension().to_lower() == "unity";
	UnityPhysicsConverter::load_layer_matrices(p_path, p_depth == 0);

	if (depth > MAX_PREFAB_DEPTH) {
		_warn("Prefab nesting is too deep (possible cycle) at " + p_path);
		return nullptr;
	}

	if (UnityYAML::parse_file(p_path, docs) != OK) {
		_warn("Could not read " + p_path);
		return nullptr;
	}
	for (int i = 0; i < docs.size(); i++) {
		doc_index[docs[i].file_id] = i;
	}
	if (docs.is_empty() || (docs[0].type_name.is_empty() && docs.size() == 1)) {
		_warn(p_path + " is not a Unity text-serialized file (binary serialization is not supported; set Asset Serialization to Force Text in Unity).");
		return nullptr;
	}

	// 1. All GameObjects.
	for (const UnityYAML::Document &d : docs) {
		if (d.class_id == CLASS_GAMEOBJECT && !d.stripped) {
			_build_game_object(d);
		}
	}

	// 2. Nested prefab instances.
	Vector<int64_t> instance_ids;
	for (const UnityYAML::Document &d : docs) {
		if (d.class_id == CLASS_PREFAB_INSTANCE) {
			instance_ids.push_back(d.file_id);
		}
	}
	for (int64_t id : instance_ids) {
		_create_instance(id);
	}

	// 2b. Components added to an object of a prefab instance (m_AddedComponents): they are documents of this file whose
	// GameObject is a stripped placeholder of the instance. They are built onto the instance's object, and their ids
	// registered so that script fields can point at them.
	for (const UnityYAML::Document &d : docs) {
		if (d.stripped || d.class_id == CLASS_GAMEOBJECT || d.class_id == CLASS_PREFAB_INSTANCE || d.class_id == CLASS_TRANSFORM || d.class_id == CLASS_RECT_TRANSFORM) {
			continue;
		}
		const int64_t go_id = _ref_id(d.data.get("m_GameObject", Variant()));
		const UnityYAML::Document *placeholder = go_id != 0 ? _doc(go_id) : nullptr;
		if (!placeholder || !placeholder->stripped || placeholder->class_id != CLASS_GAMEOBJECT) {
			continue;
		}
		Node3D *target = nullptr;
		String type;
		int64_t comp_id = 0;
		if (!_find_object(go_id, target, type, comp_id) || !target) {
			String prefab_name = "?";
			String reason = "its object was not found in the instance";
			const int64_t inst_id = _ref_id(placeholder->data.get("m_PrefabInstance", Variant()));
			if (const UnityYAML::Document *inst_doc = inst_id != 0 ? _doc(inst_id) : nullptr) {
				prefab_name = UnityProject::get_path(_ref_guid(inst_doc->data.get("m_SourcePrefab", Variant()))).get_file();
				if (!instance_roots.has(inst_id)) {
					reason = "the prefab instance was not created";
				}
			}
			if (reason.begins_with("its object")) {
				reason += "; " + _explain_missing(go_id);
			}
			UnityImportReport::count("warning:added component not built (" + reason + "): " + (d.type_name.is_empty() ? "class " + itos(d.class_id) : d.type_name) + " on an instance of " + UnityImportReport::mark(prefab_name) + " in " + UnityImportReport::mark(path.get_file()));
			UnityImportReport::count("prefab instance:added component on an object that was not converted");
			continue;
		}
		if ((d.class_id == CLASS_MONO_BEHAVIOUR || d.class_id == CLASS_UI_DOCUMENT) && UnityUIConverter::is_ui_document(d.data)) {
			// An object has at most one UI document; the one the instance adds replaces the prefab's own (Unity shows a
			// single document root there).
			for (int i = target->get_child_count() - 1; i >= 0; i--) {
				Node *child = target->get_child(i);
				if (child->get_class() == "UIDocument") {
					target->remove_child(child);
					memdelete(child);
					UnityImportReport::count("prefab instance:UI document of the prefab replaced by the one the instance adds");
				}
			}
		}
		Vector<const UnityYAML::Document *> one;
		one.push_back(&d);
		Node3D *primary = target;
		loose_shapes_out.clear();
		_add_components(*placeholder, String(target->get_name()), primary, one);
		loose_shapes_out.clear();
		component_nodes[d.file_id] = target;
	}

	// 3. Hierarchy. Siblings follow the order of the parent's m_Children list.
	Vector<Node3D *> roots;
	HashMap<int64_t, int> child_order;
	for (const UnityYAML::Document &d : docs) {
		if ((d.class_id == CLASS_TRANSFORM || d.class_id == CLASS_RECT_TRANSFORM) && !d.stripped && d.data.has("m_Children") && d.data["m_Children"].get_type() == Variant::ARRAY) {
			Array kids = d.data["m_Children"];
			for (int i = 0; i < kids.size(); i++) {
				child_order[_ref_id(kids[i])] = i;
			}
		}
	}
	Vector<const UnityYAML::Document *> transforms;
	for (const UnityYAML::Document &d : docs) {
		if ((d.class_id == CLASS_TRANSFORM || d.class_id == CLASS_RECT_TRANSFORM) && !d.stripped) {
			transforms.push_back(&d);
		}
	}
	// Stable insertion sort by the position in the parent's m_Children list.
	{
		Vector<const UnityYAML::Document *> sorted = transforms;
		for (int i = 1; i < sorted.size(); i++) {
			const UnityYAML::Document *key = sorted[i];
			const int *ok = child_order.getptr(key->file_id);
			int kv = ok ? *ok : 1 << 20;
			int j = i - 1;
			while (j >= 0) {
				const int *oj = child_order.getptr(sorted[j]->file_id);
				int jv = oj ? *oj : 1 << 20;
				if (jv <= kv) {
					break;
				}
				sorted.write[j + 1] = sorted[j];
				j--;
			}
			sorted.write[j + 1] = key;
		}
		transforms = sorted;
	}

	for (const UnityYAML::Document *t : transforms) {
		Node3D *node = transform_nodes.has(t->file_id) ? transform_nodes[t->file_id] : nullptr;
		if (!node) {
			continue;
		}
		const int64_t father = _ref_id(t->data.get("m_Father", Variant()));
		if (father == 0) {
			roots.push_back(node);
			continue;
		}
		Node3D *parent = _resolve_transform(father);
		if (parent && parent != node) {
			parent->add_child(node, true);
		} else {
			_warn("Parent of '" + String(node->get_name()) + "' was not found; it was moved to the scene root.");
			roots.push_back(node);
		}
	}
	// Prefab instances that were not attached to a parent are roots too.
	for (int64_t id : instance_ids) {
		Node3D **r = instance_roots.getptr(id);
		if (r && !(*r)->get_parent()) {
			roots.push_back(*r);
		}
	}

	// Honor the scene's own root ordering when available.
	for (const UnityYAML::Document &d : docs) {
		if (d.class_id == CLASS_SCENE_ROOTS && d.data.has("m_Roots") && d.data["m_Roots"].get_type() == Variant::ARRAY) {
			Array r = d.data["m_Roots"];
			Vector<Node3D *> ordered;
			for (const Variant &ref : r) {
				Node3D *n = _resolve_transform(_ref_id(ref));
				if (!n) {
					Node3D **inst_root = instance_roots.getptr(_ref_id(ref));
					n = inst_root ? *inst_root : nullptr;
				}
				if (n && roots.find(n) >= 0 && ordered.find(n) < 0) {
					ordered.push_back(n);
				}
			}
			for (Node3D *n : roots) {
				if (ordered.find(n) < 0) {
					ordered.push_back(n);
				}
			}
			roots = ordered;
		}
	}

	String base_name = p_path.get_file().get_basename();
	if (!is_scene && roots.size() == 1 && roots[0]) {
		root = roots[0];
	} else {
		root = memnew(Node3D);
		root->set_name(base_name);
		for (Node3D *n : roots) {
			root->add_child(n, true);
		}
	}

	if (is_scene) {
		for (const UnityYAML::Document &d : docs) {
			if (d.class_id == CLASS_RENDER_SETTINGS) {
				Ref<Environment> env;
				env.instantiate();
				env->set_background(Environment::BG_SKY);
				Ref<Sky> sky;
				sky.instantiate();
				Ref<ProceduralSkyMaterial> sky_mat;
				sky_mat.instantiate();
				sky->set_material(sky_mat);
				env->set_sky(sky);
				env->set_ambient_source(Environment::AMBIENT_SOURCE_COLOR);
				env->set_ambient_light_color(UnityYAML::to_color(d.data.get("m_AmbientSkyColor", Variant()), Color(0.2, 0.2, 0.2)));
				WorldEnvironment *we = memnew(WorldEnvironment);
				we->set_name("WorldEnvironment");
				we->set_environment(env);
				root->add_child(we, true);
				break;
			}
		}
	}

	if (is_scene && depth == 0) {
		_apply_volumes(root);
		_apply_cinemachine(root);
	}

	bool has_lightmap = false;
	float lightmap_indirect_scale = 1.0f;
	if (is_scene && depth == 0) {
		for (const UnityYAML::Document &d : docs) {
			if (d.class_id != UnityLightingConverter::CLASS_LIGHTMAP_SETTINGS) {
				continue;
			}
			Dictionary lighting;
			const String asset = UnityProject::get_path(_ref_guid(d.data.get("m_LightingSettings", Variant())));
			if (!asset.is_empty()) {
				Vector<UnityYAML::Document> ldocs;
				if (UnityYAML::parse_file(asset, ldocs) == OK) {
					for (const UnityYAML::Document &ld : ldocs) {
						if (ld.class_id == UnityLightingConverter::CLASS_LIGHTING_SETTINGS) {
							lighting = ld.data;
							break;
						}
					}
				}
			}
			Vector<String> gi_notes;
			float indirect_scale = 1.0f;
			LightmapGI *gi = UnityLightingConverter::make_lightmap_gi(d.data, lighting, baked_light_count > 0, gi_notes, indirect_scale);
			for (const String &n : gi_notes) {
				_warn(n);
			}
			if (gi) {
				root->add_child(gi, true);
				has_lightmap = true;
				lightmap_indirect_scale = indirect_scale;
			}
			break;
		}
	}
	if (depth == 0) {
		UnityLightingConverter::finish_lights(root, has_lightmap, lightmap_indirect_scale);
	}

	_attach_compound_shapes();
	_resolve_pending_links();
	_resolve_pending_skins();
	_resolve_pending_joints();
	_resolve_script_references(root); // Every file resolves its own ids; nested prefabs are done before their parent.

	if (depth == 0) {
		Node *converted = UnityUGUIConverter::convert(root, this);
		if (converted != root) {
			// The root itself was a UI object: it is no Node3D any more, nothing else is left to convert.
			UnityImportReport::count("ui:file whose root is a UI object");
			_apply_ui_visibility(converted);
			_apply_render_layers(converted, 0);
			_set_owner(converted, converted);
			return converted;
		}
		if (!Unity2DConverter::has_2d(root) || Unity2DConverter::has_3d_content(root)) {
			// Animators of 3D objects: clips and controllers become an AnimationPlayer and an AnimationTree.
			UnityAnimationConverter::build_animators_3d(root, this);
		}
		if (Unity2DConverter::has_2d(root)) {
			if (Unity2DConverter::has_3d_content(root)) {
				_warn("The file mixes 3D meshes and 2D components (sprites, tilemaps, 2D physics); the 2D parts were not converted.");
				Unity2DConverter::clear_stash(root);
			} else {
				Node2D *root2d = Unity2DConverter::flatten(root, this, is_scene);
				memdelete(root);
				root = nullptr;
				UnityCameraStacks::build(root2d);
				_apply_ui_visibility(root2d);
				_apply_render_layers(root2d, 0);
				_set_owner(root2d, root2d);
				return root2d;
			}
		}
		UnityParticleConverter::apply_world_gravity(root);
		UnityCameraStacks::build(root);
		_apply_ui_visibility(root);
		_apply_render_layers(root, 0);
		_set_owner(root, root);
	}
	return root;
}

Node *UnitySceneConverter::convert_file(const String &p_path, Vector<String> &r_warnings) {
	HashSet<String> warnings;
	UnitySceneConverter conv;
	Node *result = conv.convert(p_path, &warnings, 0);
	UnityAnimationConverter::add_reset_animations(result);
	// Detach the tree from the converter's bookkeeping (nodes are owned by the tree).
	for (const String &w : warnings) {
		r_warnings.push_back(w);
	}
	r_warnings.sort();
	return result;
}
