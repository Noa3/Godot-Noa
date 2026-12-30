/**************************************************************************/
/*  shader_warmup.cpp                                                     */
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

#include "shader_warmup.h"

#include "pso_trace.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/2d/node_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/particle_process_material.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "servers/rendering/renderer_geometry_instance.h"
#include "servers/rendering/rendering_server.h"

// Size of the grid the warm-up draws on. 3D: 8 columns of 1.8 units seen by a camera 11 units away. 2D: 8 columns of 32 pixels.
static const int GRID_COLUMNS = 8;
static const real_t GRID_CELL_3D = 1.8;
static const real_t GRID_CELL_2D = 32.0;
static const char *STAMP_PATH = "user://.shader_warmup";

enum NodeKind {
	KIND_NONE,
	KIND_3D,
	KIND_2D,
	KIND_LIGHT,
	KIND_ENVIRONMENT,
	KIND_CAMERA,
	KIND_TRACE_SURFACE, // A surface from a recorded trace: shader code, vertex format and primitive.
};

bool ShaderWarmup::_skip_property(const String &p_name, bool p_control) {
	static const char *skipped[] = {
		"script", "transform", "position", "rotation", "rotation_degrees", "scale", "skew", "quaternion", "basis",
		"global_position", "global_rotation", "global_transform", "skeleton", "process_mode", "process_priority",
		"process_physics_priority", "process_thread_group", "process_thread_group_order", "process_thread_messages",
		"owner", "unique_name_in_owner", "editor_description", "visible", "top_level", "autoplay", "playing",
		"custom_minimum_size", "pivot_offset", "size_flags_horizontal", "size_flags_vertical", "mouse_filter",
		"focus_mode", "theme", "tooltip_text", "clip_contents", nullptr
	};
	for (int i = 0; skipped[i]; i++) {
		if (p_name == skipped[i]) {
			return true;
		}
	}
	if (p_name.begins_with("metadata/") || p_name.begins_with("anchor") || p_name.begins_with("offset_") || p_name.begins_with("layout_") || p_name.begins_with("grow_")) {
		return true;
	}
	return p_control && p_name == "size";
}

int ShaderWarmup::_node_kind(const StringName &p_type) {
	if (p_type == SNAME("@trace_surface")) {
		return KIND_TRACE_SURFACE;
	}
	if (p_type == StringName() || !ClassDB::class_exists(p_type) || !ClassDB::can_instantiate(p_type)) {
		return KIND_NONE;
	}
	if (ClassDB::is_parent_class(p_type, "Camera3D")) {
		return KIND_CAMERA;
	}
	if (ClassDB::is_parent_class(p_type, "WorldEnvironment")) {
		return KIND_ENVIRONMENT;
	}
	if (ClassDB::is_parent_class(p_type, "Light3D")) {
		return KIND_LIGHT;
	}
	static const char *nodes_3d[] = { "MeshInstance3D", "MultiMeshInstance3D", "GPUParticles3D", "CPUParticles3D", "Sprite3D", "AnimatedSprite3D", "Label3D", "Decal", "FogVolume", nullptr };
	static const char *nodes_2d[] = { "Sprite2D", "AnimatedSprite2D", "GPUParticles2D", "CPUParticles2D", "Polygon2D", "Line2D", "MeshInstance2D", "MultiMeshInstance2D", "TileMapLayer", "PointLight2D", "DirectionalLight2D", "TextureRect", "ColorRect", "NinePatchRect", nullptr };
	for (int i = 0; nodes_3d[i]; i++) {
		if (ClassDB::is_parent_class(p_type, nodes_3d[i])) {
			return KIND_3D;
		}
	}
	for (int i = 0; nodes_2d[i]; i++) {
		if (ClassDB::is_parent_class(p_type, nodes_2d[i])) {
			return KIND_2D;
		}
	}
	return KIND_NONE;
}

