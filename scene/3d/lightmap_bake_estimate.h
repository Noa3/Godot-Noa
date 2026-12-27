/**************************************************************************/
/*  lightmap_bake_estimate.h                                              */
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

#include "core/variant/dictionary.h"

class LightmapGI;
class Node;

// Predicts what a lightmap bake will cost, from the scene and the LightmapGI settings, and learns the
// speed of the machine from the stats of earlier bakes (LightmapGI::get_last_bake_stats()).
//
// Memory is exact for what the lightmapper allocates per atlas texel. Time is a model: every phase has a
// cost unit (texels x lights, texels x rays x bounces, texels x filter taps, texels), and one measured
// bake gives the milliseconds per unit on this machine. Without a measured bake only the relative cost
// is available, never seconds.
class LightmapBakeEstimate {
public:
	struct Scan {
		int baked_meshes = 0; // Static GI mode with UV2 and normals: they take part.
		int meshes_without_uv2 = 0; // Static GI mode, skipped by the baker because UV2 or normals are missing.
		int dynamic_meshes = 0; // GI mode Dynamic.
		int disabled_meshes = 0; // GI mode Disabled.
		int baked_lights = 0; // Light bake mode Static.
		int shadowmask_lights = 0; // Light bake mode Dynamic: used for the shadow mask only.
		int probes = 0;
		double base_texels = 0.0; // Atlas texels at texel scale 1.0 and no supersampling.
	};

	struct Settings {
		int quality = 0; // 0 to 3, LightmapGI::BakeQuality
		int ray_count = 0; // Rays per texel for this quality (project settings).
		int bounces = 3;
		bool directional = false;
		bool use_denoiser = true;
		bool denoiser_oidn = false; // false: JNLM on the GPU.
		int denoiser_range = 10;
		float texel_scale = 1.0f;
		float supersampling = 1.0f; // 1 when supersampling is off.
		int max_texture_size = 16384;
	};

	// The measured speed of this machine, milliseconds per cost unit. 0 means "not measured yet".
	struct Calibration {
		double ms_direct = 0.0; // per texel and baked light
		double ms_indirect = 0.0; // per texel, ray and path segment
		double ms_denoise_jnlm = 0.0; // per texel and filter tap
		double ms_denoise_oidn = 0.0; // per texel
		double ms_other = 0.0; // per texel (readback, saving, import)
		double ms_per_mesh = 0.0; // geometry preparation per mesh
		double ms_fixed = 0.0; // shader compile, acceleration structure, light data: independent of the scene size
		double atlas_overhead = 0.0; // atlas texels the baker really uses / texels predicted from the scene (packing, padding)

		bool has_direct() const { return ms_direct > 0.0; }
		bool has_indirect() const { return ms_indirect > 0.0; }
		Dictionary to_dictionary() const;
		static Calibration from_dictionary(const Dictionary &p_dict);
	};

	struct Estimate {
		double atlas_texels = 0.0;
		double memory_bytes = 0.0;
		bool exceeds_max_texture = false; // One atlas slice is bigger than max_texture_size allows for a single mesh chart set.
		// Cost units of each phase (always available).
		double units_direct = 0.0;
		double units_indirect = 0.0;
		double units_denoise = 0.0;
		// Milliseconds (only filled when calibrated, see the has_* flags).
		bool calibrated = false;
		double msec_direct = 0.0;
		double msec_indirect = 0.0;
		double msec_denoise = 0.0;
		double msec_other = 0.0;
		double msec_total = 0.0;
		// Cost of one more bounce in ms (0 when not calibrated) and as a share of the indirect pass.
		double msec_per_extra_bounce = 0.0;
	};

	static constexpr double BYTES_PER_TEXEL = 76.0;
	static constexpr double BYTES_PER_TEXEL_DIRECTIONAL = 124.0;

	// The ray count the lightmapper uses for a quality level, from the project settings.
	static int get_ray_count_for_quality(int p_quality);
	// True when the project setting rendering/lightmapping/denoising/denoiser selects OIDN.
	static bool is_oidn_selected();
	// Walks the nodes the way LightmapGI does (owned children of p_root).
	static Scan scan(const Node *p_root);
	static Settings settings_from(const LightmapGI *p_gi);

	// Expected number of rays one indirect path needs when it may bounce p_bounces times.
	static double path_segments(int p_bounces);

	static double memory_bytes(double p_atlas_texels, bool p_directional);
	// Texels of the scene at the chosen resolution, before packing.
	static double atlas_texels(const Scan &p_scan, const Settings &p_settings);
	// The same including what the atlas packer wastes (learned from earlier bakes).
	static double atlas_texels_packed(const Scan &p_scan, const Settings &p_settings, const Calibration &p_calibration);
	static Estimate estimate(const Scan &p_scan, const Settings &p_settings, const Calibration &p_calibration);

	// Folds the stats of a finished bake into the calibration. New numbers weigh 60 %, old ones 40 %, so a
	// single odd bake (cold shader cache) does not ruin it. Returns p_old when the stats are unusable.
	// p_predicted_texels is what atlas_texels() said before the bake; it teaches the packing overhead.
	static Calibration calibrate(const Dictionary &p_stats, const Calibration &p_old, double p_predicted_texels = 0.0);
};
