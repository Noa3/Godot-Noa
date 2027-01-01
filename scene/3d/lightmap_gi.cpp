/**************************************************************************/
/*  lightmap_gi.cpp                                                       */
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

#include "lightmap_gi.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/delaunay_3d.h"
#include "core/math/geometry_3d.h"
#include "core/math/triangle_mesh.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/object.h"
#include "core/os/os.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/lightmap_bake_estimate.h"
#include "scene/3d/lightmap_probe.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/sky.h"
#include "servers/rendering/rendering_server.h"

#include "modules/modules_enabled.gen.h" // For lightmapper_rd.

#ifdef MODULE_LIGHTMAPPER_RD_ENABLED
#include "servers/display/display_server.h"
#endif

#if defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
#include "core/os/os.h"
#endif

void LightmapGIData::add_user(const NodePath &p_path, const Rect2 &p_uv_scale, int p_slice_index, int32_t p_sub_instance) {
	User user;
	user.path = p_path;
	user.uv_scale = p_uv_scale;
	user.slice_index = p_slice_index;
	user.sub_instance = p_sub_instance;
	users.push_back(user);
}

int LightmapGIData::get_user_count() const {
	return users.size();
}

NodePath LightmapGIData::get_user_path(int p_user) const {
	ERR_FAIL_INDEX_V(p_user, users.size(), NodePath());
	return users[p_user].path;
}

int32_t LightmapGIData::get_user_sub_instance(int p_user) const {
	ERR_FAIL_INDEX_V(p_user, users.size(), -1);
	return users[p_user].sub_instance;
}

Rect2 LightmapGIData::get_user_lightmap_uv_scale(int p_user) const {
	ERR_FAIL_INDEX_V(p_user, users.size(), Rect2());
	return users[p_user].uv_scale;
}

int LightmapGIData::get_user_lightmap_slice_index(int p_user) const {
	ERR_FAIL_INDEX_V(p_user, users.size(), -1);
	return users[p_user].slice_index;
}

void LightmapGIData::clear_users() {
	users.clear();
}

void LightmapGIData::_set_user_data(const Array &p_data) {
	ERR_FAIL_COND((p_data.size() % 4) != 0);
	users.clear();
	for (int i = 0; i < p_data.size(); i += 4) {
		add_user(p_data[i + 0], p_data[i + 1], p_data[i + 2], p_data[i + 3]);
	}
}

Array LightmapGIData::_get_user_data() const {
	Array ret;
	for (int i = 0; i < users.size(); i++) {
		ret.push_back(users[i].path);
		ret.push_back(users[i].uv_scale);
		ret.push_back(users[i].slice_index);
		ret.push_back(users[i].sub_instance);
	}
	return ret;
}

void LightmapGIData::set_lightmap_textures(const TypedArray<TextureLayered> &p_data) {
	storage_light_textures = p_data;
	if (p_data.is_empty()) {
		combined_light_texture = Ref<TextureLayered>();
		_reset_lightmap_textures();
		return;
	}

	if (p_data.size() == 1) {
		combined_light_texture = p_data[0];
	} else {
		Vector<Ref<Image>> images;
		for (int i = 0; i < p_data.size(); i++) {
			Ref<TextureLayered> texture = p_data[i];
			ERR_FAIL_COND_MSG(texture.is_null(), vformat("Invalid TextureLayered at index %d.", i));
			for (int j = 0; j < texture->get_layers(); j++) {
				images.push_back(texture->get_layer_data(j));
			}
		}

		Ref<Texture2DArray> combined_texture;
		combined_texture.instantiate();

		combined_texture->create_from_images(images);
		combined_light_texture = combined_texture;
	}
	_reset_lightmap_textures();
}

TypedArray<TextureLayered> LightmapGIData::get_lightmap_textures() const {
	return storage_light_textures;
}

void LightmapGIData::set_shadowmask_textures(const TypedArray<TextureLayered> &p_data) {
	storage_shadowmask_textures = p_data;

	if (p_data.is_empty()) {
		combined_shadowmask_texture = Ref<TextureLayered>();
		_reset_shadowmask_textures();
		return;
	}

	if (p_data.size() == 1) {
		combined_shadowmask_texture = p_data[0];

	} else {
		Vector<Ref<Image>> images;
		for (int i = 0; i < p_data.size(); i++) {
			Ref<TextureLayered> texture = p_data[i];
			ERR_FAIL_COND_MSG(texture.is_null(), vformat("Invalid TextureLayered at index %d.", i));
			for (int j = 0; j < texture->get_layers(); j++) {
				images.push_back(texture->get_layer_data(j));
			}
		}

		Ref<Texture2DArray> combined_texture;
		combined_texture.instantiate();

		combined_texture->create_from_images(images);
		combined_shadowmask_texture = combined_texture;
	}

	_reset_shadowmask_textures();
}

TypedArray<TextureLayered> LightmapGIData::get_shadowmask_textures() const {
	return storage_shadowmask_textures;
}

void LightmapGIData::clear_shadowmask_textures() {
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, RID());
	storage_shadowmask_textures.clear();
	combined_shadowmask_texture.unref();
}

bool LightmapGIData::has_shadowmask_textures() {
	return !storage_shadowmask_textures.is_empty() && combined_shadowmask_texture.is_valid();
}

RID LightmapGIData::get_rid() const {
	return lightmap;
}

void LightmapGIData::clear() {
	users.clear();
}

void LightmapGIData::_reset_lightmap_textures() {
	RS::get_singleton()->lightmap_set_textures(lightmap, combined_light_texture.is_valid() ? combined_light_texture->get_rid() : RID(), uses_spherical_harmonics);
}

void LightmapGIData::_reset_shadowmask_textures() {
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, combined_shadowmask_texture.is_valid() ? combined_shadowmask_texture->get_rid() : RID());
}

void LightmapGIData::set_uses_spherical_harmonics(bool p_enable) {
	uses_spherical_harmonics = p_enable;
	_reset_lightmap_textures();
}

bool LightmapGIData::is_using_spherical_harmonics() const {
	return uses_spherical_harmonics;
}

void LightmapGIData::_set_uses_packed_directional(bool p_enable) {
	_uses_packed_directional = p_enable;
}

bool LightmapGIData::_is_using_packed_directional() const {
	return _uses_packed_directional;
}

void LightmapGIData::update_shadowmask_mode(ShadowmaskMode p_mode) {
	RS::get_singleton()->lightmap_set_shadowmask_mode(lightmap, (RSE::ShadowmaskMode)p_mode);
}

LightmapGIData::ShadowmaskMode LightmapGIData::get_shadowmask_mode() const {
	return (ShadowmaskMode)RS::get_singleton()->lightmap_get_shadowmask_mode(lightmap);
}

void LightmapGIData::update_specular_intensity(float p_intensity) {
	RS::get_singleton()->lightmap_set_specular_intensity(lightmap, p_intensity);
}

void LightmapGIData::set_capture_data(const AABB &p_bounds, bool p_interior, const PackedVector3Array &p_points, const PackedColorArray &p_point_sh, const PackedInt32Array &p_tetrahedra, const PackedInt32Array &p_bsp_tree, float p_baked_exposure, uint32_t p_lightprobe_hash) {
	if (p_points.size()) {
		int pc = p_points.size();
		ERR_FAIL_COND(pc * 9 != p_point_sh.size());
		ERR_FAIL_COND((p_tetrahedra.size() % 4) != 0);
		ERR_FAIL_COND((p_bsp_tree.size() % 6) != 0);
		RS::get_singleton()->lightmap_set_probe_capture_data(lightmap, p_points, p_point_sh, p_tetrahedra, p_bsp_tree);
		RS::get_singleton()->lightmap_set_probe_bounds(lightmap, p_bounds);
		RS::get_singleton()->lightmap_set_probe_interior(lightmap, p_interior);
	} else {
		RS::get_singleton()->lightmap_set_probe_capture_data(lightmap, PackedVector3Array(), PackedColorArray(), PackedInt32Array(), PackedInt32Array());
		RS::get_singleton()->lightmap_set_probe_bounds(lightmap, AABB());
		RS::get_singleton()->lightmap_set_probe_interior(lightmap, false);
	}
	RS::get_singleton()->lightmap_set_baked_exposure_normalization(lightmap, p_baked_exposure);
	baked_exposure = p_baked_exposure;
	lightprobe_hash = p_lightprobe_hash;
	interior = p_interior;
	bounds = p_bounds;
}

PackedVector3Array LightmapGIData::get_capture_points() const {
	return RS::get_singleton()->lightmap_get_probe_capture_points(lightmap);
}

PackedColorArray LightmapGIData::get_capture_sh() const {
	return RS::get_singleton()->lightmap_get_probe_capture_sh(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_tetrahedra() const {
	return RS::get_singleton()->lightmap_get_probe_capture_tetrahedra(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_bsp_tree() const {
	return RS::get_singleton()->lightmap_get_probe_capture_bsp_tree(lightmap);
}

uint32_t LightmapGIData::get_lightprobe_hash() const {
	return lightprobe_hash;
}

AABB LightmapGIData::get_capture_bounds() const {
	return bounds;
}

bool LightmapGIData::is_interior() const {
	return interior;
}

float LightmapGIData::get_baked_exposure() const {
	return baked_exposure;
}

void LightmapGIData::_set_probe_data(const Dictionary &p_data) {
	ERR_FAIL_COND(!p_data.has("bounds"));
	ERR_FAIL_COND(!p_data.has("points"));
	ERR_FAIL_COND(!p_data.has("tetrahedra"));
	ERR_FAIL_COND(!p_data.has("bsp"));
	ERR_FAIL_COND(!p_data.has("sh"));
	ERR_FAIL_COND(!p_data.has("interior"));
	ERR_FAIL_COND(!p_data.has("baked_exposure"));

	uint32_t phash = 0;
	if (p_data.has("lightprobe_hash")) { // Older versions will not have it.
		phash = p_data["lightprobe_hash"];
	}
	set_capture_data(p_data["bounds"], p_data["interior"], p_data["points"], p_data["sh"], p_data["tetrahedra"], p_data["bsp"], p_data["baked_exposure"], phash);
}

void LightmapGIData::set_bake_inputs(const Dictionary &p_inputs) {
	bake_inputs = p_inputs;
}

Dictionary LightmapGIData::get_bake_inputs() const {
	return bake_inputs;
}

Dictionary LightmapGIData::_get_probe_data() const {
	Dictionary d;
	d["bounds"] = get_capture_bounds();
	d["points"] = get_capture_points();
	d["tetrahedra"] = get_capture_tetrahedra();
	d["bsp"] = get_capture_bsp_tree();
	d["sh"] = get_capture_sh();
	d["interior"] = is_interior();
	d["baked_exposure"] = get_baked_exposure();
	d["lightprobe_hash"] = lightprobe_hash;
	return d;
}

#ifndef DISABLE_DEPRECATED
void LightmapGIData::set_light_texture(const Ref<TextureLayered> &p_light_texture) {
	TypedArray<TextureLayered> arr = { p_light_texture };
	set_lightmap_textures(arr);
}

Ref<TextureLayered> LightmapGIData::get_light_texture() const {
	if (storage_light_textures.is_empty()) {
		return Ref<TextureLayered>();
	}
	return storage_light_textures.get(0);
}

void LightmapGIData::_set_light_textures_data(const Array &p_data) {
	set_lightmap_textures(p_data);
}

Array LightmapGIData::_get_light_textures_data() const {
	return Array(storage_light_textures);
}
#endif

void LightmapGIData::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_set_user_data", "data"), &LightmapGIData::_set_user_data);
	ClassDB::bind_method(D_METHOD("_get_user_data"), &LightmapGIData::_get_user_data);

	ClassDB::bind_method(D_METHOD("set_lightmap_textures", "light_textures"), &LightmapGIData::set_lightmap_textures);
	ClassDB::bind_method(D_METHOD("get_lightmap_textures"), &LightmapGIData::get_lightmap_textures);

	ClassDB::bind_method(D_METHOD("set_shadowmask_textures", "shadowmask_textures"), &LightmapGIData::set_shadowmask_textures);
	ClassDB::bind_method(D_METHOD("get_shadowmask_textures"), &LightmapGIData::get_shadowmask_textures);

	ClassDB::bind_method(D_METHOD("set_uses_spherical_harmonics", "uses_spherical_harmonics"), &LightmapGIData::set_uses_spherical_harmonics);
	ClassDB::bind_method(D_METHOD("is_using_spherical_harmonics"), &LightmapGIData::is_using_spherical_harmonics);

	ClassDB::bind_method(D_METHOD("_set_uses_packed_directional", "_uses_packed_directional"), &LightmapGIData::_set_uses_packed_directional);
	ClassDB::bind_method(D_METHOD("_is_using_packed_directional"), &LightmapGIData::_is_using_packed_directional);

	ClassDB::bind_method(D_METHOD("add_user", "path", "uv_scale", "slice_index", "sub_instance"), &LightmapGIData::add_user);
	ClassDB::bind_method(D_METHOD("get_user_count"), &LightmapGIData::get_user_count);
	ClassDB::bind_method(D_METHOD("get_user_path", "user_idx"), &LightmapGIData::get_user_path);
	ClassDB::bind_method(D_METHOD("clear_users"), &LightmapGIData::clear_users);

	ClassDB::bind_method(D_METHOD("_set_probe_data", "data"), &LightmapGIData::_set_probe_data);
	ClassDB::bind_method(D_METHOD("_get_probe_data"), &LightmapGIData::_get_probe_data);
	ClassDB::bind_method(D_METHOD("_set_bake_inputs", "inputs"), &LightmapGIData::set_bake_inputs);
	ClassDB::bind_method(D_METHOD("_get_bake_inputs"), &LightmapGIData::get_bake_inputs);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "lightmap_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "set_lightmap_textures", "get_lightmap_textures");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "shadowmask_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "set_shadowmask_textures", "get_shadowmask_textures");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uses_spherical_harmonics", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_uses_spherical_harmonics", "is_using_spherical_harmonics");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "user_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_user_data", "_get_user_data");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "probe_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_probe_data", "_get_probe_data");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "bake_inputs", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_bake_inputs", "_get_bake_inputs");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "_uses_packed_directional", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_uses_packed_directional", "_is_using_packed_directional");

#ifndef DISABLE_DEPRECATED
	ClassDB::bind_method(D_METHOD("set_light_texture", "light_texture"), &LightmapGIData::set_light_texture);
	ClassDB::bind_method(D_METHOD("get_light_texture"), &LightmapGIData::get_light_texture);

	ClassDB::bind_method(D_METHOD("_set_light_textures_data", "data"), &LightmapGIData::_set_light_textures_data);
	ClassDB::bind_method(D_METHOD("_get_light_textures_data"), &LightmapGIData::_get_light_textures_data);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "light_texture", PROPERTY_HINT_RESOURCE_TYPE, TextureLayered::get_class_static(), PROPERTY_USAGE_NONE), "set_light_texture", "get_light_texture");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "light_textures", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_INTERNAL), "_set_light_textures_data", "_get_light_textures_data");
#endif

	BIND_ENUM_CONSTANT(SHADOWMASK_MODE_NONE);
	BIND_ENUM_CONSTANT(SHADOWMASK_MODE_REPLACE);
	BIND_ENUM_CONSTANT(SHADOWMASK_MODE_OVERLAY);
}

LightmapGIData::LightmapGIData() {
	lightmap = RS::get_singleton()->lightmap_create();
}

LightmapGIData::~LightmapGIData() {
	ERR_FAIL_NULL(RenderingServer::get_singleton());
	RS::get_singleton()->free_rid(lightmap);
}

///////////////////////////