void ShaderWarmup::_add_desc(const StringName &p_type, const Dictionary &p_properties) {
	int kind = _node_kind(p_type);
	if (kind == KIND_NONE) {
		return;
	}
	if (kind == KIND_CAMERA) {
		// The camera itself is not drawn. Its environment and camera attributes are used by the warm-up camera.
		if (camera_properties.is_empty()) {
			if (p_properties.has("environment")) {
				camera_properties["environment"] = p_properties["environment"];
			}
			if (p_properties.has("attributes")) {
				camera_properties["attributes"] = p_properties["attributes"];
			}
		}
		return;
	}

	uint32_t hash = p_type.hash();
	if (kind == KIND_LIGHT) {
		// One light per kind and shadow setting is enough to build the same shader variants.
		hash = hash_murmur3_one_32(bool(p_properties.get("shadow_enabled", false)) ? 1 : 0, hash);
		hash = hash_murmur3_one_32(p_properties.has("light_projector") ? 1 : 0, hash);
	} else if (kind == KIND_ENVIRONMENT) {
		// Only the first environment is used: a world has just one.
		for (const NodeDesc &d : world_descs) {
			if (_node_kind(d.type) == KIND_ENVIRONMENT) {
				return;
			}
		}
	} else {
		hash = hash_murmur3_one_32(Variant(p_properties).hash(), hash);
	}
	if (seen_hashes.has(hash)) {
		return;
	}
	seen_hashes.insert(hash);

	NodeDesc desc;
	desc.type = p_type;
	desc.properties = p_properties;
	desc.hash = hash;
	if (kind == KIND_LIGHT || kind == KIND_ENVIRONMENT) {
		world_descs.push_back(desc);
	} else {
		descs.push_back(desc);
	}
}

void ShaderWarmup::_collect_state(const Ref<SceneState> &p_state, int p_depth, HashSet<SceneState *> &r_visited) {
	if (p_state.is_null() || p_depth > 8 || r_visited.has(p_state.ptr())) {
		return;
	}
	r_visited.insert(p_state.ptr());

	_collect_state(p_state->get_base_scene_state(), p_depth + 1, r_visited);

	for (int i = 0; i < p_state->get_node_count(); i++) {
		Ref<PackedScene> instance = p_state->get_node_instance(i);
		if (instance.is_valid()) {
			_collect_state(instance->get_state(), p_depth + 1, r_visited);
			continue;
		}
		StringName type = p_state->get_node_type(i);
		if (_node_kind(type) == KIND_NONE) {
			continue;
		}
		bool control = ClassDB::is_parent_class(type, "Control");
		Dictionary properties;
		for (int p = 0; p < p_state->get_node_property_count(i); p++) {
			String name = p_state->get_node_property_name(i, p);
			if (!_skip_property(name, control)) {
				properties[name] = p_state->get_node_property_value(i, p);
			}
		}
		_add_desc(type, properties);
	}
}

void ShaderWarmup::_collect_resource(const Ref<Resource> &p_resource) {
	if (p_resource.is_null()) {
		return;
	}

	Ref<PackedScene> scene = p_resource;
	if (scene.is_valid()) {
		HashSet<SceneState *> visited;
		_collect_state(scene->get_state(), 0, visited);
		return;
	}

	Ref<Mesh> mesh = p_resource;
	if (mesh.is_valid()) {
		Dictionary props;
		props["mesh"] = mesh;
		_add_desc("MeshInstance3D", props);
		return;
	}

	Ref<Environment> environment = p_resource;
	if (environment.is_valid()) {
		Dictionary props;
		props["environment"] = environment;
		_add_desc("WorldEnvironment", props);
		return;
	}

	if (p_resource->is_class("CameraAttributes")) {
		if (!camera_properties.has("attributes")) {
			camera_properties["attributes"] = p_resource;
		}
		return;
	}

	Ref<Material> material = p_resource;
	if (material.is_null()) {
		return;
	}

	enum { USE_NONE,
		USE_SPATIAL,
		USE_CANVAS,
		USE_PARTICLES,
		USE_SKY,
		USE_FOG } use = USE_NONE;

	Ref<ShaderMaterial> shader_material = material;
	if (shader_material.is_valid()) {
		Ref<Shader> shader = shader_material->get_shader();
		if (shader.is_null()) {
			return;
		}
		switch (shader->get_mode()) {
			case Shader::MODE_SPATIAL:
				use = USE_SPATIAL;
				break;
			case Shader::MODE_CANVAS_ITEM:
				use = USE_CANVAS;
				break;
			case Shader::MODE_PARTICLES:
				use = USE_PARTICLES;
				break;
			case Shader::MODE_SKY:
				use = USE_SKY;
				break;
			case Shader::MODE_FOG:
				use = USE_FOG;
				break;
			default:
				break;
		}
	} else if (Object::cast_to<BaseMaterial3D>(material.ptr())) {
		use = USE_SPATIAL;
	} else if (material->is_class("CanvasItemMaterial")) {
		use = USE_CANVAS;
	} else if (Object::cast_to<ParticleProcessMaterial>(material.ptr())) {
		use = USE_PARTICLES;
	} else if (material->is_class("PanoramaSkyMaterial") || material->is_class("ProceduralSkyMaterial") || material->is_class("PhysicalSkyMaterial") || material->is_class("AtmosphereSkyMaterial")) {
		use = USE_SKY;
	} else if (material->is_class("FogMaterial")) {
		use = USE_FOG;
	}

	Dictionary props;
	switch (use) {
		case USE_SPATIAL: {
			if (helper_sphere.is_null()) {
				Ref<SphereMesh> sphere;
				sphere.instantiate();
				sphere->set_radial_segments(16);
				sphere->set_rings(8);
				helper_sphere = sphere;
			}
			props["mesh"] = helper_sphere;
			props["material_override"] = material;
			_add_desc("MeshInstance3D", props);
		} break;
		case USE_CANVAS: {
			props["material"] = material;
			_add_desc("ColorRect", props);
		} break;
		case USE_PARTICLES: {
			if (helper_quad.is_null()) {
				Ref<QuadMesh> quad;
				quad.instantiate();
				helper_quad = quad;
			}
			props["process_material"] = material;
			props["draw_pass_1"] = helper_quad;
			props["amount"] = 8;
			_add_desc("GPUParticles3D", props);
		} break;
		case USE_SKY: {
			Ref<Sky> sky;
			sky.instantiate();
			sky->set_material(material);
			Ref<Environment> env;
			env.instantiate();
			env->set_background(Environment::BG_SKY);
			env->set_sky(sky);
			props["environment"] = env;
			_add_desc("WorldEnvironment", props);
		} break;
		case USE_FOG: {
			props["material"] = material;
			props["size"] = Vector3(2, 2, 2);
			_add_desc("FogVolume", props);
		} break;
		default:
			break;
	}
}

