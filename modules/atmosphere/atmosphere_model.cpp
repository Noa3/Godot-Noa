/**************************************************************************/
/*  atmosphere_model.cpp                                                  */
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

#include "atmosphere_model.h"

#include "core/math/math_funcs.h"

AtmosphereModel::Medium AtmosphereModel::sample_medium(float p_height) const {
	const float h = MAX(p_height, 0.0f);
	const float density_rayleigh = Math::exp(-h / rayleigh_scale_height);
	const float density_mie = Math::exp(-h / mie_scale_height);
	const float density_ozone = MAX(0.0f, 1.0f - Math::abs(h - ozone_center_height) / ozone_half_width);

	Medium m;
	m.scattering_rayleigh = rayleigh_scattering * density_rayleigh;
	m.scattering_mie = mie_scattering * density_mie;
	m.scattering = m.scattering_rayleigh + Vector3(1, 1, 1) * m.scattering_mie;
	m.extinction = m.scattering + Vector3(1, 1, 1) * (mie_absorption * density_mie) + ozone_absorption * density_ozone;
	return m;
}

float AtmosphereModel::distance_to_top(float p_r, float p_mu) const {
	const float discriminant = p_r * p_r * (p_mu * p_mu - 1.0f) + top_radius * top_radius;
	return MAX(0.0f, -p_r * p_mu + Math::sqrt(MAX(discriminant, 0.0f)));
}

float AtmosphereModel::distance_to_ground(float p_r, float p_mu) const {
	if (p_mu >= 0.0f) {
		return -1.0f;
	}
	const float discriminant = p_r * p_r * (p_mu * p_mu - 1.0f) + planet_radius * planet_radius;
	if (discriminant < 0.0f) {
		return -1.0f;
	}
	return -p_r * p_mu - Math::sqrt(discriminant);
}

Vector3 AtmosphereModel::compute_transmittance(float p_r, float p_mu, int p_steps) const {
	const float length = distance_to_top(p_r, p_mu);
	const float ds = length / float(p_steps);
	Vector3 optical_depth;
	for (int i = 0; i < p_steps; i++) {
		const float t = (float(i) + 0.5f) * ds;
		const float r = Math::sqrt(p_r * p_r + t * t + 2.0f * p_r * p_mu * t);
		optical_depth += sample_medium(r - planet_radius).extinction * ds;
	}
	return Vector3(Math::exp(-optical_depth.x), Math::exp(-optical_depth.y), Math::exp(-optical_depth.z));
}

void AtmosphereModel::transmittance_to_uv(float p_r, float p_mu, float &r_u, float &r_v) const {
	const float H = Math::sqrt(MAX(0.0f, top_radius * top_radius - planet_radius * planet_radius));
	const float rho = Math::sqrt(MAX(0.0f, p_r * p_r - planet_radius * planet_radius));
	const float d = distance_to_top(p_r, p_mu);
	const float d_min = top_radius - p_r;
	const float d_max = rho + H;
	r_u = d_max > d_min ? CLAMP((d - d_min) / (d_max - d_min), 0.0f, 1.0f) : 0.0f;
	r_v = H > 0.0f ? CLAMP(rho / H, 0.0f, 1.0f) : 0.0f;
}

void AtmosphereModel::uv_to_transmittance(float p_u, float p_v, float &r_r, float &r_mu) const {
	const float H = Math::sqrt(MAX(0.0f, top_radius * top_radius - planet_radius * planet_radius));
	const float rho = H * p_v;
	r_r = Math::sqrt(rho * rho + planet_radius * planet_radius);
	const float d_min = top_radius - r_r;
	const float d_max = rho + H;
	const float d = d_min + p_u * (d_max - d_min);
	r_mu = d == 0.0f ? 1.0f : (H * H - rho * rho - d * d) / (2.0f * r_r * d);
	r_mu = CLAMP(r_mu, -1.0f, 1.0f);
}