void LightmapGI::_find_meshes_and_lights(Node *p_at_node, Vector<MeshesFound> &meshes, Vector<LightsFound> &lights, Vector<Vector3> &probes) {
	MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(p_at_node);
	if (mi && mi->get_gi_mode() == GeometryInstance3D::GI_MODE_STATIC && mi->is_visible_in_tree()) {
		Ref<Mesh> mesh = mi->get_mesh();
		if (mesh.is_valid()) {
			bool all_have_uv2_and_normal = true;
			bool surfaces_found = false;
			for (int i = 0; i < mesh->get_surface_count(); i++) {
				if (mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
					continue;
				}
				if (!(mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_TEX_UV2)) {
					all_have_uv2_and_normal = false;
					break;
				}
				if (!(mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_NORMAL)) {
					all_have_uv2_and_normal = false;
					break;
				}
				surfaces_found = true;
			}

			if (surfaces_found && all_have_uv2_and_normal) {
				//READY TO BAKE! size hint could be computed if not found, actually..

				MeshesFound mf;
				mf.xform = get_global_transform().affine_inverse() * mi->get_global_transform();
				mf.node_path = get_path_to(mi);
				mf.subindex = -1;
				mf.mesh = mesh;
				mf.lightmap_scale = mi->get_lightmap_texel_scale();

				Ref<Material> all_override = mi->get_material_override();
				for (int i = 0; i < mesh->get_surface_count(); i++) {
					if (all_override.is_valid()) {
						mf.overrides.push_back(all_override);
					} else {
						mf.overrides.push_back(mi->get_surface_override_material(i));
					}
				}

				meshes.push_back(mf);
			}
		}
	}

	Node3D *s = Object::cast_to<Node3D>(p_at_node);

	if (!mi && s) {
		Array bmeshes = p_at_node->call("get_bake_meshes");
		if (bmeshes.size() && (bmeshes.size() & 1) == 0) {
			Transform3D xf = get_global_transform().affine_inverse() * s->get_global_transform();
			for (int i = 0; i < bmeshes.size(); i += 2) {
				Ref<Mesh> mesh = bmeshes[i];
				if (mesh.is_null()) {
					continue;
				}

				MeshesFound mf;

				Transform3D mesh_xf = bmeshes[i + 1];
				mf.xform = xf * mesh_xf;
				mf.node_path = get_path_to(s);
				mf.subindex = i / 2;
				mf.lightmap_scale = 1.0;
				mf.mesh = mesh;

				meshes.push_back(mf);
			}
		}
	}

	Light3D *light = Object::cast_to<Light3D>(p_at_node);

	if (light && light->get_bake_mode() != Light3D::BAKE_DISABLED) {
		LightsFound lf;
		lf.xform = get_global_transform().affine_inverse() * light->get_global_transform();
		lf.light = light;
		lights.push_back(lf);
	}

	LightmapProbe *probe = Object::cast_to<LightmapProbe>(p_at_node);

	if (probe) {
		Transform3D xf = get_global_transform().affine_inverse() * probe->get_global_transform();
		probes.push_back(xf.origin);
	}

	for (int i = 0; i < p_at_node->get_child_count(); i++) {
		Node *child = p_at_node->get_child(i);
		if (!child->get_owner()) {
			continue; //maybe a helper
		}

		_find_meshes_and_lights(child, meshes, lights, probes);
	}
}

int LightmapGI::_bsp_get_simplex_side(const LocalVector<Vector3> &p_points, const LocalVector<BSPSimplex> &p_simplices, const Plane &p_plane, uint32_t p_simplex) const {
	int over = 0;
	int under = 0;
	const BSPSimplex &s = p_simplices[p_simplex];
	for (int i = 0; i < 4; i++) {
		const Vector3 v = p_points[s.vertices[i]];
		// The tolerance used here comes from experiments on scenes up to
		// 1000x1000x100 meters. If it's any smaller, some simplices will
		// appear to self-intersect due to a lack of precision in Plane.
		if (p_plane.has_point(v, 1.0 / (1 << 13))) {
			// Coplanar.
		} else if (p_plane.is_point_over(v)) {
			over++;
		} else {
			under++;
		}
	}

	ERR_FAIL_COND_V(under == 0 && over == 0, -2); //should never happen, we discarded flat simplices before, but in any case drop it from the bsp tree and throw an error
	if (under == 0) {
		return 1; // all over
	} else if (over == 0) {
		return -1; // all under
	} else {
		return 0; // crossing
	}
}

//#define DEBUG_BSP

int32_t LightmapGI::_compute_bsp_tree(const LocalVector<Vector3> &p_points, const LocalVector<Plane> &p_planes, LocalVector<int32_t> &planes_tested, const LocalVector<BSPSimplex> &p_simplices, const LocalVector<int32_t> &p_simplex_indices, LocalVector<BSPNode> &bsp_nodes) {
	ERR_FAIL_COND_V(p_simplex_indices.size() < 2, -1);

	int32_t node_index = (int32_t)bsp_nodes.size();
	bsp_nodes.push_back(BSPNode());

	//test with all the simplex planes
	Plane best_plane;
	float best_plane_score = -1.0;

	for (const int idx : p_simplex_indices) {
		const BSPSimplex &s = p_simplices[idx];
		for (int j = 0; j < 4; j++) {
			uint32_t plane_index = s.planes[j];
			if (planes_tested[plane_index] == node_index) {
				continue; //tested this plane already
			}

			planes_tested[plane_index] = node_index;

			static const int face_order[4][3] = {
				{ 0, 1, 2 },
				{ 0, 2, 3 },
				{ 0, 1, 3 },
				{ 1, 2, 3 }
			};

			// despite getting rid of plane duplicates, we should still use here the actual plane to avoid numerical error
			// from thinking this same simplex is intersecting rather than on a side
			Vector3 v0 = p_points[s.vertices[face_order[j][0]]];
			Vector3 v1 = p_points[s.vertices[face_order[j][1]]];
			Vector3 v2 = p_points[s.vertices[face_order[j][2]]];

			Plane plane(v0, v1, v2);

			//test with all the simplices
			int over_count = 0;
			int under_count = 0;

			for (const int &index : p_simplex_indices) {
				int side = _bsp_get_simplex_side(p_points, p_simplices, plane, index);
				if (side == -2) {
					continue; //this simplex is invalid, skip for now
				} else if (side < 0) {
					under_count++;
				} else if (side > 0) {
					over_count++;
				}
			}

			if (under_count == 0 && over_count == 0) {
				continue; //most likely precision issue with a flat simplex, do not try this plane
			}

			if (under_count > over_count) { //make sure under is always less than over, so we can compute the same ratio
				SWAP(under_count, over_count);
			}

			float score = 0; //by default, score is 0 (worst)
			if (over_count > 0) {
				// Simplices that are intersected by the plane are moved into both the over
				// and under subtrees which makes the entire tree deeper, so the best plane
				// will have the least intersections while separating the simplices evenly.
				float balance = float(under_count) / over_count;
				float separation = float(over_count + under_count) / p_simplex_indices.size();
				score = balance * separation * separation;
			}

			if (score > best_plane_score) {
				best_plane = plane;
				best_plane_score = score;
			}
		}
	}

	// We often end up with two (or on rare occasions, three) simplices that are
	// either disjoint or share one vertex and don't have a separating plane
	// among their faces. The fallback is to loop through new planes created
	// with one vertex of the first simplex and two vertices of the second until
	// we find a winner.
	if (best_plane_score == 0) {
		const BSPSimplex &simplex0 = p_simplices[p_simplex_indices[0]];
		const BSPSimplex &simplex1 = p_simplices[p_simplex_indices[1]];

		for (uint32_t i = 0; i < 4 && !best_plane_score; i++) {
			Vector3 v0 = p_points[simplex0.vertices[i]];
			for (uint32_t j = 0; j < 3 && !best_plane_score; j++) {
				if (simplex0.vertices[i] == simplex1.vertices[j]) {
					break;
				}
				Vector3 v1 = p_points[simplex1.vertices[j]];
				for (uint32_t k = j + 1; k < 4; k++) {
					if (simplex0.vertices[i] == simplex1.vertices[k]) {
						break;
					}
					Vector3 v2 = p_points[simplex1.vertices[k]];

					Plane plane = Plane(v0, v1, v2);
					if (plane == Plane()) { // When v0, v1, and v2 are collinear, they can't form a plane.
						continue;
					}
					int32_t side0 = _bsp_get_simplex_side(p_points, p_simplices, plane, p_simplex_indices[0]);
					int32_t side1 = _bsp_get_simplex_side(p_points, p_simplices, plane, p_simplex_indices[1]);
					if ((side0 == 1 && side1 == -1) || (side0 == -1 && side1 == 1)) {
						best_plane = plane;
						best_plane_score = 1.0;
						break;
					}
				}
			}
		}
	}

	LocalVector<int32_t> indices_over;
	LocalVector<int32_t> indices_under;

	//split again, but add to list
	for (const uint32_t index : p_simplex_indices) {
		int side = _bsp_get_simplex_side(p_points, p_simplices, best_plane, index);

		if (side == -2) {
			continue; //simplex sits on the plane, does not make sense to use it
		}
		if (side <= 0) {
			indices_under.push_back(index);
		}

		if (side >= 0) {
			indices_over.push_back(index);
		}
	}

#ifdef DEBUG_BSP
	print_line("node " + itos(node_index) + " found plane: " + best_plane + " score:" + rtos(best_plane_score) + " - over " + itos(indices_over.size()) + " under " + itos(indices_under.size()) + " intersecting " + itos(intersecting));
#endif

	if (best_plane_score < 0.0 || indices_over.size() == p_simplex_indices.size() || indices_under.size() == p_simplex_indices.size()) {
		// Failed to separate the tetrahedrons using planes
		// this means Delaunay broke at some point.
		// Luckily, because we are using tetrahedrons, we can resort to
		// less precise but still working ways to generate the separating plane
		// this will most likely look bad when interpolating, but at least it will not crash.
		// and the artifact will most likely also be very small, so too difficult to notice.

		//find the longest axis

		WARN_PRINT("Inconsistency found in triangulation while building BSP, probe interpolation quality may degrade a bit.");

		LocalVector<Vector3> centers;
		AABB bounds_all;
		for (uint32_t i = 0; i < p_simplex_indices.size(); i++) {
			AABB bounds;
			for (uint32_t j = 0; j < 4; j++) {
				Vector3 p = p_points[p_simplices[p_simplex_indices[i]].vertices[j]];
				if (j == 0) {
					bounds.position = p;
				} else {
					bounds.expand_to(p);
				}
			}
			if (i == 0) {
				centers.push_back(bounds.get_center());
			} else {
				bounds_all.merge_with(bounds);
			}
		}
		Vector3::Axis longest_axis = Vector3::Axis(bounds_all.get_longest_axis_index());

		//find the simplex that will go under
		uint32_t min_d_idx = 0xFFFFFFFF;
		float min_d_dist = 1e20;

		for (uint32_t i = 0; i < centers.size(); i++) {
			if (centers[i][longest_axis] < min_d_dist) {
				min_d_idx = i;
				min_d_dist = centers[i][longest_axis];
			}
		}
		//rebuild best_plane and over/under arrays
		best_plane = Plane();
		best_plane.normal[longest_axis] = 1.0;
		best_plane.d = min_d_dist;

		indices_under.clear();
		indices_under.push_back(min_d_idx);

		indices_over.clear();

		for (uint32_t i = 0; i < p_simplex_indices.size(); i++) {
			if (i == min_d_idx) {
				continue;
			}
			indices_over.push_back(p_simplex_indices[i]);
		}
	}

	BSPNode node;
	node.plane = best_plane;

	if (indices_under.is_empty()) {
		//nothing to do here
		node.under = BSPNode::EMPTY_LEAF;
	} else if (indices_under.size() == 1) {
		node.under = -(indices_under[0] + 1);
	} else {
		node.under = _compute_bsp_tree(p_points, p_planes, planes_tested, p_simplices, indices_under, bsp_nodes);
	}

	if (indices_over.is_empty()) {
		//nothing to do here
		node.over = BSPNode::EMPTY_LEAF;
	} else if (indices_over.size() == 1) {
		node.over = -(indices_over[0] + 1);
	} else {
		node.over = _compute_bsp_tree(p_points, p_planes, planes_tested, p_simplices, indices_over, bsp_nodes);
	}

	bsp_nodes[node_index] = node;

	return node_index;
}

void LightmapGI::BakeTimeline::mark(const String &p_name, const char *p_kind) {
	Phase p;
	p.name = p_name;
	p.kind = p_kind;
	p.start_usec = OS::get_singleton()->get_ticks_usec();
	phases.push_back(p);
}

bool LightmapGI::_lightmap_bake_step_function(float p_completion, const String &p_text, void *ud, bool p_refresh) {
	BakeStepUD *bsud = (BakeStepUD *)ud;
	bool ret = false;
	if (bsud->timeline && p_refresh) {
		// A refresh step marks the start of a new phase; steps that only update the percentage do not.
		// The progress value at which a lightmapper starts a phase tells which phase it is (Lightmapper::PHASE_*).
		const char *kind = "other";
		if (Math::is_equal_approx(p_completion, Lightmapper::PHASE_DIRECT)) {
			kind = "direct";
		} else if (Math::is_equal_approx(p_completion, Lightmapper::PHASE_INDIRECT)) {
			kind = "indirect";
		} else if (Math::is_equal_approx(p_completion, Lightmapper::PHASE_PROBES)) {
			kind = "probes";
		} else if (Math::is_equal_approx(p_completion, Lightmapper::PHASE_DENOISE)) {
			kind = "denoise";
		} else if (Math::is_equal_approx(p_completion, Lightmapper::PHASE_RETRIEVE)) {
			kind = "save";
		}
		bsud->timeline->mark(p_text, kind);
	}
	if (bsud->func) {
		ret = bsud->func(bsud->from_percent + p_completion * (bsud->to_percent - bsud->from_percent), bsud->prefix.is_empty() ? p_text : bsud->prefix + p_text, bsud->ud, p_refresh);
	}
	if (bsud->abort && bsud->abort->is_set()) {
		ret = true;
	}
	return ret;
}

void LightmapGI::_plot_triangle_into_octree(GenProbesOctree *p_cell, float p_cell_size, const Vector3 *p_triangle) {
	for (int i = 0; i < 8; i++) {
		Vector3i pos = p_cell->offset;
		uint32_t half_size = p_cell->size / 2;
		if (i & 1) {
			pos.x += half_size;
		}
		if (i & 2) {
			pos.y += half_size;
		}
		if (i & 4) {
			pos.z += half_size;
		}

		AABB subcell;
		subcell.position = Vector3(pos) * p_cell_size;
		subcell.size = Vector3(half_size, half_size, half_size) * p_cell_size;

		if (!Geometry3D::triangle_box_overlap(subcell.get_center(), subcell.size * 0.5, p_triangle)) {
			continue;
		}

		if (p_cell->children[i] == nullptr) {
			GenProbesOctree *child = memnew(GenProbesOctree);
			child->offset = pos;
			child->size = half_size;
			p_cell->children[i] = child;
		}

		if (half_size > 1) {
			//still levels missing
			_plot_triangle_into_octree(p_cell->children[i], p_cell_size, p_triangle);
		}
	}
}

void LightmapGI::_gen_new_positions_from_octree(const GenProbesOctree *p_cell, float p_cell_size, const Vector<Vector3> &probe_positions, LocalVector<Vector3> &new_probe_positions, HashMap<Vector3i, bool> &positions_used, const AABB &p_bounds) {
	for (int i = 0; i < 8; i++) {
		Vector3i pos = p_cell->offset;
		if (i & 1) {
			pos.x += p_cell->size;
		}
		if (i & 2) {
			pos.y += p_cell->size;
		}
		if (i & 4) {
			pos.z += p_cell->size;
		}

		if (p_cell->size == 1 && !positions_used.has(pos)) {
			//new position to insert!
			Vector3 real_pos = p_bounds.position + Vector3(pos) * p_cell_size;
			//see if a user submitted probe is too close
			int ppcount = probe_positions.size();
			const Vector3 *pp = probe_positions.ptr();
			bool exists = false;
			for (int j = 0; j < ppcount; j++) {
				if (pp[j].distance_to(real_pos) < (p_cell_size * 0.5f)) {
					exists = true;
					break;
				}
			}

			if (!exists) {
				new_probe_positions.push_back(real_pos);
			}

			positions_used[pos] = true;
		}

		if (p_cell->children[i] != nullptr) {
			_gen_new_positions_from_octree(p_cell->children[i], p_cell_size, probe_positions, new_probe_positions, positions_used, p_bounds);
		}
	}
}

// Adaptive probe placement.
//
// The classic placement puts probes on the corners of every grid cell that a triangle touches, all at one spacing, so half of
// them sit inside walls or exactly on their surface and flat floors get as many probes as a doorway. This one keeps the grid
// spacing of the chosen subdivision for plain surfaces, splits a cell further (up to `levels` times) only where the space is
// tight (two or more surfaces within half a cell width of the cell center: corners, doorways, narrow passages), and then checks every probe against
// the triangles: probes inside solid geometry are dropped, probes on or very close to a surface are pushed out of it.
struct AdaptiveProbeKeyLess {
	bool operator()(const Vector3i &p_a, const Vector3i &p_b) const {
		if (p_a.x != p_b.x) {
			return p_a.x < p_b.x;
		}
		if (p_a.y != p_b.y) {
			return p_a.y < p_b.y;
		}
		return p_a.z < p_b.z;
	}
};

struct LightmapGI::AdaptiveProbeContext {
	const TriangleMesh *triangles = nullptr;
	AABB bounds;
	float fine_cell_size = 1.0;
	uint32_t coarse_size = 1; // In fine cells.
	HashMap<Vector3i, float> candidates; // Fine grid position -> smallest cell size that asked for it.
	LocalVector<Vector3> dirs; // Ray directions for the tests (the 26 neighbors of a cell, turned a little).
	float corner_min_cell = 1.0; // Room corners are split down to this cell size, doorways further.
	int tight_cells = 0;
	struct Snapped {
		Vector3 pos;
		Vector3 normal;
		float cell_size = 0.0;
	};
	HashMap<Vector3i, Snapped> snapped; // Probes put right in front of a surface, one per spot.

	void add(const Vector3i &p_pos, float p_cell_size) {
		HashMap<Vector3i, float>::Iterator E = candidates.find(p_pos);
		if (E) {
			E->value = MIN(E->value, p_cell_size);
		} else {
			candidates.insert(p_pos, p_cell_size);
		}
	}
};