void ShaderWarmup::_collect_trace(const String &p_path) {
	Dictionary trace;
	if (PSOTrace::load_file(p_path, trace) != OK) {
		WARN_PRINT(vformat("ShaderWarmup: can't read the trace file '%s'.", p_path));
		return;
	}
	Dictionary shaders = trace["shaders"];
	Array surfaces = trace["surfaces"];
	for (const Variant &entry : surfaces) {
		Array a = entry;
		// Entries that do not fit (unknown shader, bad numbers) are skipped.
		if (a.size() != 3 || !shaders.has(a[0])) {
			continue;
		}
		Dictionary props;
		props["code"] = shaders[a[0]];
		props["format"] = int64_t(a[1]);
		props["primitive"] = int64_t(a[2]);
		_add_desc(SNAME("@trace_surface"), props);
	}
}

RID ShaderWarmup::_make_trace_mesh(uint64_t p_format, int p_primitive) const {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (p_primitive < 0 || p_primitive >= RSE::PRIMITIVE_MAX || !(p_format & (RSE::ARRAY_FORMAT_VERTEX | RSE::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY))) {
		return RID();
	}
	// The replay surface has no index array and always uses the format version of this engine.
	uint64_t format = p_format & ~uint64_t(RSE::ARRAY_FORMAT_INDEX);
	format &= ~(uint64_t(RSE::ARRAY_FLAG_FORMAT_VERSION_MASK) << RSE::ARRAY_FLAG_FORMAT_VERSION_SHIFT);
	format |= RSE::ARRAY_FLAG_FORMAT_CURRENT_VERSION & (uint64_t(RSE::ARRAY_FLAG_FORMAT_VERSION_MASK) << RSE::ARRAY_FLAG_FORMAT_VERSION_SHIFT);

	int count = 3;
	if (p_primitive == RSE::PRIMITIVE_POINTS) {
		count = 1;
	} else if (p_primitive == RSE::PRIMITIVE_LINES || p_primitive == RSE::PRIMITIVE_LINE_STRIP) {
		count = 2;
	}

	uint32_t offsets[RSE::ARRAY_MAX];
	uint32_t vertex_size, normal_size, attribute_size, skin_size;
	rs->mesh_surface_make_offsets_from_format(format, count, 0, offsets, vertex_size, normal_size, attribute_size, skin_size);

	RenderingServerTypes::SurfaceData surface;
	surface.primitive = RSE::PrimitiveType(p_primitive);
	surface.format = format;
	surface.vertex_count = count;
	surface.vertex_data.resize_initialized((vertex_size + normal_size) * count);
	surface.attribute_data.resize_initialized(attribute_size * count);
	surface.skin_data.resize_initialized(skin_size * count);
	surface.aabb = AABB(Vector3(-0.5, -0.5, -0.5), Vector3(1, 1, 1));
	surface.uv_scale = Vector4();

	RID mesh = rs->mesh_create();
	rs->mesh_add_surface(mesh, surface);
	return mesh;
}

