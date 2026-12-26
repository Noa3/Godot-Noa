/**************************************************************************/
/*  atmosphere_model.h                                                    */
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

#include "core/math/vector3.h"
#include "core/templates/local_vector.h"

// CPU side of the sky model: the same physical atmosphere that the sky shader marches through, used to
// precompute the two small lookup tables the shader reads (transmittance and multiple scattering).
//
// The model and the parametrisation follow the public papers "Precomputed Atmospheric Scattering"
// (Bruneton and Neyret, 2008) and "A Scalable and Production Ready Sky and Atmosphere Rendering Technique"
// (Hillaire, 2020). All lengths are in kilometers, so the coefficients are per kilometer.
struct AtmosphereModel {
	float planet_radius = 6360.0f;
	float top_radius = 6460.0f; // planet_radius + atmosphere height.

	Vector3 rayleigh_scattering = Vector3(0.005802f, 0.013558f, 0.0331f);
	float rayleigh_scale_height = 8.0f;

	float mie_scattering = 0.003996f;
	float mie_absorption = 0.000444f;
	float mie_scale_height = 1.2f;

	// Ozone only absorbs. Its density is a tent around `ozone_center_height`.
	Vector3 ozone_absorption = Vector3(0.000650f, 0.001881f, 0.000085f);
	float ozone_center_height = 25.0f;
	float ozone_half_width = 15.0f;

	Vector3 ground_albedo = Vector3(0.3f, 0.3f, 0.3f);

	// Scattering and extinction of the air at a height above the ground.
	struct Medium {
		Vector3 scattering_rayleigh;
		float scattering_mie = 0.0f;
		Vector3 scattering; // Rayleigh + Mie.
		Vector3 extinction;
	};
	Medium sample_medium(float p_height) const;

	// Distance from a point at radius `p_r` along a ray with cosine `p_mu` (to the zenith) to the top of the atmosphere.
	float distance_to_top(float p_r, float p_mu) const;
	// Distance to the planet, or a negative value if the ray misses it.
	float distance_to_ground(float p_r, float p_mu) const;

	// Optical transmittance from a point to the top of the atmosphere, integrated directly.
	Vector3 compute_transmittance(float p_r, float p_mu, int p_steps = 48) const;

	// Lookup table coordinates, all in [0, 1], without the half texel offset.
	void transmittance_to_uv(float p_r, float p_mu, float &r_u, float &r_v) const;
	void uv_to_transmittance(float p_u, float p_v, float &r_r, float &r_mu) const;

	struct LUT {
		int width = 0;
		int height = 0;
		LocalVector<Vector3> data;
		Vector3 get(int p_x, int p_y) const { return data[p_y * width + p_x]; }
		// Bilinear lookup with texel centers, p_u and p_v in [0, 1] over the whole table.
		Vector3 sample(float p_u, float p_v) const;
	};

	void build_transmittance_lut(LUT &r_lut, int p_width, int p_height) const;
	// Multiple scattering table, indexed by the cosine of the sun zenith angle and the height.
	// `p_directions` and `p_steps` set the quality of the integration.
	void build_multi_scattering_lut(LUT &r_lut, const LUT &p_transmittance, int p_width, int p_height, int p_directions = 64, int p_steps = 20) const;

	// Transmittance towards the sun from a point at radius `p_r` and sun zenith cosine `p_mu_sun`, from the table.
	// Zero if the planet is in the way.
	Vector3 sun_transmittance(const LUT &p_transmittance, float p_r, float p_mu_sun) const;
};
