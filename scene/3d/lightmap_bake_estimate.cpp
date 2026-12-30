/**************************************************************************/
/*  lightmap_bake_estimate.cpp                                            */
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

#include "lightmap_bake_estimate.h"

#include "core/config/project_settings.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/3d/lightmap_probe.h"
#include "scene/3d/mesh_instance_3d.h"

int LightmapBakeEstimate::get_ray_count_for_quality(int p_quality) {
	static const char *names[] = {
		"rendering/lightmapping/bake_quality/low_quality_ray_count",
		"rendering/lightmapping/bake_quality/medium_quality_ray_count",
		"rendering/lightmapping/bake_quality/high_quality_ray_count",
		"rendering/lightmapping/bake_quality/ultra_quality_ray_count",
	};
	static const int defaults[] = { 32, 128, 512, 2048 };
	const int q = CLAMP(p_quality, 0, 3);
	ProjectSettings *ps = ProjectSettings::get_singleton();
	int rays = defaults[q];
	if (ps && ps->has_setting(names[q])) {
		rays = ps->get_setting(names[q]);
	}
	// Same clamp as the lightmapper.
	return CLAMP(rays, 16, 8192);
}

bool LightmapBakeEstimate::is_oidn_selected() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	return ps && ps->has_setting("rendering/lightmapping/denoising/denoiser") && int(ps->get_setting("rendering/lightmapping/denoising/denoiser")) == 1;
}

static void _scan_node(const Node *p_node, LightmapBakeEstimate::Scan &r_scan) {
	const MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(p_node);
	if (mi) {
		switch (mi->get_gi_mode()) {
			case GeometryInstance3D::GI_MODE_DISABLED: {
				r_scan.disabled_meshes++;
			} break;
			case GeometryInstance3D::GI_MODE_DYNAMIC: {
				r_scan.dynamic_meshes++;
			} break;
			case GeometryInstance3D::GI_MODE_STATIC: {
				// The same conditions as LightmapGI::_find_meshes_and_lights().
				Ref<Mesh> mesh = mi->get_mesh();
				bool bakeable = false;
				if (mesh.is_valid() && mi->is_visible_in_tree()) {
					bool all_have_uv2_and_normal = true;
					bool surfaces_found = false;
					for (int i = 0; i < mesh->get_surface_count(); i++) {
						if (mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
							continue;
						}
						const uint64_t format = mesh->surface_get_format(i);
						if (!(format & Mesh::ARRAY_FORMAT_TEX_UV2) || !(format & Mesh::ARRAY_FORMAT_NORMAL)) {
							all_have_uv2_and_normal = false;
							break;
						}
						surfaces_found = true;
					}
					bakeable = surfaces_found && all_have_uv2_and_normal;
				}
				if (bakeable) {
					Size2i hint = mesh->get_lightmap_size_hint();
					if (hint == Size2i(0, 0)) {
						hint = Size2i(64, 64); // What the baker uses when a mesh has no hint.
					}
					const double scale = mi->get_lightmap_texel_scale();
					r_scan.baked_meshes++;
					r_scan.base_texels += double(hint.x) * hint.y * scale * scale;
				} else if (mesh.is_valid()) {
					r_scan.meshes_without_uv2++;
				}
			} break;
		}
	}
	const Light3D *light = Object::cast_to<Light3D>(p_node);
	if (light) {
		if (light->get_bake_mode() == Light3D::BAKE_STATIC) {
			r_scan.baked_lights++;
		} else if (light->get_bake_mode() == Light3D::BAKE_DYNAMIC) {
			r_scan.shadowmask_lights++;
		}
	}
	if (Object::cast_to<LightmapProbe>(p_node)) {
		r_scan.probes++;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		const Node *child = p_node->get_child(i);
		if (!child->get_owner()) {
			continue; // Helper nodes are not baked.
		}
		_scan_node(child, r_scan);
	}
}

LightmapBakeEstimate::Scan LightmapBakeEstimate::scan(const Node *p_root) {
	Scan s;
	if (p_root) {
		_scan_node(p_root, s);
	}
	return s;
}