void ShaderWarmup::_ensure_viewport() {
	if (viewport) {
		return;
	}
	viewport = memnew(SubViewport);
	viewport->set_size(Size2i(256, 256));
	viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	viewport->set_use_own_world_3d(true);
	viewport->set_name("WarmUpViewport");

	// The pipelines depend on the settings of the viewport they draw into, so the warm-up viewport copies the main one.
	Window *root = get_tree() ? get_tree()->get_root() : nullptr;
	if (root) {
		viewport->set_msaa_3d(root->get_msaa_3d());
		viewport->set_msaa_2d(root->get_msaa_2d());
		viewport->set_screen_space_aa(root->get_screen_space_aa());
		viewport->set_use_taa(root->is_using_taa());
		viewport->set_use_debanding(root->is_using_debanding());
		viewport->set_use_hdr_2d(root->is_using_hdr_2d());
		viewport->set_scaling_3d_mode(root->get_scaling_3d_mode());
		viewport->set_scaling_3d_scale(root->get_scaling_3d_scale());
		viewport->set_use_occlusion_culling(root->is_using_occlusion_culling());
	}
	add_child(viewport, false, INTERNAL_MODE_BACK);

	root_3d = memnew(Node3D);
	viewport->add_child(root_3d);
	root_2d = memnew(Node2D);
	viewport->add_child(root_2d);

	camera = memnew(Camera3D);
	camera->set_position(Vector3(0, 0, 11));
	camera->set_far(100);
	root_3d->add_child(camera);
	camera->make_current();
	world_created = 0;
}

void ShaderWarmup::_free_viewport() {
	_clear_batch();
	if (viewport) {
		viewport->queue_free();
		viewport = nullptr;
		root_3d = nullptr;
		root_2d = nullptr;
		camera = nullptr;
	}
}

void ShaderWarmup::_clear_batch() {
	for (Node *n : batch_nodes) {
		n->queue_free();
	}
	batch_nodes.clear();
	if (!batch_rids.is_empty() && RenderingServer::get_singleton()) {
		for (const RID &rid : batch_rids) {
			RenderingServer::get_singleton()->free_rid(rid);
		}
	}
	batch_rids.clear();
	batch_resources.clear();
}