void LightmapGI::_adaptive_probes_process_cell(AdaptiveProbeContext &p_ctx, const GenProbesOctree *p_cell) {
	const float cell_size = p_cell->size * p_ctx.fine_cell_size;
	for (int i = 0; i < 8; i++) {
		Vector3i pos = p_cell->offset;
		if (i & 1) {
			pos.x += p_cell->size;
		}
		if (i & 2) {
			pos.y += p_cell->size;
		}
		if (i & 4) {
			pos.z += p_cell->size;
		}
		p_ctx.add(pos, cell_size);
	}

	// A probe in front of every surface that cuts through a plain-sized cell, found with six rays from the cell center: the corners of
	// the grid are almost never on a floor or wall, and a floor that has no probe at the height of a person is lit by probes
	// that are a cell away.
	if (p_cell->size == p_ctx.coarse_size) {
		const Vector3 cell_center = p_ctx.bounds.position + (Vector3(p_cell->offset) + Vector3(p_cell->size, p_cell->size, p_cell->size) * 0.5) * p_ctx.fine_cell_size;
		for (int axis = 0; axis < 3; axis++) {
			for (int side = 0; side < 2; side++) {
				Vector3 dir;
				dir[axis] = side == 0 ? -1.0f : 1.0f;
				Vector3 point, flipped_normal;
				int32_t face = -1;
				if (!p_ctx.triangles->intersect_ray(cell_center, dir, point, flipped_normal, nullptr, &face) || face < 0) {
					continue;
				}
				const Vector3 normal = p_ctx.triangles->get_triangles()[face].normal;
				if (normal.dot(dir) > 0.0f || point.distance_to(cell_center) > cell_size * 0.5f * 1.01f) {
					continue; // A back face, or a surface that is not in this cell.
				}
				const Vector3 probe = point + normal * (cell_size * 0.15f);
				const Vector3 rel = (probe - p_ctx.bounds.position) / (p_ctx.fine_cell_size * 0.5f);
				const Vector3i key(int(Math::round(rel.x)), int(Math::round(rel.y)), int(Math::round(rel.z)));
				HashMap<Vector3i, AdaptiveProbeContext::Snapped>::Iterator E = p_ctx.snapped.find(key);
				if (E) {
					E->value.cell_size = MIN(E->value.cell_size, cell_size);
				} else {
					p_ctx.snapped.insert(key, { probe, normal, cell_size });
				}
			}
		}
	}

	if (p_cell->size <= 1) {
		return;
	}

	// Tight space, looked at from the cell center and the centers of its eight octants (a door can sit on the border between two
	// cells, so the center alone would miss it). From each sample point the faces around it are found with rays in all 26
	// directions; a sample point inside a solid (the inside of a floor slab) is skipped. There are two kinds of tight:
	// - narrow: two faces that look at each other are closer together than the cell is wide (the two sides of a doorway, a
	//   narrow passage). The cell is split down to the finest level.
	// - corner: two faces at a right angle are both closer than half a cell (a room corner, a wall meeting the floor). The cell
	//   is split only down to the spacing of the chosen subdivision, because an edge of a room does not need finer probes.
	// A flat wall or floor alone, or far away surfaces, do not split the cell.
	const Vector3 origin = p_ctx.bounds.position + Vector3(p_cell->offset) * p_ctx.fine_cell_size;
	bool narrow = false;
	bool corner = false;
	for (int sample = 0; sample < 9 && !narrow; sample++) {
		Vector3 center = origin + Vector3(cell_size, cell_size, cell_size) * 0.5f;
		if (sample > 0) {
			center = origin + Vector3((sample - 1) & 1 ? 0.75f : 0.25f, (sample - 1) & 2 ? 0.75f : 0.25f, (sample - 1) & 4 ? 0.75f : 0.25f) * cell_size;
		}
		Vector3 hit_points[26];
		Vector3 hit_normals[26];
		int hits = 0;
		int backfaces = 0;
		for (const Vector3 &dir : p_ctx.dirs) {
			Vector3 point, flipped_normal;
			int32_t face = -1;
			if (!p_ctx.triangles->intersect_ray(center, dir, point, flipped_normal, nullptr, &face) || face < 0) {
				continue;
			}
			const Vector3 normal = p_ctx.triangles->get_triangles()[face].normal;
			if (normal.dot(dir) > 0.0f) {
				backfaces++;
			} else if (point.distance_to(center) < cell_size) {
				hit_points[hits] = point;
				hit_normals[hits] = normal;
				hits++;
			}
		}
		if (backfaces * 2 >= int(p_ctx.dirs.size())) {
			continue;
		}
		for (int i = 0; i < hits && !narrow; i++) {
			for (int j = i + 1; j < hits; j++) {
				const float facing = hit_normals[i].dot(hit_normals[j]);
				if (facing < -0.7f && hit_points[i].distance_to(hit_points[j]) < cell_size) {
					narrow = true;
					break;
				}
				if (Math::abs(facing) < 0.5f && hit_points[i].distance_to(center) < cell_size * 0.5f && hit_points[j].distance_to(center) < cell_size * 0.5f) {
					corner = true;
				}
			}
		}
	}
	if (!narrow && !(corner && cell_size * 0.5f >= p_ctx.corner_min_cell * 0.999f)) {
		return;
	}
	p_ctx.tight_cells++;
	for (int i = 0; i < 8; i++) {
		if (p_cell->children[i]) {
			_adaptive_probes_process_cell(p_ctx, p_cell->children[i]);
		}
	}
}

void LightmapGI::_adaptive_probes_add_cell(AdaptiveProbeContext &p_ctx, const GenProbesOctree *p_cell, uint32_t p_coarse_size) {
	if (p_cell->size <= p_coarse_size) {
		_adaptive_probes_process_cell(p_ctx, p_cell);
		return;
	}
	for (int i = 0; i < 8; i++) {
		if (p_cell->children[i]) {
			_adaptive_probes_add_cell(p_ctx, p_cell->children[i], p_coarse_size);
		}
	}
}

void LightmapGI::_adaptive_probes_generate(const Vector<Lightmapper::MeshData> &p_meshes, const AABB &p_bounds, float p_coarse_cell_size, int p_subdiv, int p_levels, const Vector<Vector3> &p_user_probes, int p_max_probes, int p_plain_cells, LocalVector<Vector3> &r_positions) {
	// Plain surfaces get a probe spacing of `plain_cells` (1 or 2) cells of the chosen subdivision; corners are split once
	// below that, doorways and narrow places `levels` halvings below it. levels = 0 is the classic spacing without splits.
	// The octree covers subdiv << (levels - plain_shift) cells per axis; keep it at 128 or less so it stays small.
	const int plain_shift = p_plain_cells >= 2 ? 1 : 0;
	int levels = p_levels;
	while (levels > 0 && (p_subdiv << (levels - MIN(plain_shift, levels))) > 128) {
		levels--;
	}
	const int fine_shift = levels - MIN(plain_shift, levels);
	const uint32_t fine_count = uint32_t(p_subdiv) << fine_shift;
	const float fine_cell_size = p_coarse_cell_size / float(1 << fine_shift);
	const float plain_cell_size = p_coarse_cell_size * float(1 << MIN(plain_shift, levels));

	Vector<Vector3> faces;
	for (int i = 0; i < p_meshes.size(); i++) {
		faces.append_array(p_meshes[i].points);
	}
	Ref<TriangleMesh> triangles;
	triangles.instantiate();
	triangles->create(faces);

	GenProbesOctree octree;
	octree.size = fine_count;
	for (int i = 0; i + 2 < faces.size(); i += 3) {
		const Vector3 points[3] = { faces[i + 0] - p_bounds.position, faces[i + 1] - p_bounds.position, faces[i + 2] - p_bounds.position };
		_plot_triangle_into_octree(&octree, fine_cell_size, points);
	}

	AdaptiveProbeContext ctx;
	ctx.triangles = triangles.ptr();
	ctx.bounds = p_bounds;
	ctx.fine_cell_size = fine_cell_size;
	ctx.coarse_size = 1u << levels;
	// Room corners are sampled at the classic spacing when the plain spacing is coarser than that, and not split otherwise.
	ctx.corner_min_cell = plain_shift > 0 ? plain_cell_size * 0.5f : plain_cell_size;
	// Directions for the inside test and the tight test: the 26 neighbors of a cell.
	const Basis ray_basis(Vector3(1, 2, 3).normalized(), 0.35f);
	LocalVector<Vector3> &dirs = ctx.dirs;
	for (int x = -1; x <= 1; x++) {
		for (int y = -1; y <= 1; y++) {
			for (int z = -1; z <= 1; z++) {
				if (x != 0 || y != 0 || z != 0) {
					// Turned by a fixed angle so that no ray runs exactly along a face or through the shared edge of the two
					// triangles of a quad, which is where box geometry and a grid on round numbers meet.
					dirs.push_back(ray_basis.xform(Vector3(x, y, z).normalized()));
				}
			}
		}
	}

	if (triangles->is_valid()) {
		for (int i = 0; i < 8; i++) {
			if (octree.children[i]) {
				_adaptive_probes_add_cell(ctx, octree.children[i], ctx.coarse_size);
			}
		}
	}

	// Open space: the plain spacing as a lattice over the whole bounds, so that the big rooms between the walls are not filled
	// by tetrahedra that only touch walls. Lattice points inside geometry are dropped by the checks below.
	if (triangles->is_valid()) {
		const uint32_t step = ctx.coarse_size;
		const int nx = int(Math::ceil(p_bounds.size.x / fine_cell_size / step));
		const int ny = int(Math::ceil(p_bounds.size.y / fine_cell_size / step));
		const int nz = int(Math::ceil(p_bounds.size.z / fine_cell_size / step));
		if (int64_t(nx + 1) * (ny + 1) * (nz + 1) <= 20000) {
			for (int x = 0; x <= nx; x++) {
				for (int y = 0; y <= ny; y++) {
					for (int z = 0; z <= nz; z++) {
						ctx.add(Vector3i(x, y, z) * int32_t(step), fine_cell_size * step);
					}
				}
			}
		}
	}

	// Walk the candidates in a fixed order so that two bakes of the same scene give the same probes: the grid points first
	// (sorted by their grid position), then the probes in front of surfaces (sorted by theirs).
	struct Candidate {
		Vector3 pos;
		float cell_size;
		bool snapped;
		Vector3 normal;
	};
	LocalVector<Candidate> candidates_list;
	{
		LocalVector<Vector3i> keys;
		for (const KeyValue<Vector3i, float> &E : ctx.candidates) {
			keys.push_back(E.key);
		}
		keys.sort_custom<AdaptiveProbeKeyLess>();
		for (const Vector3i &key : keys) {
			candidates_list.push_back({ p_bounds.position + Vector3(key) * fine_cell_size, ctx.candidates[key], false, Vector3() });
		}
		LocalVector<Vector3i> snapped_keys;
		for (const KeyValue<Vector3i, AdaptiveProbeContext::Snapped> &E : ctx.snapped) {
			snapped_keys.push_back(E.key);
		}
		snapped_keys.sort_custom<AdaptiveProbeKeyLess>();
		for (const Vector3i &key : snapped_keys) {
			candidates_list.push_back({ ctx.snapped[key].pos, ctx.snapped[key].cell_size, true, ctx.snapped[key].normal });
		}
	}

	int dropped_inside = 0;
	int pushed = 0;
	int near_user = 0;
	const uint32_t first_placed = r_positions.size();
	LocalVector<float> kept_sizes;
	for (const Candidate &candidate : candidates_list) {
		const float cell_size = candidate.cell_size;
		Vector3 pos = candidate.pos;

		if (candidate.snapped) {
			// A probe in front of a surface is not needed where a kept probe is already that close.
			bool covered = false;
			const float limit = cell_size * 0.2f;
			for (uint32_t j = 0; j < r_positions.size(); j++) {
				// Only a probe on the same side of the surface covers it (the lattice point under a floor does not).
				if (r_positions[j].distance_squared_to(pos) < limit * limit && (r_positions[j] - (pos - candidate.normal * (cell_size * 0.15f))).dot(candidate.normal) > 0.0f) {
					covered = true;
					break;
				}
			}
			if (covered) {
				continue;
			}
		}

		bool near_user_probe = false;
		for (int j = 0; j < p_user_probes.size(); j++) {
			if (p_user_probes[j].distance_to(pos) < cell_size * 0.5f) {
				near_user_probe = true;
				break;
			}
		}
		if (near_user_probe) {
			near_user++;
			continue;
		}

		if (triangles->is_valid()) {
			const float eps = cell_size * 0.01f;
			const float margin = cell_size * 0.1f;
			bool dropped = false;
			bool was_pushed = false;
			// Two rounds: a probe that was pushed out of a surface is looked at again, because the push can end next to another one.
			for (int round = 0; round < 2; round++) {
				int backfaces = 0;
				float nearest = Math::INF;
				float nearest_along = Math::INF;
				Vector3 nearest_normal;
				for (const Vector3 &dir : dirs) {
					Vector3 point, flipped_normal;
					int32_t face = -1;
					// intersect_ray() turns the normal towards the ray, so the side of the face comes from the stored triangle.
					if (!triangles->intersect_ray(pos - dir * eps, dir, point, flipped_normal, nullptr, &face) || face < 0) {
						continue;
					}
					const Vector3 normal = triangles->get_triangles()[face].normal;
					if (normal.dot(dir) > 0.0f) {
						backfaces++;
					} else {
						const float d = (pos - point).dot(normal); // Distance to the plane of the face, not along the ray.
						if ((point - pos).dot(dir) < nearest_along) {
							nearest_along = (point - pos).dot(dir);
							nearest = d;
							nearest_normal = normal;
						}
					}
				}
				// 30 % of the directions or more end at a back face first: inside a solid, or behind a one-sided wall. Touching
				// and overlapping boxes show the front face of the other box in some directions, so the limit is low; a closed
				// mesh seen from outside shows no back face at all, and the inside of one shows them in all directions.
				if (backfaces * 10 >= int(dirs.size()) * 3) {
					dropped = true;
					break;
				}
				if (nearest >= margin) {
					break;
				}
				if (round == 1) {
					dropped = true; // Still on a surface after being pushed: squeezed between two of them.
					break;
				}
				pos += nearest_normal * (margin - MAX(nearest, 0.0f));
				was_pushed = true;
			}
			if (dropped) {
				dropped_inside++;
				continue;
			}
			if (was_pushed) {
				pushed++;
			}
		}
		r_positions.push_back(pos);
		kept_sizes.push_back(cell_size);
	}

	int cut = 0;
	const uint32_t placed = r_positions.size() - first_placed;
	if (p_max_probes > 0 && int(placed) > p_max_probes) {
		// Safety limit: keep the coarsest probes (they cover the level) and drop the finest ones first.
		struct Order {
			float size;
			uint32_t index;
			bool operator<(const Order &p_other) const { return size != p_other.size ? size > p_other.size : index < p_other.index; }
		};
		LocalVector<Order> order;
		for (uint32_t i = 0; i < placed; i++) {
			order.push_back({ kept_sizes[i], i });
		}
		order.sort();
		LocalVector<bool> keep;
		keep.resize(placed);
		for (uint32_t i = 0; i < placed; i++) {
			keep[i] = false;
		}
		for (int i = 0; i < p_max_probes; i++) {
			keep[order[i].index] = true;
		}
		LocalVector<Vector3> kept;
		for (uint32_t i = 0; i < first_placed; i++) {
			kept.push_back(r_positions[i]); // Placed before this function, the bounds corners.
		}
		for (uint32_t i = 0; i < placed; i++) {
			if (keep[i]) {
				kept.push_back(r_positions[first_placed + i]);
			}
		}
		cut = int(placed) - p_max_probes;
		r_positions = kept;
		WARN_PRINT(vformat("LightmapGI: adaptive probe placement reached the limit of %d probes (project setting rendering/lightmapping/lightmap_gi/adaptive_probe_max_count); %d of the finest probes were left out. Use a lower generate_probes_subdiv or fewer adaptive_probe_levels, or raise the limit.", p_max_probes, cut));
	}

	print_verbose(vformat("LightmapGI: adaptive probes: %d candidates (%d cells split further), %d inside geometry dropped, %d pushed off surfaces, %d near user probes skipped, %d kept.", (int)candidates_list.size(), ctx.tight_cells, dropped_inside, pushed, near_user, (int)r_positions.size()));
}

static uint32_t _hash_xform(const Transform3D &p_xf, uint32_t p_seed) {
	uint32_t h = p_seed;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			h = hash_murmur3_one_real(p_xf.basis[i][j], h);
		}
	}
	h = hash_murmur3_one_real(p_xf.origin.x, h);
	h = hash_murmur3_one_real(p_xf.origin.y, h);
	h = hash_murmur3_one_real(p_xf.origin.z, h);
	return h;
}

