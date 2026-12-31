/**************************************************************************/
/*  renderer_scene_cull_virtual_shadow.cpp                                */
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

#include "core/config/project_settings.h"
#include "core/math/geometry_3d.h"
#include "servers/rendering/directional_shadow_splits.h"
#include "servers/rendering/renderer_scene_cull.h"
#include "servers/rendering/rendering_server_default.h"

// Godot-Noa: the sun's virtual shadow map on the cull side (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md). The math of
// which pages the camera needs is in VirtualShadowSun; here the scene gets involved: which casters are in a page, and
// whether they changed since the page was drawn.

namespace {

struct VirtualShadowCaster {
	RendererSceneCull::Instance *instance = nullptr;
	RenderGeometryInstance *geometry = nullptr;
	Vector3 min; // Light space.
	Vector3 max;
	uint64_t hash = 0;
};

_FORCE_INLINE_ uint64_t virtual_shadow_mix(uint64_t p_a, uint64_t p_b) {
	uint64_t h = p_a * 0x9E3779B97F4A7C15ULL + p_b;
	h ^= h >> 33;
	h *= 0xFF51AFD7ED558CCDULL;
	h ^= h >> 33;
	h *= 0xC4CEB9FE1A85EC53ULL;
	h ^= h >> 33;
	return h;
}

struct VirtualShadowWork {
	VirtualShadowPages::Page page;
	uint64_t key = 0;
	bool is_new = false;
};

} // namespace

bool RendererSceneCull::_virtual_shadow_plan(Instance *p_light, const Transform3D &p_cam_transform, const Projection &p_cam_projection, bool p_cam_orthogonal, const Size2 &p_render_size, bool p_allowed) {
	if (!p_allowed || p_cam_orthogonal || p_render_size.x < 1.0 || p_render_size.y < 1.0 || !scene_render->is_virtual_shadow_supported() || !GLOBAL_GET_CACHED(bool, "rendering/lights_and_shadows/directional_shadow/virtual/enabled")) {
		return false;
	}

	InstanceLightData *light = static_cast<InstanceLightData *>(p_light->base_data);
	if (!light->virtual_shadow) {
		light->virtual_shadow = memnew(VirtualShadowSun);
	}

	real_t max_distance = p_cam_projection.get_z_far();
	const real_t shadow_max = DirectionalShadowSplits::apply_distance_cap(RSG::light_storage->light_get_param(p_light->base, RSE::LIGHT_PARAM_SHADOW_MAX_DISTANCE), RSG::light_storage->get_directional_shadow_max_distance_cap());
	if (shadow_max > 0) {
		max_distance = MIN(shadow_max, max_distance);
	}
	const real_t z_near = p_cam_projection.get_z_near();
	max_distance = MAX(max_distance, z_near + 0.001);

	VirtualShadowSun::Camera camera;
	camera.transform = p_cam_transform;
	camera.transform.orthonormalize();
	const Vector2 half = p_cam_projection.get_viewport_half_extents();
	camera.z_near = z_near;
	camera.tan_half_x = half.x / z_near;
	camera.tan_half_y = half.y / z_near;
	camera.pixel_angle = MAX(2.0 * camera.tan_half_y / p_render_size.y, 2.0 * camera.tan_half_x / p_render_size.x);

	VirtualShadowSun::Settings settings;
	settings.max_distance = max_distance;
	settings.resolution_bias = GLOBAL_GET_CACHED(float, "rendering/lights_and_shadows/directional_shadow/virtual/resolution_bias");
	settings.depth_16_bits = GLOBAL_GET_CACHED(bool, "rendering/lights_and_shadows/directional_shadow/virtual/16_bits");
	const uint64_t bytes_per_texel = settings.depth_16_bits ? 2 : 4;
	settings.pool_pages = VirtualShadowPages::pages_for_budget(uint64_t(MAX(GLOBAL_GET_CACHED(int, "rendering/lights_and_shadows/directional_shadow/virtual/pool_size_mb"), 1)) * 1024 * 1024, bytes_per_texel);
	settings.pancake = MAX(RSG::light_storage->light_get_param(p_light->base, RSE::LIGHT_PARAM_SHADOW_PANCAKE_SIZE), real_t(10.0));

	Transform3D light_transform = p_light->transform;
	light_transform.orthonormalize();

	settings.depth_marking = GLOBAL_GET_CACHED(bool, "rendering/lights_and_shadows/directional_shadow/virtual/depth_marking");
	VirtualShadowSun::Marks marks;
	if (settings.depth_marking && RSG::light_storage->light_instance_get_virtual_shadow_marks(light->instance, marks.words, marks.level_count, marks.key)) {
		light->virtual_shadow->update(++virtual_shadow_serial, light_transform.basis, camera, settings, &marks);
	} else {
		light->virtual_shadow->update(++virtual_shadow_serial, light_transform.basis, camera, settings);
	}
	return true;
}