void ShaderWarmup::_start_batch() {
	_ensure_viewport();

	if (!camera_properties.is_empty()) {
		Array keys = camera_properties.keys();
		for (const Variant &key : keys) {
			camera->set(key, camera_properties[key]);
		}
	}

	// Lights and the environment stay for the whole run, so every batch is drawn under the same conditions.
	for (; world_created < world_descs.size(); world_created++) {
		const NodeDesc &desc = world_descs[world_created];
		Node *node = Object::cast_to<Node>(ClassDB::instantiate(desc.type));
		if (!node) {
			continue;
		}
		Array keys = desc.properties.keys();
		for (const Variant &key : keys) {
			node->set(key, desc.properties[key]);
		}
		Node3D *node_3d = Object::cast_to<Node3D>(node);
		if (node_3d && ClassDB::is_parent_class(desc.type, "Light3D")) {
			if (ClassDB::is_parent_class(desc.type, "DirectionalLight3D")) {
				node_3d->set_transform(Transform3D(Basis::looking_at(Vector3(-0.3, -0.4, -1)), Vector3()));
			} else if (ClassDB::is_parent_class(desc.type, "SpotLight3D")) {
				node->set("spot_range", 60.0);
				Transform3D t;
				t.origin = Vector3(0, 0, 9);
				node_3d->set_transform(t.looking_at(Vector3(), Vector3(0, 1, 0)));
			} else {
				node->set("omni_range", 60.0);
				node_3d->set_position(Vector3(0, 0, 6));
			}
		}
		root_3d->add_child(node);
	}

	uint32_t count = MIN((uint32_t)batch_size, descs.size() - desc_pos);
	int rows = (count + GRID_COLUMNS - 1) / GRID_COLUMNS;
	for (uint32_t i = 0; i < count; i++) {
		const NodeDesc &desc = descs[desc_pos + i];
		if (_node_kind(desc.type) == KIND_TRACE_SURFACE) {
			// A recorded surface: a tiny mesh with the recorded vertex format and a material with the recorded code.
			String code = desc.properties["code"];
			RID mesh = _make_trace_mesh(desc.properties["format"], desc.properties["primitive"]);
			if (!mesh.is_valid() || !code.contains("shader_type spatial")) {
				if (mesh.is_valid()) {
					RenderingServer::get_singleton()->free_rid(mesh);
				}
				continue;
			}
			Ref<Shader> shader;
			shader.instantiate();
			shader->set_code(code);
			Ref<ShaderMaterial> material;
			material.instantiate();
			material->set_shader(shader);
			RenderingServer *rs = RenderingServer::get_singleton();
			RID instance = rs->instance_create2(mesh, root_3d->get_world_3d()->get_scenario());
			real_t column_pos = (i % GRID_COLUMNS - (GRID_COLUMNS - 1) * 0.5) * GRID_CELL_3D;
			real_t row_pos = (((count + GRID_COLUMNS - 1) / GRID_COLUMNS - 1) * 0.5 - i / GRID_COLUMNS) * GRID_CELL_3D;
			rs->instance_set_transform(instance, Transform3D(Basis().scaled(Vector3(1, 1, 1) * 1.2), Vector3(column_pos, row_pos, 0)));
			rs->instance_geometry_set_material_override(instance, material->get_rid());
			batch_rids.push_back(instance);
			batch_rids.push_back(mesh);
			batch_resources.push_back(material);
			batch_resources.push_back(shader);
			continue;
		}
		Node *node = Object::cast_to<Node>(ClassDB::instantiate(desc.type));
		if (!node) {
			continue;
		}
		Array keys = desc.properties.keys();
		for (const Variant &key : keys) {
			node->set(key, desc.properties[key]);
		}

		int column = i % GRID_COLUMNS;
		int row = i / GRID_COLUMNS;
		if (_node_kind(desc.type) == KIND_3D) {
			Node3D *node_3d = Object::cast_to<Node3D>(node);
			Vector3 cell((column - (GRID_COLUMNS - 1) * 0.5) * GRID_CELL_3D, ((rows - 1) * 0.5 - row) * GRID_CELL_3D, 0);
			VisualInstance3D *visual = Object::cast_to<VisualInstance3D>(node);
			bool fit = visual && (desc.type == "MeshInstance3D" || desc.type == "MultiMeshInstance3D");
			AABB aabb;
			real_t largest = 0;
			if (fit) {
				aabb = visual->get_aabb();
				largest = MAX(aabb.size.x, MAX(aabb.size.y, aabb.size.z));
			}
			if (fit && largest > CMP_EPSILON) {
				// Meshes come in every size: scale each one to fit its cell.
				real_t s = 1.5 / largest;
				node_3d->set_scale(Vector3(s, s, s));
				node_3d->set_position(cell - aabb.get_center() * s);
			} else {
				node_3d->set_position(cell);
			}
			if (desc.type == "GPUParticles3D" || desc.type == "CPUParticles3D") {
				node->set("emitting", true);
				node->set("one_shot", false);
				node->set("preprocess", 0.0);
				if (desc.type == "GPUParticles3D") {
					node->set("amount", MIN(int(desc.properties.get("amount", 8)), 16));
				}
			}
			root_3d->add_child(node);
		} else {
			Vector2 cell(column * GRID_CELL_2D, row * GRID_CELL_2D);
			node->set("position", cell + Vector2(GRID_CELL_2D, GRID_CELL_2D) * 0.5);
			if (ClassDB::is_parent_class(desc.type, "Control")) {
				node->set("position", cell);
				node->set("size", Vector2(GRID_CELL_2D, GRID_CELL_2D));
			}
			if (desc.type == "GPUParticles2D" || desc.type == "CPUParticles2D") {
				node->set("emitting", true);
				node->set("one_shot", false);
				node->set("preprocess", 0.0);
			}
			root_2d->add_child(node);
		}
		batch_nodes.push_back(node);
	}
	desc_pos += count;
	settle_left = settle_frames;
	settle_start_msec = OS::get_singleton()->get_ticks_msec();
}

bool ShaderWarmup::_pipelines_pending() const {
	BitField<RSE::RenderingNotReadyReason> reasons = RS::get_singleton()->get_rendering_not_ready_reasons();
	// Instances that skip the shader wait (Hide / Placeholder mode) report their shaders as a separate reason.
	return reasons.has_flag(RSE::RENDERING_NOT_READY_PIPELINE_COMPILATION) || reasons.has_flag(RSE::RENDERING_NOT_READY_SHADER_COMPILATION);
}

float ShaderWarmup::_get_timeout() const {
	if (timeout_seconds > 0.0f) {
		return timeout_seconds;
	}
	return GLOBAL_GET("rendering/shader_compiler/warm_up/timeout_seconds");
}