uint32_t LightmapGI::_hash_mesh_found(const MeshesFound &p_mesh) const {
	uint32_t h = HASH_MURMUR3_SEED;
	h = hash_murmur3_one_32(uint32_t(p_mesh.subindex), h);
	h = hash_murmur3_one_64(p_mesh.mesh.is_valid() ? p_mesh.mesh->get_rid().get_id() : 0, h);
	h = hash_murmur3_one_float(p_mesh.lightmap_scale, h);
	for (const Ref<Material> &m : p_mesh.overrides) {
		h = hash_murmur3_one_64(m.is_valid() ? m->get_rid().get_id() : 0, h);
	}
	return _hash_xform(p_mesh.xform, h);
}

uint32_t LightmapGI::_hash_light_found(const LightsFound &p_light) const {
	uint32_t h = _hash_xform(p_light.xform, HASH_MURMUR3_SEED);
	h = hash_murmur3_one_float(p_light.light->get_param(Light3D::PARAM_ENERGY), h);
	h = hash_murmur3_one_float(p_light.light->get_param(Light3D::PARAM_INDIRECT_ENERGY), h);
	h = hash_murmur3_one_float(p_light.light->get_param(Light3D::PARAM_RANGE), h);
	h = hash_murmur3_one_32(uint32_t(p_light.light->get_bake_mode()), h);
	const Color c = p_light.light->get_color();
	h = hash_murmur3_one_float(c.r, h);
	h = hash_murmur3_one_float(c.g, h);
	h = hash_murmur3_one_float(c.b, h);
	return h;
}

