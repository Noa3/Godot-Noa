/**************************************************************************/
/*  post_process_overrides.h                                              */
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

#include "core/io/resource.h"

// One effect of a post-processing profile (like a "volume override" in other engines).
// Every override has an on/off switch and an intensity. An intensity of 0 means "no effect".
class PostProcessOverride : public Resource {
	GDCLASS(PostProcessOverride, Resource);

	bool active = true;
	float intensity = 0.0f;

protected:
	static void _bind_methods();

public:
	void set_active(bool p_active);
	bool is_active() const;

	void set_intensity(float p_intensity);
	float get_intensity() const;
};

class PostProcessVignette : public PostProcessOverride {
	GDCLASS(PostProcessVignette, PostProcessOverride);

	float smoothness = 0.4f;
	float roundness = 1.0f;
	Color color = Color(0, 0, 0, 1);

protected:
	static void _bind_methods();

public:
	void set_smoothness(float p_smoothness);
	float get_smoothness() const;
	void set_roundness(float p_roundness);
	float get_roundness() const;
	void set_color(const Color &p_color);
	Color get_color() const;

	PostProcessVignette();
};

class PostProcessChromaticAberration : public PostProcessOverride {
	GDCLASS(PostProcessChromaticAberration, PostProcessOverride);

protected:
	static void _bind_methods();

public:
	PostProcessChromaticAberration();
};

class PostProcessFilmGrain : public PostProcessOverride {
	GDCLASS(PostProcessFilmGrain, PostProcessOverride);

	float size = 1.0f;
	float response = 0.8f;

protected:
	static void _bind_methods();

public:
	void set_size(float p_size);
	float get_size() const;
	void set_response(float p_response);
	float get_response() const;

	PostProcessFilmGrain();
};

// Brightens dark areas and darkens bright ones depending on their surroundings (local tone mapping), so a
// dim interior seen next to a bright exterior keeps its detail. Works on the image before tone mapping.
class PostProcessLocalExposure : public PostProcessOverride {
	GDCLASS(PostProcessLocalExposure, PostProcessOverride);

	float shadows = 0.3f;
	float highlights = 0.3f;
	float max_stops = 2.0f;
	float blur_radius = 0.1f;
	float edge_preserve = 0.6f;

protected:
	static void _bind_methods();

public:
	void set_shadows(float p_shadows);
	float get_shadows() const;
	void set_highlights(float p_highlights);
	float get_highlights() const;
	void set_max_stops(float p_max_stops);
	float get_max_stops() const;
	void set_blur_radius(float p_blur_radius);
	float get_blur_radius() const;
	void set_edge_preserve(float p_edge_preserve);
	float get_edge_preserve() const;

	PostProcessLocalExposure();
};

// Changes the screen-space ambient occlusion of the camera's Environment inside the volume (Forward+ only). The
// calculation stays in the renderer, this only sets the values it uses. Every value is blended from the values of
// the Environment towards the values here by the intensity and the weight of the volume.
class PostProcessAmbientOcclusion : public PostProcessOverride {
	GDCLASS(PostProcessAmbientOcclusion, PostProcessOverride);

public:
	enum Method {
		METHOD_SSAO,
		METHOD_GTAO,
	};

private:
	Method method = METHOD_SSAO;
	float radius = 1.0f;
	float strength = 2.0f;
	float power = 1.5f;
	float direct_light_affect = 0.0f;

protected:
	static void _bind_methods();

public:
	void set_method(Method p_method);
	Method get_method() const;
	void set_radius(float p_radius);
	float get_radius() const;
	void set_strength(float p_strength);
	float get_strength() const;
	void set_power(float p_power);
	float get_power() const;
	void set_direct_light_affect(float p_direct_light_affect);
	float get_direct_light_affect() const;

	PostProcessAmbientOcclusion();
};

VARIANT_ENUM_CAST(PostProcessAmbientOcclusion::Method);

// Light shafts ("god rays") from the sun. A screen-space effect: the pixels that see sky near the sun are smeared
// toward the sun, and everything that stands in the way (trees, buildings, a window frame) casts a shaft. Works
// on the image before tone mapping, so it needs no volumetric fog and costs the same on every light.
class PostProcessGodRays : public PostProcessOverride {
	GDCLASS(PostProcessGodRays, PostProcessOverride);

	float strength = 0.4f;
	Color tint = Color(1.0f, 0.95f, 0.85f);
	float spread = 40.0f;
	float reach = 0.8f;
	float fade_distance = 20.0f;
	int samples = 48;
	bool use_directional_light = true;
	Vector3 sun_direction = Vector3(0.3f, 0.6f, 0.7f);
	bool use_shadow_map = false;
	float shadow_anisotropy = 0.6f;
	float shadow_distance = 100.0f;
	int shadow_samples = 24;
	int shadow_downscale = 2;

protected:
	static void _bind_methods();

public:
	void set_strength(float p_strength);
	float get_strength() const;
	void set_tint(const Color &p_tint);
	Color get_tint() const;
	void set_spread(float p_spread);
	float get_spread() const;
	void set_reach(float p_reach);
	float get_reach() const;
	void set_fade_distance(float p_fade_distance);
	float get_fade_distance() const;
	void set_samples(int p_samples);
	int get_samples() const;
	void set_use_directional_light(bool p_use);
	bool get_use_directional_light() const;
	void set_sun_direction(const Vector3 &p_direction);
	Vector3 get_sun_direction() const;
	void set_use_shadow_map(bool p_use);
	bool get_use_shadow_map() const;
	void set_shadow_anisotropy(float p_anisotropy);
	float get_shadow_anisotropy() const;
	void set_shadow_distance(float p_distance);
	float get_shadow_distance() const;
	void set_shadow_samples(int p_samples);
	int get_shadow_samples() const;
	void set_shadow_downscale(int p_downscale);
	int get_shadow_downscale() const;

	PostProcessGodRays();
};