PackedStringArray ShaderWarmup::_get_warm_up_list() const {
	PackedStringArray all = warm_up_paths;
	all.append_array(PackedStringArray(GLOBAL_GET("rendering/shader_compiler/warm_up/paths")));
	PackedStringArray result;
	HashSet<String> seen;
	for (const String &path : all) {
		if (!path.is_empty() && !seen.has(path)) {
			seen.insert(path);
			result.push_back(path);
		}
	}
	return result;
}

String ShaderWarmup::_compute_stamp() const {
	String s;
	Dictionary version = Engine::get_singleton()->get_version_info();
	s += String(version.get("hash", "")) + "|" + String(version.get("string", "")) + "|";
	RenderingServer *rs = RenderingServer::get_singleton();
	s += rs->get_current_rendering_method() + "|" + rs->get_video_adapter_name() + "|" + rs->get_video_adapter_vendor() + "|" + rs->get_video_adapter_api_version() + "|";
	s += String(GLOBAL_GET("application/config/version")) + "|";
	for (const String &path : _get_warm_up_list()) {
		s += path + ";";
	}
	return String::num_uint64(s.hash64(), 16);
}

bool ShaderWarmup::_uses_pipeline_cache() const {
	// The Compatibility renderer builds its shader programs on first use and keeps nothing on disk that the engine controls,
	// so a finished warm-up says nothing about the next start there.
	String method = RenderingServer::get_singleton()->get_current_rendering_method();
	return method != "gl_compatibility" && method != "dummy";
}

bool ShaderWarmup::_is_cache_stamp_current() const {
	Ref<FileAccess> f = FileAccess::open(STAMP_PATH, FileAccess::READ);
	return f.is_valid() && f->get_as_text().strip_edges() == _compute_stamp();
}

void ShaderWarmup::_write_stamp() const {
	if (!_uses_pipeline_cache()) {
		return;
	}
	Ref<FileAccess> f = FileAccess::open(STAMP_PATH, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(_compute_stamp());
	}
}

bool ShaderWarmup::is_cache_current() const {
	return _uses_pipeline_cache() && _is_cache_stamp_current();
}

void ShaderWarmup::start(bool p_force) {
	ERR_FAIL_COND_MSG(state == STATE_RUNNING, "The warm-up is already running.");
	ERR_FAIL_NULL_MSG(RenderingServer::get_singleton(), "No rendering server.");

	_set_urgent(true);
	items.clear();
	descs.clear();
	world_descs.clear();
	seen_hashes.clear();
	camera_properties.clear();
	current_item = 0;
	items_done = 0;
	desc_pos = 0;
	item_started = false;
	finishing = false;
	timed_out = false;
	skipped = false;

	HashSet<String> seen;
	for (const String &path : _get_warm_up_list()) {
		seen.insert(path);
		Item item;
		item.path = path;
		items.push_back(item);
	}
	for (const String &path : preload_paths) {
		if (path.is_empty() || seen.has(path)) {
			continue;
		}
		seen.insert(path);
		Item item;
		item.path = path;
		item.warm_up = false;
		items.push_back(item);
	}

	bool skip_allowed = skip_when_cached || bool(GLOBAL_GET("rendering/shader_compiler/warm_up/skip_when_cached"));
	run_skip_warm_up = !p_force && skip_allowed && _uses_pipeline_cache() && _is_cache_stamp_current();
	skipped = run_skip_warm_up;

	for (Item &item : items) {
		if (item.path.get_extension() == "psotrace") {
			// A recorded trace is a plain file, read when it is its turn.
			item.is_trace = true;
			item.loaded = true;
			item.requested = true;
			continue;
		}
		if (ResourceLoader::load_threaded_request(item.path, "", true) != OK) {
			item.failed = true;
			WARN_PRINT(vformat("ShaderWarmup: can't load '%s'.", item.path));
		}
		item.requested = true;
	}
	for (const Ref<Resource> &res : extra_resources) {
		Item item;
		item.path = res->get_path().is_empty() ? String("<resource>") : res->get_path();
		item.resource = res;
		item.loaded = true;
		item.requested = true;
		items.push_back(item);
	}
	extra_resources.clear();

	state = STATE_RUNNING;
	set_process_internal(true);
	if (items.is_empty()) {
		_finish();
	}
}

void ShaderWarmup::_set_urgent(bool p_urgent) {
	if (p_urgent == urgent_held) {
		return;
	}
	urgent_held = p_urgent;
	// The player waits for this, so shaders must compile with full priority even in the asynchronous shader modes.
	if (p_urgent) {
		RenderShaderCompile::urgent_requests.increment();
	} else {
		RenderShaderCompile::urgent_requests.decrement();
	}
}