Vector3 AtmosphereModel::LUT::sample(float p_u, float p_v) const {
	if (width <= 0 || height <= 0 || data.size() < uint32_t(width) * uint32_t(height)) {
		return Vector3();
	}
	// A NaN coordinate (for example from a zero or non-finite direction) would turn into an invalid texel index.
	const float u = Math::is_nan(p_u) ? 0.0f : p_u;
	const float v = Math::is_nan(p_v) ? 0.0f : p_v;
	// Texel centers lie at (i + 0.5) / size.
	const float x = CLAMP(u * float(width) - 0.5f, 0.0f, float(width - 1));
	const float y = CLAMP(v * float(height) - 0.5f, 0.0f, float(height - 1));
	const int x0 = int(x);
	const int y0 = int(y);
	const int x1 = MIN(x0 + 1, width - 1);
	const int y1 = MIN(y0 + 1, height - 1);
	const float fx = x - float(x0);
	const float fy = y - float(y0);
	const Vector3 a = get(x0, y0).lerp(get(x1, y0), fx);
	const Vector3 b = get(x0, y1).lerp(get(x1, y1), fx);
	return a.lerp(b, fy);
}

// The tables map their index range onto the full [0, 1] parameter range, so the first and the last texel
// center sit on the edges. This is the "half texel" remap the shader repeats.
static float _texel_to_unit(int p_index, int p_size) {
	return p_size > 1 ? float(p_index) / float(p_size - 1) : 0.0f;
}

void AtmosphereModel::build_transmittance_lut(LUT &r_lut, int p_width, int p_height) const {
	r_lut.width = p_width;
	r_lut.height = p_height;
	r_lut.data.resize(p_width * p_height);
	for (int y = 0; y < p_height; y++) {
		for (int x = 0; x < p_width; x++) {
			float r, mu;
			uv_to_transmittance(_texel_to_unit(x, p_width), _texel_to_unit(y, p_height), r, mu);
			r_lut.data[y * p_width + x] = compute_transmittance(r, mu);
		}
	}
}

Vector3 AtmosphereModel::sun_transmittance(const LUT &p_transmittance, float p_r, float p_mu_sun) const {
	// The sun is hidden when the horizon of the planet is above it.
	const float sin_horizon = planet_radius / MAX(p_r, planet_radius);
	const float cos_horizon = -Math::sqrt(MAX(0.0f, 1.0f - sin_horizon * sin_horizon));
	if (p_mu_sun < cos_horizon) {
		return Vector3();
	}
	float u, v;
	transmittance_to_uv(p_r, p_mu_sun, u, v);
	const float half_u = 0.5f / float(p_transmittance.width);
	const float half_v = 0.5f / float(p_transmittance.height);
	return p_transmittance.sample(half_u + u * (1.0f - 2.0f * half_u), half_v + v * (1.0f - 2.0f * half_v));
}