uint32_t LightmapGI::_hash_bake_settings() const {
	uint32_t h = HASH_MURMUR3_SEED;
	h = hash_murmur3_one_32(uint32_t(bake_quality), h);
	h = hash_murmur3_one_32(uint32_t(bounces), h);
	h = hash_murmur3_one_float(bounce_indirect_energy, h);
	h = hash_murmur3_one_float(bias, h);
	h = hash_murmur3_one_float(texel_scale, h);
	h = hash_murmur3_one_32(uint32_t(max_texture_size), h);
	h = hash_murmur3_one_32(uint32_t(directional), h);
	h = hash_murmur3_one_32(uint32_t(use_texture_for_bounces), h);
	h = hash_murmur3_one_32(uint32_t(supersampling_enabled), h);
	h = hash_murmur3_one_float(supersampling_factor, h);
	h = hash_murmur3_one_32(uint32_t(use_denoiser), h);
	h = hash_murmur3_one_float(denoiser_strength, h);
	h = hash_murmur3_one_32(uint32_t(denoiser_range), h);
	h = hash_murmur3_one_32(uint32_t(gen_probes), h);
	if (gen_probes != GENERATE_PROBES_DISABLED && GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_placement")) {
		h = hash_murmur3_one_32(uint32_t(int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_levels")) + 1), h);
		h = hash_murmur3_one_32(uint32_t(int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_plain_spacing"))), h);
		h = hash_murmur3_one_32(uint32_t(int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_max_count"))), h);
	}
	h = hash_murmur3_one_32(uint32_t(interior), h);
	h = hash_murmur3_one_32(uint32_t(shadowmask_mode), h);
	h = hash_murmur3_one_32(uint32_t(environment_mode), h);
	h = hash_murmur3_one_float(environment_custom_energy, h);
	h = hash_murmur3_one_float(environment_custom_color.r, h);
	h = hash_murmur3_one_float(environment_custom_color.g, h);
	h = hash_murmur3_one_float(environment_custom_color.b, h);
	h = hash_murmur3_one_64(environment_custom_sky.is_valid() ? environment_custom_sky->get_rid().get_id() : 0, h);
	h = hash_murmur3_one_64(camera_attributes.is_valid() ? camera_attributes->get_rid().get_id() : 0, h);
	return h;
}

Dictionary LightmapGI::_collect_bake_inputs(const Vector<MeshesFound> &p_meshes, const Vector<LightsFound> &p_lights, const Vector<Vector3> &p_probes) const {
	Dictionary meshes;
	for (const MeshesFound &mf : p_meshes) {
		meshes[String(mf.node_path) + "#" + itos(mf.subindex)] = _hash_mesh_found(mf);
	}
	Dictionary lights;
	for (const LightsFound &lf : p_lights) {
		lights[String(get_path_to(lf.light))] = _hash_light_found(lf);
	}
	uint32_t probes_hash = HASH_MURMUR3_SEED;
	for (const Vector3 &v : p_probes) {
		probes_hash = hash_murmur3_one_real(v.x, probes_hash);
		probes_hash = hash_murmur3_one_real(v.y, probes_hash);
		probes_hash = hash_murmur3_one_real(v.z, probes_hash);
	}
	Dictionary d;
	d["settings"] = _hash_bake_settings();
	d["meshes"] = meshes;
	d["lights"] = lights;
	d["probes"] = probes_hash;
	return d;
}

uint32_t LightmapGI::_hash_bake_inputs(const Vector<MeshesFound> &p_meshes, const Vector<LightsFound> &p_lights, const Vector<Vector3> &p_probes) const {
	// The settings are left out: they are copied when the bake starts and cannot disagree with the result.
	Dictionary d = _collect_bake_inputs(p_meshes, p_lights, p_probes);
	d.erase("settings");
	return d.hash();
}

Dictionary LightmapGI::get_bake_changes(Node *p_from_node) const {
	Dictionary r;
	r["baked"] = false;
	r["known"] = false;
	if (light_data.is_null() || light_data->get_user_count() == 0) {
		return r;
	}
	r["baked"] = true;
	const Dictionary old_inputs = light_data->get_bake_inputs();
	if (old_inputs.is_empty()) {
		return r; // Baked by an older version: what changed can't be told.
	}
	r["known"] = true;

	Vector<MeshesFound> meshes;
	Vector<LightsFound> lights;
	Vector<Vector3> probes;
	const_cast<LightmapGI *>(this)->_find_meshes_and_lights(p_from_node ? p_from_node : get_parent(), meshes, lights, probes);
	const Dictionary now = _collect_bake_inputs(meshes, lights, probes);

	auto compare = [&](const char *p_key, const char *p_prefix) {
		const Dictionary a = old_inputs.get(p_key, Dictionary());
		const Dictionary b = now[p_key];
		int changed = 0, added = 0, removed = 0;
		for (const Variant &k : b.keys()) {
			if (!a.has(k)) {
				added++;
			} else if (a[k] != b[k]) {
				changed++;
			}
		}
		for (const Variant &k : a.keys()) {
			if (!b.has(k)) {
				removed++;
			}
		}
		r[String(p_prefix) + "_changed"] = changed;
		r[String(p_prefix) + "_added"] = added;
		r[String(p_prefix) + "_removed"] = removed;
		return changed + added + removed;
	};
	int total = compare("meshes", "meshes");
	total += compare("lights", "lights");
	const bool settings_changed = old_inputs.get("settings", 0) != now["settings"];
	const bool probes_changed = old_inputs.get("probes", 0) != now["probes"];
	r["settings"] = settings_changed;
	r["probes"] = probes_changed;
	r["up_to_date"] = total == 0 && !settings_changed && !probes_changed;
	return r;
}

Dictionary LightmapGI::get_touching_meshes(Node *p_from_node) const {
	// Light can show a thin line where two surfaces meet exactly (wall on floor): the texels next to the seam
	// are half inside the other body. Pushing the bodies into each other by a few centimeters avoids it. Only long
	// contact areas are counted, so small props standing on a floor do not add noise. Boxes are compared by their
	// bounds, which is exact for walls, floors and slabs and approximate for rotated meshes.
	constexpr real_t TOUCH_TOLERANCE = 0.01;
	constexpr real_t MIN_CONTACT_LENGTH = 0.5; // The long side of the shared area (a wall is long and thin).
	constexpr real_t MIN_CONTACT_WIDTH = 0.05;
	constexpr int MAX_MESHES = 3000;

	Dictionary r;
	r["pairs"] = 0;
	Vector<MeshesFound> meshes;
	Vector<LightsFound> lights;
	Vector<Vector3> probes;
	const_cast<LightmapGI *>(this)->_find_meshes_and_lights(p_from_node ? p_from_node : get_parent(), meshes, lights, probes);
	if (meshes.size() < 2 || meshes.size() > MAX_MESHES) {
		return r;
	}
	LocalVector<AABB> bounds;
	for (const MeshesFound &mf : meshes) {
		bounds.push_back(mf.xform.xform(mf.mesh->get_aabb()));
	}
	int pairs = 0;
	for (uint32_t i = 0; i < bounds.size(); i++) {
		for (uint32_t j = i + 1; j < bounds.size(); j++) {
			const AABB &a = bounds[i];
			const AABB &b = bounds[j];
			for (int axis = 0; axis < 3; axis++) {
				const real_t a_min = a.position[axis], a_max = a.position[axis] + a.size[axis];
				const real_t b_min = b.position[axis], b_max = b.position[axis] + b.size[axis];
				if (Math::abs(a_max - b_min) > TOUCH_TOLERANCE && Math::abs(b_max - a_min) > TOUCH_TOLERANCE) {
					continue;
				}
				// Touching along this axis: how big is the shared area on the other two?
				const int u = (axis + 1) % 3, v = (axis + 2) % 3;
				const real_t du = MIN(a.position[u] + a.size[u], b.position[u] + b.size[u]) - MAX(a.position[u], b.position[u]);
				const real_t dv = MIN(a.position[v] + a.size[v], b.position[v] + b.size[v]) - MAX(a.position[v], b.position[v]);
				if (MAX(du, dv) >= MIN_CONTACT_LENGTH && MIN(du, dv) >= MIN_CONTACT_WIDTH) {
					if (pairs == 0) {
						r["first_a"] = String(meshes[i].node_path.get_name(meshes[i].node_path.get_name_count() - 1));
						r["first_b"] = String(meshes[j].node_path.get_name(meshes[j].node_path.get_name_count() - 1));
					}
					pairs++;
					break;
				}
			}
		}
	}
	r["pairs"] = pairs;
	return r;
}

LightmapGI::BakeError LightmapGI::_save_and_reimport_atlas_textures(const Ref<Lightmapper> p_lightmapper, const String &p_base_name, TypedArray<TextureLayered> &r_textures, bool p_is_shadowmask, bool p_supersampling, float p_supersampling_factor) const {
	Vector<Ref<Image>> images;
	images.resize(p_is_shadowmask ? p_lightmapper->get_shadowmask_texture_count() : p_lightmapper->get_bake_texture_count());

	for (int i = 0; i < images.size(); i++) {
		images.set(i, p_is_shadowmask ? p_lightmapper->get_shadowmask_texture(i) : p_lightmapper->get_bake_texture(i));
	}

	const int slice_count = images.size();
	const int slice_width = images[0]->get_width();
	const int slice_height = images[0]->get_height();
	const int slice_pixels = slice_width * slice_height;

	const int slices_per_texture = Image::MAX_PIXELS / slice_pixels;
	const int texture_count = Math::ceil(slice_count / (float)slices_per_texture);
	const int last_count = slice_count % slices_per_texture;

	r_textures.resize(texture_count);

	for (int i = 0; i < texture_count; i++) {
		const int texture_slice_count = (i == texture_count - 1 && last_count != 0) ? last_count : slices_per_texture;

		Ref<Image> texture_image = Image::create_empty(slice_width, slice_height * texture_slice_count, false, images[0]->get_format());

		for (int j = 0; j < texture_slice_count; j++) {
			texture_image->blit_rect(images[i * slices_per_texture + j], Rect2i(0, 0, slice_width, slice_height), Point2i(0, slice_height * j));
		}

		const String atlas_path = (texture_count > 1 ? p_base_name + "_" + itos(i) : p_base_name) + (p_is_shadowmask ? ".png" : ".exr");
		const String config_path = atlas_path + ".import";

		Ref<ConfigFile> config;
		config.instantiate();

		// Load an import configuration if present.
		if (FileAccess::exists(config_path)) {
			config->load(config_path);
		}

		config->set_value("remap", "importer", "2d_array_texture");
		config->set_value("remap", "type", "CompressedTexture2DArray");
		if (!config->has_section_key("params", "compress/mode")) {
			// Do not override an existing compression mode.
			config->set_value("params", "compress/mode", 2);
		}
		config->set_value("params", "compress/channel_pack", 1);
		config->set_value("params", "mipmaps/generate", false);
		config->set_value("params", "slices/horizontal", 1);
		config->set_value("params", "slices/vertical", texture_slice_count);

		config->save(config_path);

		if (p_supersampling) {
			texture_image->resize(texture_image->get_width() / p_supersampling_factor, texture_image->get_height() / p_supersampling_factor, Image::INTERPOLATE_TRILINEAR);
		}

		// Save the file.
		Error save_err;
		if (p_is_shadowmask) {
			save_err = texture_image->save_png(atlas_path);
		} else {
			save_err = texture_image->save_exr(atlas_path, false);
		}

		ERR_FAIL_COND_V(save_err, LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);

		// Reimport the file.
		ResourceLoader::import(atlas_path);
		Ref<TextureLayered> t = ResourceLoader::load(atlas_path); // If already loaded, it will be updated on refocus?
		ERR_FAIL_COND_V(t.is_null(), LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);

		// Store the atlas in the array.
		r_textures[i] = t;
	}

	return LightmapGI::BAKE_ERROR_OK;
}

void LightmapGI::_build_area_light_texture_atlas(const Vector<LightmapGI::LightsFound> &lights_found, HashMap<Ref<Texture2D>, AreaLightAtlasTexture> &r_textures, Size2i &r_atlas_size, int &r_mipmaps) const {
	if (RenderingServer::get_singleton()->get_current_rendering_method() != "gl_compatibility") { // area light textures unsupported in compat
		r_mipmaps = 8;
		r_atlas_size = Size2i(pow(2, r_mipmaps), pow(2, r_mipmaps));

		for (int i = 0; i < lights_found.size(); i++) {
			Light3D *light = lights_found[i].light;
			if (Object::cast_to<AreaLight3D>(light)) {
				AreaLight3D *l = Object::cast_to<AreaLight3D>(light);
				if (l->get_area_texture().is_valid() && !r_textures.has(l->get_area_texture())) {
					r_textures[l->get_area_texture()] = AreaLightAtlasTexture();
				}
			}
		}
	}

	if (r_textures.size() == 0) {
		r_mipmaps = 1;
		r_atlas_size = Size2i(1, 1);
		return;
	}

	struct SortItem {
		Ref<Texture2D> texture;
		Size2i pixel_size;
		Size2i size;
		Point2i pos;

		bool operator<(const SortItem &p_item) const {
			//sort larger to smaller
			if (size.height == p_item.size.height) {
				return size.width > p_item.size.width;
			} else {
				return size.height > p_item.size.height;
			}
		}
	};

	//generate atlas
	Vector<SortItem> itemsv;
	itemsv.resize(r_textures.size());
	uint32_t base_size = 1;

	int idx = 0;
	int border = 1 << (r_mipmaps - 1);

	for (const KeyValue<Ref<Texture2D>, AreaLightAtlasTexture> &E : r_textures) {
		Ref<Texture2D> tex = E.key;
		Size2i tex_size = Size2i(tex->get_width(), tex->get_height());

		SortItem &si = itemsv.write[idx];

		Vector2i b_size = Vector2i(Math::ceil(float(tex_size.width) / border), Math::ceil(float(tex_size.height) / border));
		si.size.width = b_size.width + 1;
		si.size.height = b_size.height + 1;
		si.pixel_size = b_size * border; // components are either small powers of 2 or N * border
		if (tex_size.width < border) {
			si.pixel_size.width = Math::nearest_power_of_2_templated(tex_size.width);
		}
		if (tex_size.height < border) {
			si.pixel_size.height = Math::nearest_power_of_2_templated(tex_size.height);
		}

		if (base_size < (uint32_t)si.size.width) {
			base_size = Math::nearest_power_of_2_templated(si.size.width);
		}

		si.texture = tex;
		idx++;
	}

	//sort items by size
	itemsv.sort();

	//attempt to create atlas
	int item_count = itemsv.size();
	SortItem *items = itemsv.ptrw();

	int atlas_height = 0;

	while (true) {
		Vector<int> v_offsetsv;
		v_offsetsv.resize(base_size);

		int *v_offsets = v_offsetsv.ptrw();
		memset(v_offsets, 0, sizeof(int) * base_size);

		int max_height = 0;

		for (int i = 0; i < item_count; i++) {
			//best fit
			SortItem &si = items[i];
			int best_idx = -1;
			int best_height = 0x7FFFFFFF;
			for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
				int height = 0;
				for (int k = 0; k < si.size.width; k++) {
					int h = v_offsets[k + j];
					if (h > height) {
						height = h;
						if (height > best_height) {
							break; //already bad
						}
					}
				}

				if (height < best_height) {
					best_height = height;
					best_idx = j;
				}
			}

			//update
			for (int k = 0; k < si.size.width; k++) {
				v_offsets[k + best_idx] = best_height + si.size.height;
			}

			si.pos.x = best_idx;
			si.pos.y = best_height;

			if (si.pos.y + si.size.height > max_height) {
				max_height = si.pos.y + si.size.height;
			}
		}

		if ((uint32_t)max_height <= base_size * 2) {
			atlas_height = max_height;
			break; //good ratio, break;
		}

		base_size *= 2;
	}

	r_atlas_size.width = base_size * border;
	r_atlas_size.height = Math::nearest_power_of_2_templated(atlas_height * border);

	for (int i = 0; i < item_count; i++) {
		Rect2 uv_rect;
		uv_rect.position = items[i].pos * border;
		uv_rect.size = items[i].pixel_size;

		uv_rect.position /= Size2(r_atlas_size);
		uv_rect.size /= Size2(r_atlas_size);
		r_textures[items[i].texture].texture_rect = uv_rect;
		float max_mipmap = MIN(Math::floor(Math::log2(MAX(MIN(items[i].pixel_size.x, items[i].pixel_size.y), 1.0f))), r_mipmaps) - 1.0f;
		r_textures[items[i].texture].max_mipmap = max_mipmap;
	}
}

namespace {

// A bake can run on a worker thread (the editor bakes in the background). Reading the scene and writing the result into
// nodes and files is main thread work, so those two parts of bake() are handed to the main thread. The editor serves
// them once per frame with LightmapGI::run_main_thread_jobs() (not through call_deferred: importing the lightmap
// textures shows a progress dialog, which is not allowed while the message queue is flushed).
struct MainThreadJob {
	ObjectID owner;
	Semaphore done;
	LightmapGI::BakeError result = LightmapGI::BAKE_ERROR_USER_ABORTED;
	virtual LightmapGI::BakeError run() = 0;
	virtual ~MainThreadJob() {}
};

template <typename F>
struct MainThreadLambdaJob : MainThreadJob {
	F &function;
	explicit MainThreadLambdaJob(F &p_function) :
			function(p_function) {}
	LightmapGI::BakeError run() override { return function(); }
};

Mutex main_thread_jobs_mutex;
LocalVector<MainThreadJob *> main_thread_jobs;

template <typename F>
LightmapGI::BakeError _run_on_main_thread(ObjectID p_owner, F p_function) {
	if (Thread::is_main_thread()) {
		return p_function();
	}
	MainThreadLambdaJob<F> job(p_function);
	job.owner = p_owner;
	{
		MutexLock lock(main_thread_jobs_mutex);
		main_thread_jobs.push_back(&job);
	}
	job.done.wait();
	return job.result;
}

} // namespace

void LightmapGI::run_main_thread_jobs() {
	ERR_FAIL_COND(!Thread::is_main_thread());
	while (true) {
		MainThreadJob *job = nullptr;
		{
			MutexLock lock(main_thread_jobs_mutex);
			if (main_thread_jobs.is_empty()) {
				return;
			}
			job = main_thread_jobs[0];
			main_thread_jobs.remove_at(0);
		}
		// The node may have been deleted while the bake ran; then nothing is touched and the bake counts as aborted.
		LightmapGI *owner = Object::cast_to<LightmapGI>(ObjectDB::get_instance(job->owner));
		if (owner && !owner->abort_bake.is_set()) {
			job->result = job->run();
		}
		job->done.post();
	}
}

void LightmapGI::acquire_background_bake() {
	background_bakes.increment();
}

LightmapGI::BakeError LightmapGI::bake(Node *p_from_node, String p_image_data_path, Lightmapper::BakeStepFunc p_bake_step, void *p_bake_userdata) {
	// A bake on a worker thread uses this node until it returns, so the node must not be deleted before that
	// (see NOTIFICATION_PREDELETE). The editor counts the bake in with acquire_background_bake() on the main thread
	// before it starts the thread, which closes the gap before this function is entered.
	const bool in_background = !Thread::is_main_thread();
	struct BackgroundBakeRelease {
		LightmapGI *self;
		bool active;
		~BackgroundBakeRelease() {
			if (active && self->background_bakes.get() > 0) {
				self->background_bakes.decrement();
			}
		}
	} background_release{ this, in_background };

	if (p_image_data_path.is_empty()) {
		if (get_light_data().is_null()) {
			return BAKE_ERROR_NO_SAVE_PATH;
		}

		p_image_data_path = get_light_data()->get_path();
		if (!p_image_data_path.is_resource_file()) {
			return BAKE_ERROR_NO_SAVE_PATH;
		}
	}

	Ref<Lightmapper> lightmapper = Lightmapper::create();
	ERR_FAIL_COND_V(lightmapper.is_null(), BAKE_ERROR_NO_LIGHTMAPPER);

	// Every step of the bake goes through a wrapper that records when each phase starts. The result is
	// available from get_last_bake_stats() (also for failed or aborted bakes, up to the point they reached).
	struct TimelineRecorder {
		LightmapGI *self = nullptr;
		BakeTimeline timeline;
		int mesh_count = 0;
		int light_count = 0;
		int probe_count = 0;
		int quality = 0;
		int bounces = 0;
		int baked_lights = 0;
		bool directional = false;
		bool use_denoiser = false;
		int denoiser_range = 0;
		float supersampling = 1.0f;
		Ref<Lightmapper> lightmapper;

		~TimelineRecorder() {
			const uint64_t end = OS::get_singleton()->get_ticks_usec();
			Array phases;
			for (uint32_t i = 0; i < timeline.phases.size(); i++) {
				const uint64_t next = i + 1 < timeline.phases.size() ? timeline.phases[i + 1].start_usec : end;
				Dictionary d;
				d["name"] = timeline.phases[i].name;
				d["kind"] = String(timeline.phases[i].kind);
				d["msec"] = double(next - timeline.phases[i].start_usec) / 1000.0;
				phases.push_back(d);
			}
			Dictionary stats;
			stats["total_msec"] = double(end - timeline.begin_usec) / 1000.0;
			stats["phases"] = phases;
			stats["mesh_count"] = mesh_count;
			stats["light_count"] = light_count;
			stats["probe_count"] = probe_count;
			stats["quality"] = quality;
			stats["bounces"] = bounces;
			stats["baked_light_count"] = baked_lights;
			stats["directional"] = directional;
			stats["use_denoiser"] = use_denoiser;
			stats["denoiser_range"] = denoiser_range;
			stats["denoiser_oidn"] = use_denoiser && LightmapBakeEstimate::is_oidn_selected();
			stats["ray_count"] = LightmapBakeEstimate::get_ray_count_for_quality(quality);
			stats["supersampling"] = supersampling;
			if (lightmapper.is_valid() && lightmapper->get_bake_texture_count() > 0) {
				stats["texture_count"] = lightmapper->get_bake_texture_count();
				Ref<Image> first = lightmapper->get_bake_texture(0);
				if (first.is_valid()) {
					stats["texture_size"] = Vector2i(first->get_width(), first->get_height());
					// Directional lightmaps store four images per atlas slice.
					stats["atlas_texels"] = double(lightmapper->get_bake_texture_count()) * first->get_width() * first->get_height() / (directional ? 4.0 : 1.0);
				}
			}
			self->last_bake_stats = stats;
		}
	};
	TimelineRecorder recorder;
	recorder.self = this;
	recorder.timeline.begin_usec = OS::get_singleton()->get_ticks_usec();
	recorder.lightmapper = lightmapper;
	recorder.quality = bake_quality;
	recorder.bounces = bounces;
	recorder.directional = directional;
	recorder.use_denoiser = use_denoiser;
	recorder.denoiser_range = denoiser_range;
	recorder.supersampling = supersampling_enabled ? supersampling_factor : 1.0f;

	// Steps that bake() itself reports go through this; the lightmapper's steps go through bsud.
	auto step = [&](float p_completion, const String &p_text, bool p_refresh, const char *p_kind = "other") {
		if (p_refresh) {
			recorder.timeline.mark(p_text, p_kind);
		}
		const bool cancel = p_bake_step ? p_bake_step(p_completion, p_text, p_bake_userdata, p_refresh) : false;
		return cancel || abort_bake.is_set();
	};

	BakeStepUD bsud;
	bsud.func = p_bake_step;
	bsud.ud = p_bake_userdata;
	bsud.timeline = &recorder.timeline;
	bsud.abort = &abort_bake;
	bsud.from_percent = 0.2;
	bsud.to_percent = 0.8;

	AABB bounds;
	Ref<Image> environment_image;
	Basis environment_transform;
	float exposure_normalization = 1.0;

	// A background bake runs for a while and the user keeps working. The settings are copied while the
	// scene is read, so what is written at the end matches what was baked, whatever is changed meanwhile.
	struct BakeSettings {
		int quality = 0;
		bool denoiser = false;
		float denoiser_strength = 0.0;
		int denoiser_range = 0;
		int bounces = 0;
		float bounce_indirect_energy = 0.0;
		float bias = 0.0;
		int max_texture_size = 0;
		bool directional = false;
		LightmapGIData::ShadowmaskMode shadowmask_mode = LightmapGIData::SHADOWMASK_MODE_NONE;
		bool texture_for_bounces = false;
		int probes = 0;
		bool interior = false;
		bool supersampling = false;
		float supersampling_factor = 1.0;
	} cfg;
	uint32_t scanned_inputs_hash = 0;
	Dictionary scanned_inputs;
	Node *scanned_root = nullptr;
	ObjectID scanned_root_id;
	last_bake_note = String();

	BakeError prepare_err = _run_on_main_thread(get_instance_id(), [&]() -> BakeError {
		cfg.quality = bake_quality;
		cfg.denoiser = use_denoiser;
		cfg.denoiser_strength = denoiser_strength;
		cfg.denoiser_range = denoiser_range;
		cfg.bounces = bounces;
		cfg.bounce_indirect_energy = bounce_indirect_energy;
		cfg.bias = bias;
		cfg.max_texture_size = max_texture_size;
		cfg.directional = directional;
		cfg.shadowmask_mode = shadowmask_mode;
		cfg.texture_for_bounces = use_texture_for_bounces;
		cfg.probes = gen_probes;
		cfg.interior = interior;
		cfg.supersampling = supersampling_enabled;
		cfg.supersampling_factor = supersampling_factor;
		scanned_root = p_from_node ? p_from_node : get_parent();
		scanned_root_id = scanned_root ? scanned_root->get_instance_id() : ObjectID();
		step(0.0, RTR("Finding meshes, lights and probes"), true, "geometry");
		/* STEP 1, FIND MESHES, LIGHTS AND PROBES */
		Vector<Lightmapper::MeshData> mesh_data;
		Vector<LightsFound> lights_found;
		Vector<Vector3> probes_found;
		{
			Vector<MeshesFound> meshes_found;
			_find_meshes_and_lights(scanned_root, meshes_found, lights_found, probes_found);

			if (meshes_found.is_empty()) {
				return BAKE_ERROR_NO_MESHES;
			}
			scanned_inputs_hash = _hash_bake_inputs(meshes_found, lights_found, probes_found);
			scanned_inputs = _collect_bake_inputs(meshes_found, lights_found, probes_found);
			recorder.mesh_count = meshes_found.size();
			recorder.light_count = lights_found.size();
			for (int i = 0; i < lights_found.size(); i++) {
				if (lights_found[i].light->get_bake_mode() == Light3D::BAKE_STATIC) {
					recorder.baked_lights++;
				}
			}
			recorder.probe_count = probes_found.size();
			// create mesh data for insert

			//get the base material textures, help compute atlas size and bounds
			for (int m_i = 0; m_i < meshes_found.size(); m_i++) {
				if (p_bake_step) {
					float p = (float)(m_i) / meshes_found.size();
					step(p * 0.1, vformat(RTR("Preparing geometry %d/%d"), m_i, meshes_found.size()), false);
				}

				MeshesFound &mf = meshes_found.write[m_i];

				Size2i mesh_lightmap_size = mf.mesh->get_lightmap_size_hint();
				if (mesh_lightmap_size == Size2i(0, 0)) {
					// TODO we should compute a size if no lightmap hint is set, as we did in 3.x.
					// For now set to basic size to avoid crash.
					mesh_lightmap_size = Size2i(64, 64);
				}
				// Double lightmap texel density if downsampling is enabled, as the final texture size will be halved before saving lightmaps.
				Size2i lightmap_size = Size2i(Size2(mesh_lightmap_size) * mf.lightmap_scale * texel_scale) * (supersampling_enabled ? supersampling_factor : 1.0);
				ERR_FAIL_COND_V(lightmap_size.x == 0 || lightmap_size.y == 0, BAKE_ERROR_LIGHTMAP_TOO_SMALL);

				TypedArray<RID> overrides;
				overrides.resize(mf.overrides.size());
				for (int i = 0; i < mf.overrides.size(); i++) {
					if (mf.overrides[i].is_valid()) {
						overrides[i] = mf.overrides[i]->get_rid();
					}
				}
				TypedArray<Image> images = RS::get_singleton()->bake_render_uv2(mf.mesh->get_rid(), overrides, lightmap_size);

				ERR_FAIL_COND_V(images.is_empty(), BAKE_ERROR_CANT_CREATE_IMAGE);

				Ref<Image> albedo = images[RSE::BAKE_CHANNEL_ALBEDO_ALPHA];
				Ref<Image> orm = images[RSE::BAKE_CHANNEL_ORM];

				//multiply albedo by metal

				Lightmapper::MeshData md;

				{
					Dictionary d;
					d["path"] = mf.node_path;
					if (mf.subindex >= 0) {
						d["subindex"] = mf.subindex;
					}
					md.userdata = d;
				}

				{
					if (albedo->get_format() != Image::FORMAT_RGBA8) {
						albedo->convert(Image::FORMAT_RGBA8);
					}
					if (orm->get_format() != Image::FORMAT_RGBA8) {
						orm->convert(Image::FORMAT_RGBA8);
					}
					Vector<uint8_t> albedo_alpha = albedo->get_data();
					Vector<uint8_t> orm_data = orm->get_data();

					Vector<uint8_t> albedom;
					uint32_t len = albedo_alpha.size();
					albedom.resize(len);
					const uint8_t *r_aa = albedo_alpha.ptr();
					const uint8_t *r_orm = orm_data.ptr();
					uint8_t *w_albedo = albedom.ptrw();

					for (uint32_t i = 0; i < len; i += 4) {
						w_albedo[i + 0] = uint8_t(CLAMP(float(r_aa[i + 0]) * (1.0 - float(r_orm[i + 2] / 255.0)), 0, 255));
						w_albedo[i + 1] = uint8_t(CLAMP(float(r_aa[i + 1]) * (1.0 - float(r_orm[i + 2] / 255.0)), 0, 255));
						w_albedo[i + 2] = uint8_t(CLAMP(float(r_aa[i + 2]) * (1.0 - float(r_orm[i + 2] / 255.0)), 0, 255));
						w_albedo[i + 3] = r_aa[i + 3];
					}

					md.albedo_on_uv2.instantiate();
					md.albedo_on_uv2->set_data(lightmap_size.width, lightmap_size.height, false, Image::FORMAT_RGBA8, albedom);
				}

				md.emission_on_uv2 = images[RSE::BAKE_CHANNEL_EMISSION];
				if (md.emission_on_uv2->get_format() != Image::FORMAT_RGBAH) {
					md.emission_on_uv2->convert(Image::FORMAT_RGBAH);
				}

				//get geometry

				Basis normal_xform = mf.xform.basis.inverse().transposed();

				for (int i = 0; i < mf.mesh->get_surface_count(); i++) {
					if (mf.mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
						continue;
					}
					Array a = mf.mesh->surface_get_arrays(i);
					Ref<Material> mat = mf.mesh->surface_get_material(i);
					RID mat_rid;
					if (mat.is_valid()) {
						mat_rid = mat->get_rid();
					}

					Vector<Vector3> vertices = a[Mesh::ARRAY_VERTEX];
					const Vector3 *vr = vertices.ptr();
					Vector<Vector2> uv = a[Mesh::ARRAY_TEX_UV2];
					const Vector2 *uvr = nullptr;
					Vector<Vector3> normals = a[Mesh::ARRAY_NORMAL];
					const Vector3 *nr = nullptr;
					Vector<int> index = a[Mesh::ARRAY_INDEX];

					ERR_CONTINUE(uv.is_empty());
					ERR_CONTINUE(normals.is_empty());

					uvr = uv.ptr();
					nr = normals.ptr();

					int facecount;
					const int *ir = nullptr;

					if (index.size()) {
						facecount = index.size() / 3;
						ir = index.ptr();
					} else {
						facecount = vertices.size() / 3;
					}

					for (int j = 0; j < facecount; j++) {
						uint32_t vidx[3];

						if (ir) {
							for (int k = 0; k < 3; k++) {
								vidx[k] = ir[j * 3 + k];
							}
						} else {
							for (int k = 0; k < 3; k++) {
								vidx[k] = j * 3 + k;
							}
						}

						for (int k = 0; k < 3; k++) {
							Vector3 v = mf.xform.xform(vr[vidx[k]]);
							if (bounds == AABB()) {
								bounds.position = v;
							} else {
								bounds.expand_to(v);
							}
							md.points.push_back(v);

							md.uv2.push_back(uvr[vidx[k]]);
							md.normal.push_back(normal_xform.xform(nr[vidx[k]]).normalized());
							md.material.push_back(mat_rid);
						}
					}
				}

				mesh_data.push_back(md);
			}
		}

		/* STEP 2, CREATE PROBES */

		step(0.3, RTR("Creating probes"), true);

		//bounds need to include the user probes
		for (int i = 0; i < probes_found.size(); i++) {
			bounds.expand_to(probes_found[i]);
		}

		bounds.grow_by(bounds.size.length() * 0.001);

		if (gen_probes == GENERATE_PROBES_DISABLED) {
			// generate 8 probes on bound endpoints
			for (int i = 0; i < 8; i++) {
				probes_found.push_back(bounds.get_endpoint(i));
			}
		} else {
			// detect probes from geometry
			static const int subdiv_values[6] = { 0, 4, 8, 16, 32 };
			int subdiv = subdiv_values[gen_probes];

			float subdiv_cell_size;
			Vector3i bound_limit;
			{
				int longest_axis = bounds.get_longest_axis_index();
				subdiv_cell_size = bounds.size[longest_axis] / subdiv;
				int axis_n1 = (longest_axis + 1) % 3;
				int axis_n2 = (longest_axis + 2) % 3;

				bound_limit[longest_axis] = subdiv;
				bound_limit[axis_n1] = int(Math::ceil(bounds.size[axis_n1] / subdiv_cell_size));
				bound_limit[axis_n2] = int(Math::ceil(bounds.size[axis_n2] / subdiv_cell_size));
				//compensate bounds
				bounds.size[axis_n1] = bound_limit[axis_n1] * subdiv_cell_size;
				bounds.size[axis_n2] = bound_limit[axis_n2] * subdiv_cell_size;
			}

			const bool adaptive_probes = GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_placement");

			GenProbesOctree octree;
			octree.size = subdiv;

			const int mesh_data_size = mesh_data.size();
			for (int i = 0; i < mesh_data_size; i++) {
				if (p_bake_step) {
					float p = (float)(i) / mesh_data_size;
					step(0.3 + p * 0.1, vformat(RTR("Creating probes from mesh %d/%d"), i, mesh_data_size), false);
				}

				if (adaptive_probes) {
					break; // Placed by _adaptive_probes_generate() below.
				}
				for (int j = 0; j < mesh_data[i].points.size(); j += 3) {
					Vector3 points[3] = { mesh_data[i].points[j + 0] - bounds.position, mesh_data[i].points[j + 1] - bounds.position, mesh_data[i].points[j + 2] - bounds.position };
					_plot_triangle_into_octree(&octree, subdiv_cell_size, points);
				}
			}

			LocalVector<Vector3> new_probe_positions;
			HashMap<Vector3i, bool> positions_used;
			for (uint32_t i = 0; i < 8; i++) { //insert bounding endpoints
				Vector3i pos;
				if (i & 1) {
					pos.x += bound_limit.x;
				}
				if (i & 2) {
					pos.y += bound_limit.y;
				}
				if (i & 4) {
					pos.z += bound_limit.z;
				}

				positions_used[pos] = true;
				Vector3 real_pos = bounds.position + Vector3(pos) * subdiv_cell_size; //use same formula for numerical stability
				new_probe_positions.push_back(real_pos);
			}
			if (adaptive_probes) {
				step(0.35, RTR("Placing probes"), true);
				_adaptive_probes_generate(mesh_data, bounds, subdiv_cell_size, subdiv, CLAMP(int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_levels")), 0, 3), probes_found, int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_max_count")), int(GLOBAL_GET("rendering/lightmapping/lightmap_gi/adaptive_probe_plain_spacing")), new_probe_positions);
			} else {
				//skip first level, since probes are always added at bounds endpoints anyway (code above this)
				for (int i = 0; i < 8; i++) {
					if (octree.children[i]) {
						_gen_new_positions_from_octree(octree.children[i], subdiv_cell_size, probes_found, new_probe_positions, positions_used, bounds);
					}
				}
			}

			for (const Vector3 &position : new_probe_positions) {
				probes_found.push_back(position);
			}
		}

		// Add everything to lightmapper
		const bool use_physical_light_units = GLOBAL_GET("rendering/lights_and_shadows/use_physical_light_units");
		step(0.4, RTR("Preparing Lightmapper"), true);

		{
			Size2i area_light_atlas_size;
			int area_light_atlas_mipmaps = 1;
			HashMap<Ref<Texture2D>, AreaLightAtlasTexture> area_light_atlas_textures;
			PackedByteArray area_light_atlas_data;
			_build_area_light_texture_atlas(lights_found, area_light_atlas_textures, area_light_atlas_size, area_light_atlas_mipmaps);
			if (area_light_atlas_textures.size() > 0) {
				TypedArray<RID> area_light_textures;
				TypedArray<Rect2> area_light_texture_rects;
				for (const KeyValue<Ref<Texture2D>, AreaLightAtlasTexture> &E : area_light_atlas_textures) {
					area_light_textures.push_back(E.key->get_rid());
					area_light_texture_rects.push_back(E.value.texture_rect);
				}
				area_light_atlas_data = RS::get_singleton()->bake_render_area_light_atlas(area_light_textures, area_light_texture_rects, area_light_atlas_size, area_light_atlas_mipmaps);
			} else {
				area_light_atlas_data.resize_initialized(4); // 1 pixel
			}
			lightmapper->add_area_light_atlas(area_light_atlas_size, area_light_atlas_mipmaps, area_light_atlas_data);

			for (int i = 0; i < mesh_data.size(); i++) {
				lightmapper->add_mesh(mesh_data[i]);
			}
			for (int i = 0; i < lights_found.size(); i++) {
				Light3D *light = lights_found[i].light;
				if (light->is_editor_only()) {
					// Don't include editor-only lights in the lightmap bake,
					// as this results in inconsistent visuals when running the project.
					continue;
				}

				Transform3D xf = lights_found[i].xform;

				// For the lightmapper, the indirect energy represents the multiplier for the indirect bounces caused by the light, so the value is not converted when using physical units.
				float indirect_energy = light->get_param(Light3D::PARAM_INDIRECT_ENERGY);
				Color linear_color = light->get_color().srgb_to_linear();
				float energy = light->get_param(Light3D::PARAM_ENERGY);
				if (use_physical_light_units) {
					energy *= light->get_param(Light3D::PARAM_INTENSITY);
					linear_color *= light->get_correlated_color().srgb_to_linear();
					energy *= 1.0 / Math::PI;
				}

				if (Object::cast_to<DirectionalLight3D>(light)) {
					DirectionalLight3D *l = Object::cast_to<DirectionalLight3D>(light);
					if (l->get_sky_mode() != DirectionalLight3D::SKY_MODE_SKY_ONLY) {
						lightmapper->add_directional_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
					}
				} else if (Object::cast_to<OmniLight3D>(light)) {
					OmniLight3D *l = Object::cast_to<OmniLight3D>(light);
					if (use_physical_light_units) {
						energy *= (1.0 / (Math::PI * 4.0));
					}
					lightmapper->add_omni_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
				} else if (Object::cast_to<SpotLight3D>(light)) {
					SpotLight3D *l = Object::cast_to<SpotLight3D>(light);
					if (use_physical_light_units) {
						energy *= (1.0 / Math::PI);
					}
					lightmapper->add_spot_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), l->get_param(Light3D::PARAM_SPOT_ANGLE), l->get_param(Light3D::PARAM_SPOT_ATTENUATION), l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
				} else if (Object::cast_to<AreaLight3D>(light)) {
					AreaLight3D *l = Object::cast_to<AreaLight3D>(light);
					if (use_physical_light_units) {
						energy *= (1.0 / Math::PI * 2.0);
					}
					Vector3 area_vec_x = xf.basis.get_column(Vector3::AXIS_X).normalized() * l->get_area_size().x;
					Vector3 area_vec_y = xf.basis.get_column(Vector3::AXIS_Y).normalized() * l->get_area_size().y;
					if (l->is_area_normalizing_energy()) {
						float surface_area = l->get_area_size().x * l->get_area_size().y;
						energy /= surface_area;
					}
					AreaLightAtlasTexture tex;
					if (l->get_area_texture().is_valid()) {
						tex = area_light_atlas_textures[l->get_area_texture()];
					}
					lightmapper->add_area_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), area_vec_x, area_vec_y, l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR), tex.texture_rect, tex.max_mipmap);
				}
			}
			for (int i = 0; i < probes_found.size(); i++) {
				lightmapper->add_probe(probes_found[i]);
			}
		}

		// Add everything to lightmapper
		if (environment_mode != ENVIRONMENT_MODE_DISABLED) {
			step(4.1, RTR("Preparing Environment"), true);

			environment_transform = get_global_transform().basis;

			switch (environment_mode) {
				case ENVIRONMENT_MODE_DISABLED: {
					//nothing
				} break;
				case ENVIRONMENT_MODE_SCENE: {
					Ref<World3D> world = get_world_3d();
					if (world.is_valid()) {
						Ref<Environment> env = world->get_environment();
						if (env.is_null()) {
							env = world->get_fallback_environment();
						}

						if (env.is_valid()) {
							environment_image = RS::get_singleton()->environment_bake_panorama(env->get_rid(), true, Size2i(128, 64));
							environment_transform = Basis::from_euler(env->get_sky_rotation()).inverse();
						}
					}
				} break;
				case ENVIRONMENT_MODE_CUSTOM_SKY: {
					if (environment_custom_sky.is_valid()) {
						environment_image = RS::get_singleton()->sky_bake_panorama(environment_custom_sky->get_rid(), environment_custom_energy, true, Size2i(128, 64));
					}

				} break;
				case ENVIRONMENT_MODE_CUSTOM_COLOR: {
					environment_image.instantiate();
					environment_image->initialize_data(128, 64, false, Image::FORMAT_RGBAF);
					Color c = environment_custom_color;
					c.r *= environment_custom_energy;
					c.g *= environment_custom_energy;
					c.b *= environment_custom_energy;
					environment_image->fill(c);

				} break;
			}
		}

		if (camera_attributes.is_valid()) {
			exposure_normalization = camera_attributes->get_exposure_multiplier();
			if (use_physical_light_units) {
				exposure_normalization = camera_attributes->calculate_exposure_normalization();
			}
		}

		return BAKE_ERROR_OK;
	});
	if (prepare_err != BAKE_ERROR_OK) {
		return prepare_err;
	}

	// Progressive preview: quick passes first, each one shown in the viewport, then the real bake. The atlas layout
	// does not depend on the quality, so the final pass only replaces the textures. Preview passes are left out of
	// the timeline so that the statistics (and the time estimate learned from them) describe the real bake only.
	struct PreviewGuard {
		LightmapGI *self;
		ObjectID id;
		bool shown = false;
		~PreviewGuard() {
			if (shown) {
				LightmapGI *gi = self;
				_run_on_main_thread(id, [&]() -> BakeError {
					if (gi->has_bake_preview()) {
						gi->set_bake_preview(Ref<LightmapGIData>());
					}
					return BAKE_ERROR_OK;
				});
			}
		}
	} preview_guard{ this, get_instance_id() };
	if (in_background && progressive_preview && cfg.quality >= Lightmapper::BAKE_QUALITY_HIGH) {
		Vector<int> ladder;
		ladder.push_back(Lightmapper::BAKE_QUALITY_LOW);
		if (cfg.quality >= Lightmapper::BAKE_QUALITY_ULTRA) {
			ladder.push_back(Lightmapper::BAKE_QUALITY_MEDIUM);
		}
		// Each pass repeats the setup of the lightmapper (acceleration structure, atlas), so a preview only pays off
		// for bakes that take long: High and Ultra. Medium and Low bakes finish in about the time a preview would take.
		const float preview_end = 0.35f;
		for (int i = 0; i < ladder.size(); i++) {
			bsud.timeline = nullptr;
			bsud.prefix = RTR("Preview") + String(": ");
			bsud.from_percent = 0.2f + (preview_end - 0.2f) * i / ladder.size();
			bsud.to_percent = 0.2f + (preview_end - 0.2f) * (i + 1) / ladder.size();
			recorder.timeline.mark(RTR("Quick preview"), "other");
			Lightmapper::BakeError preview_err = lightmapper->bake(Lightmapper::BakeQuality(ladder[i]), cfg.denoiser, cfg.denoiser_strength, cfg.denoiser_range, MIN(cfg.bounces, 2),
					cfg.bounce_indirect_energy, cfg.bias, cfg.max_texture_size, cfg.directional, false, cfg.texture_for_bounces,
					Lightmapper::GENERATE_PROBES_DISABLED, environment_image, environment_transform, _lightmap_bake_step_function, &bsud, exposure_normalization, (cfg.supersampling ? cfg.supersampling_factor : 1));
			if (preview_err == Lightmapper::BAKE_ERROR_USER_ABORTED) {
				return BAKE_ERROR_USER_ABORTED;
			}
			if (preview_err != Lightmapper::BAKE_OK) {
				break; // The real bake reports the problem.
			}
			_run_on_main_thread(get_instance_id(), [&]() -> BakeError {
				_show_bake_preview(lightmapper, cfg.directional, cfg.supersampling, cfg.supersampling_factor);
				return BAKE_ERROR_OK;
			});
			preview_guard.shown = true;
		}
		bsud.timeline = &recorder.timeline;
		bsud.prefix = String();
		bsud.from_percent = preview_end;
		bsud.to_percent = 0.8f;
	}

	Lightmapper::BakeError bake_err = lightmapper->bake(Lightmapper::BakeQuality(cfg.quality), cfg.denoiser, cfg.denoiser_strength, cfg.denoiser_range, cfg.bounces,
			cfg.bounce_indirect_energy, cfg.bias, cfg.max_texture_size, cfg.directional, cfg.shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE, cfg.texture_for_bounces,
			Lightmapper::GenerateProbes(cfg.probes), environment_image, environment_transform, _lightmap_bake_step_function, &bsud, exposure_normalization, (cfg.supersampling ? cfg.supersampling_factor : 1));

	if (bake_err == Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_MAX_SIZE) {
		return BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL;
	} else if (bake_err == Lightmapper::BAKE_ERROR_LIGHTMAP_CANT_PRE_BAKE_MESHES) {
		return BAKE_ERROR_MESHES_INVALID;
	} else if (bake_err == Lightmapper::BAKE_ERROR_ATLAS_TOO_SMALL) {
		return BAKE_ERROR_ATLAS_TOO_SMALL;
	} else if (bake_err == Lightmapper::BAKE_ERROR_USER_ABORTED) {
		return BAKE_ERROR_USER_ABORTED;
	} else if (bake_err == Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT) {
		return BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT;
	}

	return _run_on_main_thread(get_instance_id(), [&]() -> BakeError {
		if (in_background) {
			// The scene may have been switched, closed or edited while the bake ran.
			if (!is_inside_tree() || !scanned_root || !ObjectDB::get_instance(scanned_root_id)) {
				last_bake_note = RTR("The scene was closed or switched away from while baking. The result was discarded.");
				return BAKE_ERROR_USER_ABORTED;
			}
			Vector<MeshesFound> meshes_now;
			Vector<LightsFound> lights_now;
			Vector<Vector3> probes_now;
			_find_meshes_and_lights(scanned_root, meshes_now, lights_now, probes_now);
			if (_hash_bake_inputs(meshes_now, lights_now, probes_now) != scanned_inputs_hash) {
				last_bake_note = RTR("Meshes, lights or probes were changed or moved while baking. The result was applied, but it may not match the scene. Bake again.");
			}
		}

		// POSTBAKE: Save Textures.
		recorder.timeline.mark(RTR("Saving and importing lightmap textures"), "save");
		TypedArray<TextureLayered> lightmap_textures;
		TypedArray<TextureLayered> shadowmask_textures;

		const String texture_filename = p_image_data_path.get_basename();
		const int shadowmask_texture_count = lightmapper->get_shadowmask_texture_count();
		const bool save_shadowmask = cfg.shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && shadowmask_texture_count > 0;

		// Save the lightmap atlases.
		BakeError save_err = _save_and_reimport_atlas_textures(lightmapper, texture_filename, lightmap_textures, false, cfg.supersampling, cfg.supersampling_factor);
		ERR_FAIL_COND_V(save_err != BAKE_ERROR_OK, save_err);

		if (save_shadowmask) {
			// Save the shadowmask atlases.
			save_err = _save_and_reimport_atlas_textures(lightmapper, texture_filename + "_shadow", shadowmask_textures, true, cfg.supersampling, cfg.supersampling_factor);
			ERR_FAIL_COND_V(save_err != BAKE_ERROR_OK, save_err);
		}

		// POSTBAKE: Save Light Data.
		recorder.timeline.mark(RTR("Building light data"), "other");
		Ref<LightmapGIData> gi_data;

		if (get_light_data().is_valid()) {
			gi_data = get_light_data();
			set_light_data(Ref<LightmapGIData>()); // Clear.
			gi_data->clear();

		} else {
			gi_data.instantiate();
		}

		gi_data->set_lightmap_textures(lightmap_textures);

		if (save_shadowmask) {
			gi_data->set_shadowmask_textures(shadowmask_textures);
		} else {
			gi_data->clear_shadowmask_textures();
		}

		gi_data->set_bake_inputs(scanned_inputs);
		gi_data->set_uses_spherical_harmonics(cfg.directional);
		gi_data->_set_uses_packed_directional(cfg.directional); // New SH lightmaps are packed automatically.

		for (int i = 0; i < lightmapper->get_bake_mesh_count(); i++) {
			Dictionary d = lightmapper->get_bake_mesh_userdata(i);
			NodePath np = d["path"];
			int32_t subindex = -1;
			if (d.has("subindex")) {
				subindex = d["subindex"];
			}

			Rect2 uv_scale = lightmapper->get_bake_mesh_uv_scale(i);
			int slice_index = lightmapper->get_bake_mesh_texture_slice(i);
			gi_data->add_user(np, uv_scale, slice_index, subindex);
		}

		int probe_count = lightmapper->get_bake_probe_count();

		// Probe SH may change between bakes.
		LocalVector<Color> probe_sh;
		LocalVector<Vector3> probe_points;
		probe_sh.resize(probe_count * 9);
		probe_points.resize(probe_count);

		uint32_t bake_probe_hash = HASH_MURMUR3_SEED;
		for (int i = 0; i < probe_count; i++) {
			// Calculate the hash from probe positions.
			Vector3 point = lightmapper->get_bake_probe_point(i);
			bake_probe_hash = hash_murmur3_one_double(point.x, bake_probe_hash);
			bake_probe_hash = hash_murmur3_one_double(point.y, bake_probe_hash);
			bake_probe_hash = hash_murmur3_one_double(point.z, bake_probe_hash);

			probe_points[i] = point;
			Vector<Color> colors = lightmapper->get_bake_probe_sh(i);
			ERR_CONTINUE(colors.size() != 9);
			for (int j = 0; j < 9; j++) {
				probe_sh[i * 9 + j] = colors[j];
			}
		}

		// If the probe hash doesn't match, build the BSP tree from scratch.
		if (bake_probe_hash != gi_data->get_lightprobe_hash()) {
			// Obtain solved simplices.
			step(0.8, RTR("Generating Probe Volumes"), true);

			Vector<Delaunay3D::OutputSimplex> solved_simplices = Delaunay3D::tetrahedralize(Vector<Vector3>(probe_points));
			int64_t simplex_count = solved_simplices.size();

			LocalVector<BSPSimplex> bsp_simplices;
			LocalVector<Plane> bsp_planes;
			LocalVector<int32_t> bsp_simplex_indices;
			PackedInt32Array tetrahedrons;

			for (int i = 0; i < simplex_count; i++) {
				//Prepare a special representation of the simplex, which uses a BSP Tree
				BSPSimplex bsp_simplex;
				for (int j = 0; j < 4; j++) {
					bsp_simplex.vertices[j] = solved_simplices[i].points[j];
				}
				for (int j = 0; j < 4; j++) {
					static const int face_order[4][3] = {
						{ 0, 1, 2 },
						{ 0, 2, 3 },
						{ 0, 1, 3 },
						{ 1, 2, 3 }
					};
					Vector3 a = probe_points[solved_simplices[i].points[face_order[j][0]]];
					Vector3 b = probe_points[solved_simplices[i].points[face_order[j][1]]];
					Vector3 c = probe_points[solved_simplices[i].points[face_order[j][2]]];

					//store planes in an array, but ensure they are reused, to speed up processing

					Plane p(a, b, c);
					int plane_index = -1;
					for (uint32_t k = 0; k < bsp_planes.size(); k++) {
						if (bsp_planes[k].is_equal_approx_any_side(p)) {
							plane_index = k;
							break;
						}
					}

					if (plane_index == -1) {
						plane_index = bsp_planes.size();
						bsp_planes.push_back(p);
					}

					bsp_simplex.planes[j] = plane_index;

					//also fill simplex array
					tetrahedrons.push_back(solved_simplices[i].points[j]);
				}

				bsp_simplex_indices.push_back(bsp_simplices.size());
				bsp_simplices.push_back(bsp_simplex);
			}

//#define DEBUG_SIMPLICES_AS_OBJ_FILE
#ifdef DEBUG_SIMPLICES_AS_OBJ_FILE
			{
				Ref<FileAccess> f = FileAccess::open("res://bsp.obj", FileAccess::WRITE);
				for (uint32_t i = 0; i < bsp_simplices.size(); i++) {
					f->store_line("o Simplex" + itos(i));
					for (int j = 0; j < 4; j++) {
						f->store_line(vformat("v %f %f %f", probe_points[bsp_simplices[i].vertices[j]].x, probe_points[bsp_simplices[i].vertices[j]].y, probe_points[bsp_simplices[i].vertices[j]].z));
					}
					static const int face_order[4][3] = {
						{ 1, 2, 3 },
						{ 1, 3, 4 },
						{ 1, 2, 4 },
						{ 2, 3, 4 }
					};

					for (int j = 0; j < 4; j++) {
						f->store_line(vformat("f %d %d %d", 4 * i + face_order[j][0], 4 * i + face_order[j][1], 4 * i + face_order[j][2]));
					}
				}
			}
#endif

			LocalVector<BSPNode> bsp_nodes;
			LocalVector<int32_t> planes_tested;
			planes_tested.resize(bsp_planes.size());
			for (int &index : planes_tested) {
				index = 0x7FFFFFFF;
			}

			step(0.9, RTR("Generating Probe Acceleration Structures"), true);

			// Compute a BSP tree of the simplices, so it's easy to find the exact one.
			_compute_bsp_tree(probe_points, bsp_planes, planes_tested, bsp_simplices, bsp_simplex_indices, bsp_nodes);

			PackedInt32Array bsp_array;
			bsp_array.resize(bsp_nodes.size() * 6); // six 32 bits values used for each BSP node
			{
				float *fptr = (float *)bsp_array.ptrw();
				int32_t *iptr = (int32_t *)bsp_array.ptrw();
				for (uint32_t i = 0; i < bsp_nodes.size(); i++) {
					fptr[i * 6 + 0] = bsp_nodes[i].plane.normal.x;
					fptr[i * 6 + 1] = bsp_nodes[i].plane.normal.y;
					fptr[i * 6 + 2] = bsp_nodes[i].plane.normal.z;
					fptr[i * 6 + 3] = bsp_nodes[i].plane.d;
					iptr[i * 6 + 4] = bsp_nodes[i].over;
					iptr[i * 6 + 5] = bsp_nodes[i].under;
				}
//#define DEBUG_BSP_TREE
#ifdef DEBUG_BSP_TREE
				Ref<FileAccess> f = FileAccess::open("res://bsp.txt", FileAccess::WRITE);
				for (uint32_t i = 0; i < bsp_nodes.size(); i++) {
					f->store_line(itos(i) + " - plane: " + bsp_nodes[i].plane + " over: " + itos(bsp_nodes[i].over) + " under: " + itos(bsp_nodes[i].under));
				}
#endif
			}

			gi_data->set_capture_data(bounds, cfg.interior, Vector<Vector3>(probe_points), Vector<Color>(probe_sh), tetrahedrons, bsp_array, exposure_normalization, bake_probe_hash);
		} else {
			gi_data->set_capture_data(bounds, cfg.interior, Vector<Vector3>(probe_points), Vector<Color>(probe_sh), gi_data->get_capture_tetrahedra(), gi_data->get_capture_bsp_tree(), exposure_normalization, bake_probe_hash);
		}

		recorder.timeline.mark(RTR("Saving light data"), "other");
		gi_data->set_path(p_image_data_path, true);
		Error err = ResourceSaver::save(gi_data);

		if (err != OK) {
			return BAKE_ERROR_CANT_CREATE_IMAGE;
		}

		set_light_data(gi_data);
		update_configuration_warnings();

		return BAKE_ERROR_OK;
	});
}