LightmapBakeEstimate::Settings LightmapBakeEstimate::settings_from(const LightmapGI *p_gi) {
	Settings s;
	s.quality = p_gi->get_bake_quality();
	s.ray_count = get_ray_count_for_quality(s.quality);
	s.bounces = p_gi->get_bounces();
	s.directional = p_gi->is_directional();
	s.use_denoiser = p_gi->is_using_denoiser();
	s.denoiser_oidn = is_oidn_selected();
	s.denoiser_range = p_gi->get_denoiser_range();
	s.texel_scale = p_gi->get_texel_scale();
	s.supersampling = p_gi->is_supersampling_enabled() ? p_gi->get_supersampling_factor() : 1.0f;
	s.max_texture_size = p_gi->get_max_texture_size();
	return s;
}

double LightmapBakeEstimate::memory_bytes(double p_atlas_texels, bool p_directional) {
	return p_atlas_texels * (p_directional ? BYTES_PER_TEXEL_DIRECTIONAL : BYTES_PER_TEXEL);
}

double LightmapBakeEstimate::atlas_texels(const Scan &p_scan, const Settings &p_settings) {
	const double f = double(p_settings.texel_scale) * p_settings.supersampling;
	return p_scan.base_texels * f * f;
}

double LightmapBakeEstimate::atlas_texels_packed(const Scan &p_scan, const Settings &p_settings, const Calibration &p_calibration) {
	// Before the first measured bake assume 15 % lost to packing and padding.
	return atlas_texels(p_scan, p_settings) * (p_calibration.atlas_overhead > 0.0 ? p_calibration.atlas_overhead : 1.15);
}

double LightmapBakeEstimate::path_segments(int p_bounces) {
	if (p_bounces <= 0) {
		return 0.0;
	}
	// The baker ends a path early with Russian roulette (lm_compute.glsl, trace_indirect_light): after each
	// bounce a path survives with about the brightness of the surfaces, 0.75 for typical albedo. The expected number
	// of rays per path is then a geometric series that flattens out, not a straight line.
	const double s = 0.75;
	return (1.0 - Math::pow(s, double(p_bounces))) / (1.0 - s);
}

static double _filter_taps(const LightmapBakeEstimate::Settings &p_settings) {
	const double w = 2.0 * p_settings.denoiser_range + 1.0;
	return w * w;
}

LightmapBakeEstimate::Estimate LightmapBakeEstimate::estimate(const Scan &p_scan, const Settings &p_settings, const Calibration &p_calibration) {
	Estimate e;
	e.atlas_texels = atlas_texels_packed(p_scan, p_settings, p_calibration);
	e.memory_bytes = memory_bytes(e.atlas_texels, p_settings.directional);

	e.units_direct = e.atlas_texels * MAX(1, p_scan.baked_lights);
	e.units_indirect = p_settings.bounces > 0 ? e.atlas_texels * p_settings.ray_count * path_segments(p_settings.bounces) : 0.0;
	if (p_settings.use_denoiser) {
		e.units_denoise = e.atlas_texels * (p_settings.denoiser_oidn ? 1.0 : _filter_taps(p_settings));
	}

	e.calibrated = p_calibration.has_direct() && p_calibration.has_indirect();
	if (e.calibrated) {
		e.msec_direct = e.units_direct * p_calibration.ms_direct;
		e.msec_indirect = e.units_indirect * p_calibration.ms_indirect;
		const double den = p_settings.denoiser_oidn ? p_calibration.ms_denoise_oidn : p_calibration.ms_denoise_jnlm;
		e.msec_denoise = e.units_denoise * den;
		e.msec_other = e.atlas_texels * p_calibration.ms_other + p_scan.baked_meshes * p_calibration.ms_per_mesh + p_calibration.ms_fixed;
		e.msec_total = e.msec_direct + e.msec_indirect + e.msec_denoise + e.msec_other;
		e.msec_per_extra_bounce = e.atlas_texels * p_settings.ray_count * (path_segments(p_settings.bounces + 1) - path_segments(p_settings.bounces)) * p_calibration.ms_indirect;
	}
	return e;
}