void AtmosphereModel::build_multi_scattering_lut(LUT &r_lut, const LUT &p_transmittance, int p_width, int p_height, int p_directions, int p_steps) const {
	r_lut.width = p_width;
	r_lut.height = p_height;
	r_lut.data.resize(p_width * p_height);

	// Directions spread evenly over the sphere (Fibonacci spiral).
	LocalVector<Vector3> directions;
	directions.resize(p_directions);
	const float golden_angle = Math::PI * (3.0f - Math::sqrt(5.0f));
	for (int i = 0; i < p_directions; i++) {
		const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(p_directions);
		const float radius = Math::sqrt(MAX(0.0f, 1.0f - y * y));
		const float phi = golden_angle * float(i);
		directions[i] = Vector3(Math::cos(phi) * radius, y, Math::sin(phi) * radius);
	}

	const float isotropic_phase = 1.0f / (4.0f * Math::PI);
	const float sphere_solid_angle = 4.0f * Math::PI;

	for (int y = 0; y < p_height; y++) {
		for (int x = 0; x < p_width; x++) {
			const float mu_sun = 2.0f * _texel_to_unit(x, p_width) - 1.0f;
			const float r = MAX(planet_radius + _texel_to_unit(y, p_height) * (top_radius - planet_radius), planet_radius + 0.01f);
			const Vector3 origin(0, r, 0);
			const Vector3 sun_dir(Math::sqrt(MAX(0.0f, 1.0f - mu_sun * mu_sun)), mu_sun, 0);

			Vector3 in_scattered;
			Vector3 transfer; // Multiple scattering as it would be with unit light everywhere ("f_ms").

			for (int d = 0; d < p_directions; d++) {
				const Vector3 dir = directions[d];
				const float t_top = distance_to_top(r, dir.y);
				const float t_ground = distance_to_ground(r, dir.y);
				const bool hits_ground = t_ground > 0.0f;
				const float t_max = hits_ground ? t_ground : t_top;
				const float ds = t_max / float(p_steps);

				Vector3 throughput(1, 1, 1);
				Vector3 luminance;
				Vector3 transfer_dir;

				for (int s = 0; s < p_steps; s++) {
					const float t = (float(s) + 0.5f) * ds;
					const Vector3 pos = origin + dir * t;
					const float rr = pos.length();
					const Medium m = sample_medium(rr - planet_radius);
					const Vector3 step_transmittance(Math::exp(-m.extinction.x * ds), Math::exp(-m.extinction.y * ds), Math::exp(-m.extinction.z * ds));

					const float mu_sun_here = pos.dot(sun_dir) / rr;
					const Vector3 sun_t = sun_transmittance(p_transmittance, rr, mu_sun_here);

					// Light scattered once towards the start point, then integrated over the step.
					const Vector3 S = sun_t * m.scattering * isotropic_phase;
					const Vector3 S_int = Vector3(
							m.extinction.x > 1e-9f ? (S.x - S.x * step_transmittance.x) / m.extinction.x : S.x * ds,
							m.extinction.y > 1e-9f ? (S.y - S.y * step_transmittance.y) / m.extinction.y : S.y * ds,
							m.extinction.z > 1e-9f ? (S.z - S.z * step_transmittance.z) / m.extinction.z : S.z * ds);
					luminance += throughput * S_int;

					const Vector3 F = m.scattering;
					const Vector3 F_int = Vector3(
							m.extinction.x > 1e-9f ? (F.x - F.x * step_transmittance.x) / m.extinction.x : F.x * ds,
							m.extinction.y > 1e-9f ? (F.y - F.y * step_transmittance.y) / m.extinction.y : F.y * ds,
							m.extinction.z > 1e-9f ? (F.z - F.z * step_transmittance.z) / m.extinction.z : F.z * ds);
					transfer_dir += throughput * F_int;

					throughput *= step_transmittance;
				}

				if (hits_ground) {
					const Vector3 pos = origin + dir * t_ground;
					const Vector3 normal = pos.normalized();
					const float n_dot_l = normal.dot(sun_dir);
					if (n_dot_l > 0.0f) {
						luminance += throughput * sun_transmittance(p_transmittance, planet_radius, n_dot_l) * n_dot_l * ground_albedo / Math::PI;
					}
				}

				in_scattered += luminance * (sphere_solid_angle / float(p_directions));
				transfer += transfer_dir * (sphere_solid_angle / float(p_directions));
			}

			in_scattered *= isotropic_phase;
			transfer *= isotropic_phase;

			// Geometric series over all further scattering orders.
			const Vector3 series(1.0f / (1.0f - MIN(transfer.x, 0.999f)), 1.0f / (1.0f - MIN(transfer.y, 0.999f)), 1.0f / (1.0f - MIN(transfer.z, 0.999f)));
			r_lut.data[y * p_width + x] = in_scattered * series;
		}
	}
}