void ShaderWarmup::cancel() {
	_set_urgent(false);
	if (state != STATE_RUNNING) {
		return;
	}
	_clear_batch();
	_free_viewport();
	set_process_internal(false);
	state = STATE_IDLE;
}

float ShaderWarmup::get_progress() const {
	if (state == STATE_FINISHED) {
		return 1.0f;
	}
	if (state != STATE_RUNNING || items.is_empty()) {
		return 0.0f;
	}
	float done = items_done;
	if (item_started && !descs.is_empty()) {
		done += float(desc_pos) / float(descs.size());
	}
	return MIN(done / float(items.size()), 1.0f);
}

void ShaderWarmup::warm_up_resource(const Ref<Resource> &p_resource) {
	ERR_FAIL_COND(p_resource.is_null());
	if (state == STATE_RUNNING) {
		Item item;
		item.path = p_resource->get_path().is_empty() ? String("<resource>") : p_resource->get_path();
		item.resource = p_resource;
		item.loaded = true;
		item.requested = true;
		items.push_back(item);
	} else {
		extra_resources.push_back(p_resource);
	}
}

Ref<Resource> ShaderWarmup::get_loaded(const String &p_path) const {
	for (const Item &item : items) {
		if (item.path == p_path) {
			return item.resource;
		}
	}
	return Ref<Resource>();
}

void ShaderWarmup::release_loaded() {
	for (Item &item : items) {
		item.resource.unref();
	}
}

void ShaderWarmup::_finish() {
	_set_urgent(false);
	_clear_batch();
	_free_viewport();
	set_process_internal(false);
	state = STATE_FINISHED;
	if (!skipped && !timed_out) {
		_write_stamp();
	}
	if (!keep_loaded) {
		release_loaded();
	}
	emit_signal(SNAME("progress_changed"), 1.0f, String());
	emit_signal(SNAME("finished"), skipped);
}

void ShaderWarmup::_step() {
	// Collect what the background threads finished loading.
	for (Item &item : items) {
		if (item.loaded || item.failed) {
			continue;
		}
		ResourceLoader::ThreadLoadStatus load_status = ResourceLoader::load_threaded_get_status(item.path);
		if (load_status == ResourceLoader::THREAD_LOAD_LOADED) {
			item.resource = ResourceLoader::load_threaded_get(item.path);
			item.loaded = item.resource.is_valid();
			item.failed = !item.loaded;
		} else if (load_status == ResourceLoader::THREAD_LOAD_FAILED || load_status == ResourceLoader::THREAD_LOAD_INVALID_RESOURCE) {
			item.failed = true;
			WARN_PRINT(vformat("ShaderWarmup: can't load '%s'.", item.path));
		}
	}

	const uint64_t timeout_msec = uint64_t(_get_timeout() * 1000.0f);

	if (finishing) {
		bool timeout = OS::get_singleton()->get_ticks_msec() - finishing_start_msec > timeout_msec;
		if (!_pipelines_pending() || timeout) {
			timed_out = timed_out || timeout;
			_finish();
		}
		return;
	}

	float before = get_progress();

	if (item_started) {
		if (settle_left > 0) {
			settle_left--;
			return;
		}
		bool timeout = OS::get_singleton()->get_ticks_msec() - settle_start_msec > timeout_msec;
		if (_pipelines_pending() && !timeout) {
			return;
		}
		timed_out = timed_out || timeout;
		_clear_batch();
		if (desc_pos < descs.size()) {
			_start_batch();
			emit_signal(SNAME("progress_changed"), get_progress(), status);
			return;
		}
		item_started = false;
		items_done++;
		current_item++;
	}

	while (current_item < items.size()) {
		Item &item = items[current_item];
		if (!item.loaded && !item.failed) {
			status = item.path;
			break;
		}
		if (item.failed || !item.warm_up || run_skip_warm_up) {
			items_done++;
			current_item++;
			continue;
		}
		status = item.path;
		descs.clear();
		desc_pos = 0;
		if (item.is_trace) {
			_collect_trace(item.path);
		} else {
			_collect_resource(item.resource);
		}
		if (descs.is_empty()) {
			items_done++;
			current_item++;
			continue;
		}
		item_started = true;
		_start_batch();
		break;
	}

	if (!item_started && current_item >= items.size()) {
		finishing = true;
		finishing_start_msec = OS::get_singleton()->get_ticks_msec();
	}

	if (get_progress() != before) {
		emit_signal(SNAME("progress_changed"), get_progress(), status);
	}
}