Error LightmapGI::bake_to_file(Node *p_from_node, const String &p_image_data_path) {
	const BakeError err = bake(p_from_node, p_image_data_path);
	ERR_FAIL_COND_V_MSG(err != BAKE_ERROR_OK, FAILED, vformat("Lightmap bake failed (BakeError %d).", int(err)));
	return OK;
}

void LightmapGI::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_POST_ENTER_TREE: {
			if (light_data.is_valid()) {
				ERR_FAIL_COND_MSG(
						light_data->is_using_spherical_harmonics() && !light_data->_is_using_packed_directional(),
						vformat(
								"%s (%s): The directional lightmap textures are stored in a format that isn't supported anymore. Please bake lightmaps again to make lightmaps display from this node again.",
								get_light_data()->get_path(), get_name()));

				if (last_owner && last_owner != get_owner()) {
					light_data->clear_users();
				}

				_assign_lightmaps();
			} else if (preview_data.is_valid()) {
				_assign_lightmaps();
			}
		} break;

		case NOTIFICATION_PREDELETE: {
			// A background bake still works on this node. Ask it to stop and wait for it, serving its main thread
			// jobs as aborted, so that nothing touches the node after it is gone.
			if (background_bakes.get() > 0 && Thread::is_main_thread()) {
				abort_bake.set();
				while (background_bakes.get() > 0) {
					run_main_thread_jobs();
					OS::get_singleton()->delay_usec(1000);
				}
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			last_owner = get_owner();

			if (_shown_data().is_valid()) {
				_clear_lightmaps();
			}
		} break;
	}
}