void RendererSceneCull::_virtual_shadow_emit(Instance *p_light, uint32_t p_visible_layers, Scenario *p_scenario, bool p_planned, uint32_t &r_max_shadows_used) {
	InstanceLightData *light = static_cast<InstanceLightData *>(p_light->base_data);
	if (!p_planned || !light->virtual_shadow) {
		RSG::light_storage->light_instance_set_virtual_shadow(light->instance, nullptr);
		return;
	}

	VirtualShadowSun &sun = *light->virtual_shadow;
	VirtualShadowPages &pages = sun.get_pages();
	const Basis &basis = sun.get_light_basis();
	const Vector3 x_vec = basis.get_column(0);
	const Vector3 y_vec = basis.get_column(1);
	const Vector3 z_vec = basis.get_column(2);
	const uint32_t caster_mask = RSG::light_storage->light_get_shadow_caster_mask(p_light->base);
	const uint64_t frame = RSG::rasterizer->get_frame_number();
	const int32_t level_count = sun.get_level_count();

	// The pages the screen needs, by level.
	LocalVector<VirtualShadowPages::Page> by_level[VirtualShadowPages::MAX_LEVELS];
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		if (pages.get_physical(page.level, page.x, page.y) != VirtualShadowPages::INVALID_PAGE) {
			by_level[page.level].push_back(page);
		}
	}

	LocalVector<VirtualShadowCaster> level_casters[VirtualShadowPages::MAX_LEVELS];
	LocalVector<VirtualShadowWork> work;
	uint32_t resident_needed = 0;

	for (int32_t level = 0; level < level_count; level++) {
		if (by_level[level].is_empty()) {
			continue;
		}
		resident_needed += by_level[level].size();
		const real_t page_size = pages.get_page_size(level);
		const real_t z_top = sun.get_level_z_top(level);
		const real_t z_bottom = z_top - sun.get_level_zfar(level);

		// One query for all the pages of the level.
		Vector2 bmin(1e30, 1e30);
		Vector2 bmax(-1e30, -1e30);
		for (const VirtualShadowPages::Page &page : by_level[level]) {
			const Vector2 origin = pages.get_page_origin(level, page.x, page.y);
			bmin = bmin.min(origin);
			bmax = bmax.max(origin + Vector2(page_size, page_size));
		}
		Vector<Plane> planes;
		planes.resize(6);
		planes.write[0] = Plane(x_vec, bmax.x);
		planes.write[1] = Plane(-x_vec, -bmin.x);
		planes.write[2] = Plane(y_vec, bmax.y);
		planes.write[3] = Plane(-y_vec, -bmin.y);
		// Casters between the pages and the light count, however far (the page draws them flattened at its near plane).
		planes.write[4] = Plane(z_vec, z_top + 1e6);
		planes.write[5] = Plane(-z_vec, -z_bottom);
		Vector<Vector3> points = Geometry3D::compute_convex_mesh_points(&planes[0], planes.size());

		struct CullConvex {
			PagedArray<Instance *> *result;
			_FORCE_INLINE_ bool operator()(void *p_data) {
				result->push_back((Instance *)p_data);
				return false;
			}
		};
		CullConvex cull_convex;
		instance_shadow_cull_result.clear();
		cull_convex.result = &instance_shadow_cull_result;
		p_scenario->indexers[Scenario::INDEXER_GEOMETRY].convex_query(planes.ptr(), planes.size(), points.ptr(), points.size(), cull_convex);

		LocalVector<VirtualShadowCaster> &casters = level_casters[level];
		for (uint32_t j = 0; j < instance_shadow_cull_result.size(); j++) {
			Instance *instance = instance_shadow_cull_result[j];
			const bool is_inactive_particle = (instance->base_type == RSE::INSTANCE_PARTICLES) && RSG::particles_storage->particles_is_inactive(instance->base);
			if (!instance->visible || instance->cull_hidden_shadows || !((1 << instance->base_type) & RSE::INSTANCE_GEOMETRY_MASK) || !static_cast<InstanceGeometryData *>(instance->base_data)->can_cast_shadows || !(p_visible_layers & instance->layer_mask & caster_mask) || is_inactive_particle) {
				continue;
			}
			InstanceGeometryData *geom = static_cast<InstanceGeometryData *>(instance->base_data);
			VirtualShadowCaster caster;
			caster.instance = instance;
			caster.geometry = geom->geometry_instance;
			// Light space bounds of the world bounds.
			const AABB &aabb = instance->transformed_aabb;
			for (int c = 0; c < 8; c++) {
				const Vector3 corner = basis.xform_inv(aabb.get_endpoint(c));
				if (c == 0) {
					caster.min = corner;
					caster.max = corner;
				} else {
					caster.min = caster.min.min(corner);
					caster.max = caster.max.max(corner);
				}
			}
			// What a caster is made of for the pages: a moving or animated one counts as new every frame.
			caster.hash = _shadow_caster_is_static(instance, geom, frame) ? virtual_shadow_mix(uint64_t(reinterpret_cast<uintptr_t>(instance)), instance->shadow_revision) : virtual_shadow_mix(uint64_t(reinterpret_cast<uintptr_t>(instance)), virtual_shadow_serial);
			casters.push_back(caster);
		}

		const uint64_t level_key = sun.get_level_key(level);
		for (const VirtualShadowPages::Page &page : by_level[level]) {
			const Vector2 origin = pages.get_page_origin(level, page.x, page.y);
			uint64_t key = level_key;
			for (const VirtualShadowCaster &caster : casters) {
				if (caster.max.x < origin.x || caster.min.x > origin.x + page_size || caster.max.y < origin.y || caster.min.y > origin.y + page_size || caster.max.z < z_bottom) {
					continue;
				}
				key += caster.hash;
			}
			if (!pages.is_current(level, page.x, page.y, key)) {
				VirtualShadowWork item;
				item.page = page;
				item.key = key;
				item.is_new = !pages.is_valid(level, page.x, page.y);
				work.push_back(item);
			}
		}
	}

	// New pages first, coarse ones first (a finer page that is missing falls back to them); then the pages whose casters
	// changed, fine ones first (that is where things move).
	struct WorkOrder {
		bool operator()(const VirtualShadowWork &p_a, const VirtualShadowWork &p_b) const {
			if (p_a.is_new != p_b.is_new) {
				return p_a.is_new;
			}
			return p_a.is_new ? p_a.page.level > p_b.page.level : p_a.page.level < p_b.page.level;
		}
	};
	work.sort_custom<WorkOrder>();

	const uint32_t budget = MIN(uint32_t(MAX(GLOBAL_GET_CACHED(int, "rendering/lights_and_shadows/directional_shadow/virtual/max_pages_per_frame"), 1)), uint32_t(MAX_UPDATE_SHADOWS) - MIN(r_max_shadows_used, uint32_t(MAX_UPDATE_SHADOWS)));
	const uint32_t draw_count = MIN(budget, uint32_t(work.size()));
	bool mesh_instances = false;
	uint32_t caster_count = 0;

	for (uint32_t i = 0; i < draw_count; i++) {
		const VirtualShadowWork &item = work[i];
		const int32_t level = item.page.level;
		const real_t page_size = pages.get_page_size(level);
		const real_t z_top = sun.get_level_z_top(level);
		const real_t z_bottom = z_top - sun.get_level_zfar(level);
		const Vector2 origin = pages.get_page_origin(level, item.page.x, item.page.y);
		const Vector2 center = origin + Vector2(page_size, page_size) * 0.5;
		const real_t half = page_size * 0.5;

		RendererSceneRender::RenderShadowData &shadow_data = render_shadow_data[r_max_shadows_used++];
		shadow_data.light = light->instance;
		shadow_data.pass = 0;
		shadow_data.virtual_page = true;
		shadow_data.page_projection.set_orthogonal(-half, half, -half, half, 0, sun.get_level_zfar(level));
		shadow_data.page_transform.basis = basis;
		shadow_data.page_transform.origin = x_vec * center.x + y_vec * center.y + z_vec * z_top;
		shadow_data.page_zfar = float(sun.get_level_zfar(level));
		const Vector2i texel = pages.get_pool_texel(pages.get_physical(level, item.page.x, item.page.y));
		shadow_data.page_rect = Rect2i(texel, Vector2i(VirtualShadowPages::PAGE_TEXELS, VirtualShadowPages::PAGE_TEXELS));

		for (const VirtualShadowCaster &caster : level_casters[level]) {
			if (caster.max.x < origin.x || caster.min.x > origin.x + page_size || caster.max.y < origin.y || caster.min.y > origin.y + page_size || caster.max.z < z_bottom) {
				continue;
			}
			if (caster.instance->mesh_instance.is_valid()) {
				RSG::mesh_storage->mesh_instance_check_for_update(caster.instance->mesh_instance);
				mesh_instances = true;
			}
			shadow_data.instances.push_back(caster.geometry);
			caster_count++;
		}
		pages.mark_rendered(item.page, item.key);
	}
	if (mesh_instances) {
		RSG::mesh_storage->update_mesh_instances();
	}

	RSG::light_storage->light_instance_set_virtual_shadow(light->instance, &sun.finish_frame());

	if (frame % 120 == 0) {
		const VirtualShadowPages::Stats &stats = pages.get_stats();
		print_verbose(vformat("Virtual shadow map: %d levels, %d pages needed (%d without memory), %d of %d pool pages resident, %d pages drawn this frame (%d waiting), %d casters, depth marks %s (%d pages of the view left out).", level_count, resident_needed, stats.failed, stats.resident, stats.pool_pages, draw_count, work.size() - draw_count, caster_count, sun.is_using_marks() ? "used" : "not used", sun.get_marks_filtered()));
	}
}