void ShaderWarmup::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (autostart && !Engine::get_singleton()->is_editor_hint()) {
				start();
			}
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (state == STATE_RUNNING) {
				_step();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			cancel();
		} break;
	}
}

void ShaderWarmup::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_warm_up_paths", "paths"), &ShaderWarmup::set_warm_up_paths);
	ClassDB::bind_method(D_METHOD("get_warm_up_paths"), &ShaderWarmup::get_warm_up_paths);
	ClassDB::bind_method(D_METHOD("set_preload_paths", "paths"), &ShaderWarmup::set_preload_paths);
	ClassDB::bind_method(D_METHOD("get_preload_paths"), &ShaderWarmup::get_preload_paths);
	ClassDB::bind_method(D_METHOD("set_autostart", "enable"), &ShaderWarmup::set_autostart);
	ClassDB::bind_method(D_METHOD("get_autostart"), &ShaderWarmup::get_autostart);
	ClassDB::bind_method(D_METHOD("set_skip_when_cached", "enable"), &ShaderWarmup::set_skip_when_cached);
	ClassDB::bind_method(D_METHOD("get_skip_when_cached"), &ShaderWarmup::get_skip_when_cached);
	ClassDB::bind_method(D_METHOD("set_keep_loaded", "enable"), &ShaderWarmup::set_keep_loaded);
	ClassDB::bind_method(D_METHOD("get_keep_loaded"), &ShaderWarmup::get_keep_loaded);
	ClassDB::bind_method(D_METHOD("set_settle_frames", "frames"), &ShaderWarmup::set_settle_frames);
	ClassDB::bind_method(D_METHOD("get_settle_frames"), &ShaderWarmup::get_settle_frames);
	ClassDB::bind_method(D_METHOD("set_batch_size", "size"), &ShaderWarmup::set_batch_size);
	ClassDB::bind_method(D_METHOD("get_batch_size"), &ShaderWarmup::get_batch_size);
	ClassDB::bind_method(D_METHOD("set_timeout_seconds", "seconds"), &ShaderWarmup::set_timeout_seconds);
	ClassDB::bind_method(D_METHOD("get_timeout_seconds"), &ShaderWarmup::get_timeout_seconds);

	ClassDB::bind_method(D_METHOD("start", "force"), &ShaderWarmup::start, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("cancel"), &ShaderWarmup::cancel);
	ClassDB::bind_method(D_METHOD("is_running"), &ShaderWarmup::is_running);
	ClassDB::bind_method(D_METHOD("is_finished"), &ShaderWarmup::is_finished);
	ClassDB::bind_method(D_METHOD("was_skipped"), &ShaderWarmup::was_skipped);
	ClassDB::bind_method(D_METHOD("get_progress"), &ShaderWarmup::get_progress);
	ClassDB::bind_method(D_METHOD("get_status"), &ShaderWarmup::get_status);
	ClassDB::bind_method(D_METHOD("warm_up_resource", "resource"), &ShaderWarmup::warm_up_resource);
	ClassDB::bind_method(D_METHOD("get_loaded", "path"), &ShaderWarmup::get_loaded);
	ClassDB::bind_method(D_METHOD("release_loaded"), &ShaderWarmup::release_loaded);
	ClassDB::bind_method(D_METHOD("is_cache_current"), &ShaderWarmup::is_cache_current);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "warm_up_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":*.tscn,*.scn,*.tres,*.res,*.material,*.mesh"), "set_warm_up_paths", "get_warm_up_paths");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "preload_paths", PROPERTY_HINT_TYPE_STRING, itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_FILE) + ":"), "set_preload_paths", "get_preload_paths");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autostart"), "set_autostart", "get_autostart");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "skip_when_cached"), "set_skip_when_cached", "get_skip_when_cached");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_loaded"), "set_keep_loaded", "get_keep_loaded");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "settle_frames", PROPERTY_HINT_RANGE, "1,30,1,or_greater"), "set_settle_frames", "get_settle_frames");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "batch_size", PROPERTY_HINT_RANGE, "1,64,1"), "set_batch_size", "get_batch_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "timeout_seconds", PROPERTY_HINT_RANGE, "0,600,1,or_greater,suffix:s"), "set_timeout_seconds", "get_timeout_seconds");

	ADD_SIGNAL(MethodInfo("progress_changed", PropertyInfo(Variant::FLOAT, "progress"), PropertyInfo(Variant::STRING, "status")));
	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::BOOL, "skipped")));
}

ShaderWarmup::ShaderWarmup() {
}

ShaderWarmup::~ShaderWarmup() {
	_set_urgent(false);
}