void LightmapGI::_assign_lightmaps() {
	const Ref<LightmapGIData> data = _shown_data();
	ERR_FAIL_COND(data.is_null());

	Vector<String> missing_node_paths;

	for (int i = 0; i < data->get_user_count(); i++) {
		NodePath user_path = data->get_user_path(i);
		Node *node = get_node_or_null(user_path);
		if (!node) {
			missing_node_paths.push_back(String(user_path));
			continue;
		}
		int instance_idx = data->get_user_sub_instance(i);
		if (instance_idx >= 0) {
			RID instance_id = node->call("get_bake_mesh_instance", instance_idx);
			if (instance_id.is_valid()) {
				RS::get_singleton()->instance_geometry_set_lightmap(instance_id, get_instance(), data->get_user_lightmap_uv_scale(i), data->get_user_lightmap_slice_index(i));
			}
		} else {
			VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(node);
			ERR_CONTINUE(!vi);
			RS::get_singleton()->instance_geometry_set_lightmap(vi->get_instance(), get_instance(), data->get_user_lightmap_uv_scale(i), data->get_user_lightmap_slice_index(i));
		}
	}

	if (!missing_node_paths.is_empty()) {
		String missing_paths_text;
		if (missing_node_paths.size() <= 3) {
			missing_paths_text = String(", ").join(missing_node_paths);
		} else {
			missing_paths_text = vformat("%s and %d more", String(", ").join(missing_node_paths.slice(0, 3)), missing_node_paths.size() - 3);
		}
		WARN_PRINT(vformat("%s couldn't find previously baked nodes and needs a rebake (missing nodes: %s).", get_name(), missing_paths_text));
	}
}

void LightmapGI::_clear_lightmaps() {
	const Ref<LightmapGIData> data = _shown_data();
	ERR_FAIL_COND(data.is_null());
	for (int i = 0; i < data->get_user_count(); i++) {
		Node *node = get_node_or_null(data->get_user_path(i));
		if (!node) {
			continue;
		}
		int instance_idx = data->get_user_sub_instance(i);
		if (instance_idx >= 0) {
			RID instance_id = node->call("get_bake_mesh_instance", instance_idx);
			if (instance_id.is_valid()) {
				RS::get_singleton()->instance_geometry_set_lightmap(instance_id, RID(), Rect2(), 0);
			}
		} else {
			VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(node);
			ERR_CONTINUE(!vi);
			RS::get_singleton()->instance_geometry_set_lightmap(vi->get_instance(), RID(), Rect2(), 0);
		}
	}
}

Ref<LightmapGIData> LightmapGI::_shown_data() const {
	return preview_data.is_valid() ? preview_data : light_data;
}

void LightmapGI::set_bake_preview(const Ref<LightmapGIData> &p_data) {
	if (_shown_data().is_valid() && is_inside_tree()) {
		_clear_lightmaps();
	}
	preview_data = p_data;
	const Ref<LightmapGIData> shown = _shown_data();
	set_base(shown.is_valid() ? shown->get_rid() : RID());
	if (shown.is_valid()) {
		if (is_inside_tree()) {
			_assign_lightmaps();
		}
		shown->update_shadowmask_mode(shadowmask_mode);
		shown->update_specular_intensity(specular_intensity);
	}
	update_gizmos();
}

bool LightmapGI::has_bake_preview() const {
	return preview_data.is_valid();
}

void LightmapGI::_show_bake_preview(const Ref<Lightmapper> &p_lightmapper, bool p_directional, bool p_supersampling, float p_supersampling_factor) {
	// Shows the result of a quick bake pass in the viewport. The data lives only in memory and is not the node's
	// light_data, so saving the scene during a bake never stores it. The final bake replaces it.
	Vector<Ref<Image>> images;
	images.resize(p_lightmapper->get_bake_texture_count());
	if (images.is_empty()) {
		return;
	}
	for (int i = 0; i < images.size(); i++) {
		Ref<Image> img;
		img.instantiate();
		img->copy_from(p_lightmapper->get_bake_texture(i));
		if (p_supersampling) {
			img->resize(img->get_width() / p_supersampling_factor, img->get_height() / p_supersampling_factor, Image::INTERPOLATE_TRILINEAR);
		}
		images.set(i, img);
	}

	const int slice_pixels = images[0]->get_width() * images[0]->get_height();
	const int slices_per_texture = MAX(1, int(Image::MAX_PIXELS / slice_pixels));
	TypedArray<TextureLayered> textures;
	for (int first = 0; first < images.size(); first += slices_per_texture) {
		Ref<Texture2DArray> t;
		t.instantiate();
		t->create_from_images(images.slice(first, MIN(first + slices_per_texture, images.size())));
		textures.push_back(t);
	}

	Ref<LightmapGIData> data;
	data.instantiate();
	data->set_lightmap_textures(textures);
	data->set_uses_spherical_harmonics(p_directional);
	data->_set_uses_packed_directional(p_directional);
	for (int i = 0; i < p_lightmapper->get_bake_mesh_count(); i++) {
		Dictionary d = p_lightmapper->get_bake_mesh_userdata(i);
		NodePath np = d["path"];
		const int32_t subindex = d.has("subindex") ? int32_t(d["subindex"]) : -1;
		data->add_user(np, p_lightmapper->get_bake_mesh_uv_scale(i), p_lightmapper->get_bake_mesh_texture_slice(i), subindex);
	}
	set_bake_preview(data);
	print_verbose(vformat("LightmapGI: preview shown (%d layers, %d users) at %d ms", images.size(), data->get_user_count(), int(OS::get_singleton()->get_ticks_msec())));
}

void LightmapGI::set_light_data(const Ref<LightmapGIData> &p_data) {
	if (preview_data.is_valid()) {
		set_bake_preview(Ref<LightmapGIData>());
	}
	if (light_data.is_valid()) {
		if (is_inside_tree()) {
			_clear_lightmaps();
		}
		set_base(RID());
	}
	light_data = p_data;

	if (light_data.is_valid()) {
		set_base(light_data->get_rid());
		if (is_inside_tree()) {
			_assign_lightmaps();
		}
		light_data->update_shadowmask_mode(shadowmask_mode);
		light_data->update_specular_intensity(specular_intensity);
	}

	update_gizmos();
}

Ref<LightmapGIData> LightmapGI::get_light_data() const {
	return light_data;
}

void LightmapGI::set_bake_quality(BakeQuality p_quality) {
	bake_quality = p_quality;
}

LightmapGI::BakeQuality LightmapGI::get_bake_quality() const {
	return bake_quality;
}

AABB LightmapGI::get_aabb() const {
	return AABB();
}

void LightmapGI::set_use_denoiser(bool p_enable) {
	use_denoiser = p_enable;
	notify_property_list_changed();
}

bool LightmapGI::is_using_denoiser() const {
	return use_denoiser;
}

void LightmapGI::set_denoiser_strength(float p_denoiser_strength) {
	denoiser_strength = p_denoiser_strength;
}

float LightmapGI::get_denoiser_strength() const {
	return denoiser_strength;
}

void LightmapGI::set_denoiser_range(int p_denoiser_range) {
	denoiser_range = p_denoiser_range;
}

int LightmapGI::get_denoiser_range() const {
	return denoiser_range;
}

void LightmapGI::set_directional(bool p_enable) {
	directional = p_enable;

	notify_property_list_changed();
}

bool LightmapGI::is_directional() const {
	return directional;
}

void LightmapGI::set_shadowmask_mode(LightmapGIData::ShadowmaskMode p_mode) {
	shadowmask_mode = p_mode;
	if (light_data.is_valid()) {
		light_data->update_shadowmask_mode(p_mode);
	}

	update_configuration_warnings();
}

LightmapGIData::ShadowmaskMode LightmapGI::get_shadowmask_mode() const {
	return shadowmask_mode;
}

