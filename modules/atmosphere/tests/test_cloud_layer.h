/**************************************************************************/
/*  test_cloud_layer.h                                                    */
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

#include "../atmosphere_sky_material.h"
#include "../cloud_layer.h"
#include "../cloud_noise.h"

#include "tests/test_macros.h"

namespace TestCloudLayer {

static float mean_cover(const Ref<CloudLayer> &p_layer, float p_elevation_deg) {
	const int n = 48;
	float sum = 0.0f;
	for (int i = 0; i < n; i++) {
		const float az = Math::TAU * float(i) / n;
		const float el = Math::deg_to_rad(p_elevation_deg);
		sum += p_layer->get_cover_in_direction(Vector3(Math::cos(el) * Math::sin(az), Math::sin(el), Math::cos(el) * Math::cos(az)));
	}
	return sum / n;
}

TEST_CASE("[CloudNoise] the textures repeat without a seam and the coverage is spread evenly") {
	const Vector3 uvw(0.31f, 0.62f, 0.17f);
	const Vector4 a = CloudNoise::sample_shape(uvw);
	const Vector4 b = CloudNoise::sample_shape(uvw + Vector3(1, -2, 3));
	CHECK(a.distance_to(b) < 1e-4f);
	CHECK(CloudNoise::sample_coverage(Vector2(0.3f, 0.8f)) == doctest::Approx(CloudNoise::sample_coverage(Vector2(2.3f, -0.2f))).epsilon(1e-4));

	// The coverage texture is equalized: a threshold at 0.7 leaves about 30 % of the area.
	int above = 0;
	const int n = 64;
	float sum = 0.0f;
	for (int y = 0; y < n; y++) {
		for (int x = 0; x < n; x++) {
			const float c = CloudNoise::sample_coverage(Vector2((x + 0.5f) / n, (y + 0.5f) / n));
			sum += c;
			above += c > 0.7f ? 1 : 0;
		}
	}
	CHECK(sum / (n * n) == doctest::Approx(0.5f).epsilon(0.1));
	CHECK(float(above) / (n * n) == doctest::Approx(0.3f).epsilon(0.2));

	// The same noise comes out every time (the clouds of a saved scene must not change between runs).
	CHECK(CloudNoise::sample_shape(Vector3(0.5f, 0.5f, 0.5f)).x == doctest::Approx(CloudNoise::sample_shape(Vector3(0.5f, 0.5f, 0.5f)).x));
	CHECK(CloudNoise::get_shape_texture()->get_width() == CloudNoise::SHAPE_SIZE);
	CHECK(CloudNoise::get_coverage_texture()->get_width() == CloudNoise::COVERAGE_SIZE);
}

TEST_CASE("[CloudLayer] more coverage means more of the sky is covered") {
	Ref<CloudLayer> layer;
	layer.instantiate();
	layer->set_planet(6360.0f, 10.0f);

	layer->set_coverage(0.0f);
	CHECK(mean_cover(layer, 30.0f) < 0.001f);
	float previous = -1.0f;
	for (float coverage : { 0.2f, 0.4f, 0.6f, 0.8f, 1.0f }) {
		layer->set_coverage(coverage);
		const float cover = mean_cover(layer, 30.0f);
		CHECK(cover > previous);
		previous = cover;
	}
	CHECK(previous > 0.95f);

	// Looking down, the ground is in the way.
	CHECK(layer->get_cover_in_direction(Vector3(0, -1, 0)) == 0.0f);
	CHECK(layer->get_cover_in_direction(Vector3(1, -0.1f, 0)) == 0.0f);
}

TEST_CASE("[CloudLayer] a ray that passes the layer is dimmed, others are not") {
	Ref<CloudLayer> layer;
	layer.instantiate();
	layer->set_planet(6360.0f, 10.0f);
	layer->set_coverage(0.5f);
	layer->set_coverage_scale(3.0f);
	layer->set_scale(2.0f);

	float lowest = 1.0f;
	float highest = 0.0f;
	for (int i = 0; i < 400; i++) {
		const Vector3 position(float(i % 20) * 90.0f, 0.0f, float(i / 20) * 90.0f);
		const float t = layer->get_light_transmittance(position, Vector3(0.3f, 0.8f, 0.2f));
		CHECK(t >= 0.0f);
		CHECK(t <= 1.0f);
		lowest = MIN(lowest, t);
		highest = MAX(highest, t);
	}
	CHECK(lowest < 0.1f);
	CHECK(highest > 0.9f);

	// A sun below the horizon never shines through the layer onto the ground.
	CHECK(layer->get_optical_depth(Vector3(), Vector3(0, -1, 0)) == 0.0f);
	// Density 0 is clear sky.
	layer->set_density(0.0f);
	CHECK(layer->get_light_transmittance(Vector3(), Vector3(0, 1, 0)) == 1.0f);
}

TEST_CASE("[CloudLayer] the wind carries the clouds along its direction") {
	Ref<CloudLayer> layer;
	layer.instantiate();
	layer->set_planet(6360.0f, 10.0f);
	layer->set_coverage(0.5f);
	layer->set_coverage_scale(3.0f);
	layer->set_scale(2.0f);
	layer->set_wind_direction(Vector2(1, 0));
	layer->set_wind_speed(10.0f);

	// Heights inside the layer, in meters of the world.
	Vector<Vector3> points;
	for (int i = 0; i < 60; i++) {
		points.push_back(Vector3(float(i) * 173.0f - 4000.0f, 1500.0f + float(i % 7) * 300.0f, float((i * 37) % 50) * 120.0f));
	}
	Vector<float> before;
	float total = 0.0f;
	for (const Vector3 &p : points) {
		before.push_back(layer->get_density_at(p));
		total += before[before.size() - 1];
	}
	CHECK(total > 1.0f); // There is something to move.

	layer->advance(60.0f); // 600 m.
	float max_error = 0.0f;
	float unmoved_error = 0.0f;
	for (int i = 0; i < points.size(); i++) {
		const Vector3 moved = points[i] + Vector3(600.0f, 0, 0);
		max_error = MAX(max_error, Math::abs(layer->get_density_at(moved) - before[i]));
		unmoved_error = MAX(unmoved_error, Math::abs(layer->get_density_at(points[i]) - before[i]));
	}
	CHECK(max_error < 0.01f);
	CHECK(unmoved_error > 0.1f);

	// No wind, no movement.
	layer->set_wind_speed(0.0f);
	const float stay = layer->get_density_at(points[5]);
	layer->advance(100.0f);
	CHECK(layer->get_density_at(points[5]) == doctest::Approx(stay));
}

TEST_CASE("[CloudLayer] the weather boost makes the sky cloudier and darker") {
	Ref<CloudLayer> layer;
	layer.instantiate();
	layer->set_planet(6360.0f, 10.0f);
	layer->set_coverage(0.3f);
	const float clear = mean_cover(layer, 45.0f);
	const Vector4 b0 = layer->get_shader_b();
	layer->set_weather_boost(1.0f);
	CHECK(mean_cover(layer, 45.0f) > clear + 0.2f);
	CHECK(layer->get_shader_b().w < b0.w);
	CHECK(layer->get_shader_a().y > 1.0f);
	layer->set_weather_boost(5.0f);
	CHECK(layer->get_weather_boost() == 1.0f);
}

TEST_CASE("[CloudLayer] quality sets the work the shader does") {
	Ref<CloudLayer> layer;
	layer.instantiate();
	float previous_steps = 0.0f;
	for (int q = CloudLayer::QUALITY_LOW; q <= CloudLayer::QUALITY_ULTRA; q++) {
		layer->set_quality((CloudLayer::Quality)q);
		CHECK(layer->get_shader_c().z > previous_steps);
		previous_steps = layer->get_shader_c().z;
		CHECK(layer->uses_half_resolution() == (q != CloudLayer::QUALITY_ULTRA));
	}
}

TEST_CASE("[AtmosphereSkyMaterial] a sky without clouds keeps its shader, clouds switch to another one") {
	Ref<AtmosphereSkyMaterial> sky;
	sky.instantiate();
	const RID plain = sky->get_shader_rid();

	Ref<CloudLayer> layer;
	layer.instantiate();
	sky->set_clouds(layer);
	const RID half = sky->get_shader_rid();
	CHECK(half != plain);
	layer->set_quality(CloudLayer::QUALITY_ULTRA);
	const RID full = sky->get_shader_rid();
	CHECK(full != half);
	CHECK(full != plain);
	layer->set_quality(CloudLayer::QUALITY_LOW);
	CHECK(sky->get_shader_rid() == half);

	sky->set_clouds(Ref<CloudLayer>());
	CHECK(sky->get_shader_rid() == plain);
}

} // namespace TestCloudLayer