Dictionary LightmapBakeEstimate::Calibration::to_dictionary() const {
	Dictionary d;
	d["ms_direct"] = ms_direct;
	d["ms_indirect"] = ms_indirect;
	d["ms_denoise_jnlm"] = ms_denoise_jnlm;
	d["ms_denoise_oidn"] = ms_denoise_oidn;
	d["ms_other"] = ms_other;
	d["ms_per_mesh"] = ms_per_mesh;
	d["ms_fixed"] = ms_fixed;
	d["atlas_overhead"] = atlas_overhead;
	return d;
}

LightmapBakeEstimate::Calibration LightmapBakeEstimate::Calibration::from_dictionary(const Dictionary &p_dict) {
	Calibration c;
	c.ms_direct = p_dict.get("ms_direct", 0.0);
	c.ms_indirect = p_dict.get("ms_indirect", 0.0);
	c.ms_denoise_jnlm = p_dict.get("ms_denoise_jnlm", 0.0);
	c.ms_denoise_oidn = p_dict.get("ms_denoise_oidn", 0.0);
	c.ms_other = p_dict.get("ms_other", 0.0);
	c.ms_per_mesh = p_dict.get("ms_per_mesh", 0.0);
	c.ms_fixed = p_dict.get("ms_fixed", 0.0);
	c.atlas_overhead = p_dict.get("atlas_overhead", 0.0);
	return c;
}

// Mixes a new measurement into an old value; an unmeasured (0) side is ignored.
static double _blend(double p_old, double p_new) {
	if (p_new <= 0.0) {
		return p_old;
	}
	if (p_old <= 0.0) {
		return p_new;
	}
	return p_old * 0.4 + p_new * 0.6;
}

LightmapBakeEstimate::Calibration LightmapBakeEstimate::calibrate(const Dictionary &p_stats, const Calibration &p_old, double p_predicted_texels) {
	const double texels = p_stats.get("atlas_texels", 0.0);
	if (texels <= 0.0 || !p_stats.has("phases")) {
		return p_old;
	}
	const int bounces = p_stats.get("bounces", 0);
	const int rays = p_stats.get("ray_count", 0);
	const int lights = MAX(1, int(p_stats.get("baked_light_count", 0)));
	const int range = p_stats.get("denoiser_range", 10);
	const double taps = (2.0 * range + 1.0) * (2.0 * range + 1.0);
	const bool oidn = p_stats.get("denoiser_oidn", false);
	const int meshes = p_stats.get("mesh_count", 0);

	double direct = 0.0, indirect = 0.0, denoise = 0.0, save = 0.0, geometry = 0.0, fixed = 0.0;
	const Array phases = p_stats["phases"];
	for (int i = 0; i < phases.size(); i++) {
		const Dictionary ph = phases[i];
		const String kind = ph.get("kind", "");
		const double ms = ph.get("msec", 0.0);
		if (kind == "direct") {
			direct += ms;
		} else if (kind == "indirect") {
			indirect += ms;
		} else if (kind == "denoise") {
			denoise += ms;
		} else if (kind == "save") {
			save += ms;
		} else if (kind == "geometry") {
			geometry += ms;
		} else if (kind == "other") {
			fixed += ms;
		}
	}

	Calibration c = p_old;
	c.ms_direct = _blend(c.ms_direct, direct / (texels * lights));
	if (bounces > 0 && rays > 0) {
		c.ms_indirect = _blend(c.ms_indirect, indirect / (texels * rays * path_segments(bounces)));
	}
	if (bool(p_stats.get("use_denoiser", false)) && denoise > 0.0) {
		if (oidn) {
			c.ms_denoise_oidn = _blend(c.ms_denoise_oidn, denoise / texels);
		} else {
			c.ms_denoise_jnlm = _blend(c.ms_denoise_jnlm, denoise / (texels * taps));
		}
	}
	c.ms_other = _blend(c.ms_other, save / texels);
	if (meshes > 0) {
		c.ms_per_mesh = _blend(c.ms_per_mesh, geometry / meshes);
	}
	c.ms_fixed = _blend(c.ms_fixed, fixed);
	if (p_predicted_texels > 0.0) {
		c.atlas_overhead = _blend(c.atlas_overhead, CLAMP(texels / p_predicted_texels, 0.5, 8.0));
	}
	return c;
}