void LightmapGI::set_use_texture_for_bounces(bool p_enable) {
	use_texture_for_bounces = p_enable;
}

bool LightmapGI::is_using_texture_for_bounces() const {
	return use_texture_for_bounces;
}

void LightmapGI::set_interior(bool p_enable) {
	interior = p_enable;
}

bool LightmapGI::is_interior() const {
	return interior;
}

void LightmapGI::set_environment_mode(EnvironmentMode p_mode) {
	environment_mode = p_mode;
	notify_property_list_changed();
}

LightmapGI::EnvironmentMode LightmapGI::get_environment_mode() const {
	return environment_mode;
}

void LightmapGI::set_environment_custom_sky(const Ref<Sky> &p_sky) {
	environment_custom_sky = p_sky;
}

Ref<Sky> LightmapGI::get_environment_custom_sky() const {
	return environment_custom_sky;
}

void LightmapGI::set_environment_custom_color(const Color &p_color) {
	environment_custom_color = p_color;
}

Color LightmapGI::get_environment_custom_color() const {
	return environment_custom_color;
}

void LightmapGI::set_environment_custom_energy(float p_energy) {
	environment_custom_energy = p_energy;
}

float LightmapGI::get_environment_custom_energy() const {
	return environment_custom_energy;
}

void LightmapGI::set_bounces(int p_bounces) {
	ERR_FAIL_COND(p_bounces < 0 || p_bounces > 16);
	bounces = p_bounces;
}

int LightmapGI::get_bounces() const {
	return bounces;
}

void LightmapGI::set_bounce_indirect_energy(float p_indirect_energy) {
	ERR_FAIL_COND(p_indirect_energy < 0.0);
	bounce_indirect_energy = p_indirect_energy;
}

float LightmapGI::get_bounce_indirect_energy() const {
	return bounce_indirect_energy;
}

void LightmapGI::set_bias(float p_bias) {
	ERR_FAIL_COND(p_bias < 0.00001);
	bias = p_bias;
}

float LightmapGI::get_bias() const {
	return bias;
}

void LightmapGI::set_texel_scale(float p_multiplier) {
	ERR_FAIL_COND(p_multiplier < (0.01 - CMP_EPSILON));
	texel_scale = p_multiplier;
}

float LightmapGI::get_texel_scale() const {
	return texel_scale;
}

void LightmapGI::set_max_texture_size(int p_size) {
	ERR_FAIL_COND_MSG(p_size < 2048, vformat("The LightmapGI maximum texture size supplied (%d) is too small. The minimum allowed value is 2048.", p_size));
	ERR_FAIL_COND_MSG(p_size > 16384, vformat("The LightmapGI maximum texture size supplied (%d) is too large. The maximum allowed value is 16384.", p_size));
	max_texture_size = p_size;
}

int LightmapGI::get_max_texture_size() const {
	return max_texture_size;
}

void LightmapGI::set_supersampling_enabled(bool p_enable) {
	supersampling_enabled = p_enable;

	notify_property_list_changed();
}

bool LightmapGI::is_supersampling_enabled() const {
	return supersampling_enabled;
}

void LightmapGI::set_supersampling_factor(float p_factor) {
	ERR_FAIL_COND(p_factor < 1);

	supersampling_factor = p_factor;
}

float LightmapGI::get_supersampling_factor() const {
	return supersampling_factor;
}

void LightmapGI::set_generate_probes(GenerateProbes p_generate_probes) {
	gen_probes = p_generate_probes;
}

LightmapGI::GenerateProbes LightmapGI::get_generate_probes() const {
	return gen_probes;
}

void LightmapGI::set_camera_attributes(const Ref<CameraAttributes> &p_camera_attributes) {
	camera_attributes = p_camera_attributes;
}

Ref<CameraAttributes> LightmapGI::get_camera_attributes() const {
	return camera_attributes;
}

float LightmapGI::get_specular_intensity() const {
	return specular_intensity;
}

void LightmapGI::set_specular_intensity(float p_strength) {
	specular_intensity = p_strength;

	if (light_data.is_valid()) {
		light_data->update_specular_intensity(p_strength);
	}
}

PackedStringArray LightmapGI::get_configuration_warnings() const {
	PackedStringArray warnings = VisualInstance3D::get_configuration_warnings();

#ifdef MODULE_LIGHTMAPPER_RD_ENABLED
	if (!DisplayServer::get_singleton()->can_create_rendering_device()) {
		warnings.push_back(vformat(RTR("Lightmaps can only be baked from a GPU that supports the RenderingDevice backends.\nYour GPU (%s) does not support RenderingDevice, as it does not support Vulkan, Direct3D 12, or Metal.\nLightmap baking will not be available on this device, although rendering existing baked lightmaps will work."), RenderingServer::get_singleton()->get_video_adapter_name()));
		return warnings;
	}

	if (shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && light_data.is_valid() && !light_data->has_shadowmask_textures()) {
		warnings.push_back(RTR("The lightmap has no baked shadowmask textures. Please rebake with the Shadowmask Mode set to anything other than None."));
	}

#elif defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	warnings.push_back(vformat(RTR("Lightmaps cannot be baked on %s. Rendering existing baked lightmaps will still work."), OS::get_singleton()->get_name()));
#else
	warnings.push_back(RTR("Lightmaps cannot be baked, as the `lightmapper_rd` module was disabled at compile-time. Rendering existing baked lightmaps will still work."));
#endif

	return warnings;
}

void LightmapGI::_validate_property(PropertyInfo &p_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (p_property.name == "supersampling_factor") {
		if (!supersampling_enabled) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (p_property.name == "environment_custom_sky") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_SKY) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (p_property.name == "environment_custom_color") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_COLOR) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (p_property.name == "environment_custom_energy") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_COLOR && environment_mode != ENVIRONMENT_MODE_CUSTOM_SKY) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (p_property.name == "denoiser_strength") {
		if (!use_denoiser) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (p_property.name == "denoiser_range") {
		if (!use_denoiser) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
	if (p_property.name == "specular_intensity") {
		if (!directional) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void LightmapGI::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_light_data", "data"), &LightmapGI::set_light_data);
	ClassDB::bind_method(D_METHOD("get_light_data"), &LightmapGI::get_light_data);

	ClassDB::bind_method(D_METHOD("set_bake_quality", "bake_quality"), &LightmapGI::set_bake_quality);
	ClassDB::bind_method(D_METHOD("get_bake_quality"), &LightmapGI::get_bake_quality);

	ClassDB::bind_method(D_METHOD("set_bounces", "bounces"), &LightmapGI::set_bounces);
	ClassDB::bind_method(D_METHOD("get_bounces"), &LightmapGI::get_bounces);

	ClassDB::bind_method(D_METHOD("set_bounce_indirect_energy", "bounce_indirect_energy"), &LightmapGI::set_bounce_indirect_energy);
	ClassDB::bind_method(D_METHOD("get_bounce_indirect_energy"), &LightmapGI::get_bounce_indirect_energy);

	ClassDB::bind_method(D_METHOD("set_generate_probes", "subdivision"), &LightmapGI::set_generate_probes);
	ClassDB::bind_method(D_METHOD("get_generate_probes"), &LightmapGI::get_generate_probes);

	ClassDB::bind_method(D_METHOD("set_bias", "bias"), &LightmapGI::set_bias);
	ClassDB::bind_method(D_METHOD("get_bias"), &LightmapGI::get_bias);

	ClassDB::bind_method(D_METHOD("set_environment_mode", "mode"), &LightmapGI::set_environment_mode);
	ClassDB::bind_method(D_METHOD("get_environment_mode"), &LightmapGI::get_environment_mode);

	ClassDB::bind_method(D_METHOD("set_environment_custom_sky", "sky"), &LightmapGI::set_environment_custom_sky);
	ClassDB::bind_method(D_METHOD("get_environment_custom_sky"), &LightmapGI::get_environment_custom_sky);

	ClassDB::bind_method(D_METHOD("set_environment_custom_color", "color"), &LightmapGI::set_environment_custom_color);
	ClassDB::bind_method(D_METHOD("get_environment_custom_color"), &LightmapGI::get_environment_custom_color);

	ClassDB::bind_method(D_METHOD("set_environment_custom_energy", "energy"), &LightmapGI::set_environment_custom_energy);
	ClassDB::bind_method(D_METHOD("get_environment_custom_energy"), &LightmapGI::get_environment_custom_energy);

	ClassDB::bind_method(D_METHOD("set_texel_scale", "texel_scale"), &LightmapGI::set_texel_scale);
	ClassDB::bind_method(D_METHOD("get_texel_scale"), &LightmapGI::get_texel_scale);

	ClassDB::bind_method(D_METHOD("set_max_texture_size", "max_texture_size"), &LightmapGI::set_max_texture_size);
	ClassDB::bind_method(D_METHOD("get_max_texture_size"), &LightmapGI::get_max_texture_size);

	ClassDB::bind_method(D_METHOD("set_supersampling_enabled", "enable"), &LightmapGI::set_supersampling_enabled);
	ClassDB::bind_method(D_METHOD("is_supersampling_enabled"), &LightmapGI::is_supersampling_enabled);

	ClassDB::bind_method(D_METHOD("set_supersampling_factor", "factor"), &LightmapGI::set_supersampling_factor);
	ClassDB::bind_method(D_METHOD("get_supersampling_factor"), &LightmapGI::get_supersampling_factor);

	ClassDB::bind_method(D_METHOD("set_use_denoiser", "use_denoiser"), &LightmapGI::set_use_denoiser);
	ClassDB::bind_method(D_METHOD("is_using_denoiser"), &LightmapGI::is_using_denoiser);

	ClassDB::bind_method(D_METHOD("set_denoiser_strength", "denoiser_strength"), &LightmapGI::set_denoiser_strength);
	ClassDB::bind_method(D_METHOD("get_denoiser_strength"), &LightmapGI::get_denoiser_strength);

	ClassDB::bind_method(D_METHOD("set_denoiser_range", "denoiser_range"), &LightmapGI::set_denoiser_range);
	ClassDB::bind_method(D_METHOD("get_denoiser_range"), &LightmapGI::get_denoiser_range);

	ClassDB::bind_method(D_METHOD("set_interior", "enable"), &LightmapGI::set_interior);
	ClassDB::bind_method(D_METHOD("is_interior"), &LightmapGI::is_interior);

	ClassDB::bind_method(D_METHOD("set_directional", "directional"), &LightmapGI::set_directional);
	ClassDB::bind_method(D_METHOD("is_directional"), &LightmapGI::is_directional);

	ClassDB::bind_method(D_METHOD("set_shadowmask_mode", "mode"), &LightmapGI::set_shadowmask_mode);
	ClassDB::bind_method(D_METHOD("get_shadowmask_mode"), &LightmapGI::get_shadowmask_mode);

	ClassDB::bind_method(D_METHOD("set_use_texture_for_bounces", "use_texture_for_bounces"), &LightmapGI::set_use_texture_for_bounces);
	ClassDB::bind_method(D_METHOD("is_using_texture_for_bounces"), &LightmapGI::is_using_texture_for_bounces);

	ClassDB::bind_method(D_METHOD("set_camera_attributes", "camera_attributes"), &LightmapGI::set_camera_attributes);
	ClassDB::bind_method(D_METHOD("get_camera_attributes"), &LightmapGI::get_camera_attributes);

	ClassDB::bind_method(D_METHOD("set_specular_intensity", "specular_intensity"), &LightmapGI::set_specular_intensity);
	ClassDB::bind_method(D_METHOD("get_specular_intensity"), &LightmapGI::get_specular_intensity);

	//	ClassDB::bind_method(D_METHOD("bake", "from_node"), &LightmapGI::bake, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("bake_to_file", "from_node", "image_data_path"), &LightmapGI::bake_to_file);
	ClassDB::bind_method(D_METHOD("get_last_bake_stats"), &LightmapGI::get_last_bake_stats);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra"), "set_bake_quality", "get_bake_quality");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "supersampling"), "set_supersampling_enabled", "is_supersampling_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "supersampling_factor", PROPERTY_HINT_RANGE, "1,8,1"), "set_supersampling_factor", "get_supersampling_factor");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bounces", PROPERTY_HINT_RANGE, "0,6,1,or_greater"), "set_bounces", "get_bounces");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bounce_indirect_energy", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_bounce_indirect_energy", "get_bounce_indirect_energy");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "directional"), "set_directional", "is_directional");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "specular_intensity", PROPERTY_HINT_RANGE, "0,10,0.01"), "set_specular_intensity", "get_specular_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadowmask_mode", PROPERTY_HINT_ENUM, "None,Replace,Overlay"), "set_shadowmask_mode", "get_shadowmask_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_texture_for_bounces"), "set_use_texture_for_bounces", "is_using_texture_for_bounces");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "interior"), "set_interior", "is_interior");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_denoiser"), "set_use_denoiser", "is_using_denoiser");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "denoiser_strength", PROPERTY_HINT_RANGE, "0.001,0.2,0.001,or_greater"), "set_denoiser_strength", "get_denoiser_strength");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "denoiser_range", PROPERTY_HINT_RANGE, "1,20"), "set_denoiser_range", "get_denoiser_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bias", PROPERTY_HINT_RANGE, "0.00001,0.1,0.00001,or_greater"), "set_bias", "get_bias");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "texel_scale", PROPERTY_HINT_RANGE, "0.01,100.0,0.01"), "set_texel_scale", "get_texel_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_texture_size", PROPERTY_HINT_RANGE, "2048,16384,1"), "set_max_texture_size", "get_max_texture_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "generate_probes_subdiv", PROPERTY_HINT_ENUM, "Disabled,4,8,16,32"), "set_generate_probes", "get_generate_probes");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "camera_attributes", PROPERTY_HINT_RESOURCE_TYPE, "CameraAttributesPractical,CameraAttributesPhysical"), "set_camera_attributes", "get_camera_attributes");

	ADD_GROUP("Environment", "environment_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "environment_mode", PROPERTY_HINT_ENUM, "Disabled,Scene,Custom Sky,Custom Color"), "set_environment_mode", "get_environment_mode");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "environment_custom_sky", PROPERTY_HINT_RESOURCE_TYPE, Sky::get_class_static()), "set_environment_custom_sky", "get_environment_custom_sky");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "environment_custom_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_environment_custom_color", "get_environment_custom_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "environment_custom_energy", PROPERTY_HINT_RANGE, "0,64,0.01"), "set_environment_custom_energy", "get_environment_custom_energy");

	ADD_GROUP("Data", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "light_data", PROPERTY_HINT_RESOURCE_TYPE, LightmapGIData::get_class_static()), "set_light_data", "get_light_data");

	BIND_ENUM_CONSTANT(BAKE_QUALITY_LOW);
	BIND_ENUM_CONSTANT(BAKE_QUALITY_MEDIUM);
	BIND_ENUM_CONSTANT(BAKE_QUALITY_HIGH);
	BIND_ENUM_CONSTANT(BAKE_QUALITY_ULTRA);

	BIND_ENUM_CONSTANT(GENERATE_PROBES_DISABLED);
	BIND_ENUM_CONSTANT(GENERATE_PROBES_SUBDIV_4);
	BIND_ENUM_CONSTANT(GENERATE_PROBES_SUBDIV_8);
	BIND_ENUM_CONSTANT(GENERATE_PROBES_SUBDIV_16);
	BIND_ENUM_CONSTANT(GENERATE_PROBES_SUBDIV_32);

	BIND_ENUM_CONSTANT(BAKE_ERROR_OK);
	BIND_ENUM_CONSTANT(BAKE_ERROR_NO_SCENE_ROOT);
	BIND_ENUM_CONSTANT(BAKE_ERROR_FOREIGN_DATA);
	BIND_ENUM_CONSTANT(BAKE_ERROR_NO_LIGHTMAPPER);
	BIND_ENUM_CONSTANT(BAKE_ERROR_NO_SAVE_PATH);
	BIND_ENUM_CONSTANT(BAKE_ERROR_NO_MESHES);
	BIND_ENUM_CONSTANT(BAKE_ERROR_MESHES_INVALID);
	BIND_ENUM_CONSTANT(BAKE_ERROR_CANT_CREATE_IMAGE);
	BIND_ENUM_CONSTANT(BAKE_ERROR_USER_ABORTED);
	BIND_ENUM_CONSTANT(BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL);
	BIND_ENUM_CONSTANT(BAKE_ERROR_LIGHTMAP_TOO_SMALL);
	BIND_ENUM_CONSTANT(BAKE_ERROR_ATLAS_TOO_SMALL);
	BIND_ENUM_CONSTANT(BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT);

	BIND_ENUM_CONSTANT(ENVIRONMENT_MODE_DISABLED);
	BIND_ENUM_CONSTANT(ENVIRONMENT_MODE_SCENE);
	BIND_ENUM_CONSTANT(ENVIRONMENT_MODE_CUSTOM_SKY);
	BIND_ENUM_CONSTANT(ENVIRONMENT_MODE_CUSTOM_COLOR);
}

LightmapGI::LightmapGI() {
}
