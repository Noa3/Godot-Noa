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

// Blurs what moves while the shutter is open: the camera's own movement and, where the renderer provides motion vectors
// (Forward+), the movement of objects, skinned meshes included. Runs after anti-aliasing and upscaling, before tone
// mapping. Off unless a volume with this override reaches the camera.
class PostProcessMotionBlur : public PostProcessOverride {
	GDCLASS(PostProcessMotionBlur, PostProcessOverride);

public:
	enum Quality {
		QUALITY_AUTOMATIC,
		QUALITY_LOW,
		QUALITY_MEDIUM,
		QUALITY_HIGH,
		QUALITY_ULTRA,
		QUALITY_MAX,
	};

private:
	float shutter_angle = 180.0f;
	float max_blur_length = 0.05f;
	Quality quality = QUALITY_AUTOMATIC;
	bool camera_motion = true;
	bool object_motion = true;

protected:
	static void _bind_methods();

public:
	void set_shutter_angle(float p_shutter_angle);
	float get_shutter_angle() const;
	void set_max_blur_length(float p_max_blur_length);
	float get_max_blur_length() const;
	void set_quality(Quality p_quality);
	Quality get_quality() const;
	void set_camera_motion(bool p_camera_motion);
	bool is_camera_motion() const;
	void set_object_motion(bool p_object_motion);
	bool is_object_motion() const;

	PostProcessMotionBlur();
};

VARIANT_ENUM_CAST(PostProcessMotionBlur::Quality);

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

// Depth of field of the camera, controlled per volume. The blur itself is the renderer's (CameraAttributes); while a volume with this
// override reaches the camera, the camera renders with a copy of its CameraAttributes whose depth of field values are changed.
class PostProcessDepthOfField : public PostProcessOverride {
	GDCLASS(PostProcessDepthOfField, PostProcessOverride);

public:
	enum Mode {
		MODE_PHYSICAL, // Focus distance, focal length and aperture of a real lens.
		MODE_RANGE, // Distances where the blur starts and how fast it grows.
	};

	enum Method {
		METHOD_RENDERER, // The depth of field of the renderer (CameraAttributes).
		METHOD_LAYERED, // A near and a far field gathered separately, a larger radius, true lens sizes.
	};

	// Same numbers as PostProcessMotionBlur::Quality.
	enum Quality {
		QUALITY_AUTOMATIC,
		QUALITY_LOW,
		QUALITY_MEDIUM,
		QUALITY_HIGH,
		QUALITY_ULTRA,
	};

	// What the renderer needs for one setting (see RenderingServer.camera_attributes_set_dof_blur).
	struct Result {
		bool far_enabled = false;
		float far_distance = 0.0f;
		float far_transition = 0.0f; // Negative: the renderer scales the blur like a real lens.
		bool near_enabled = false;
		float near_distance = 0.0f;
		float near_transition = 0.0f;
		float amount = 0.0f;
	};

private:
	Mode mode = MODE_PHYSICAL;
	float focus_distance = 10.0f;
	float focal_length = 50.0f;
	float aperture = 2.8f;
	bool far_enabled = true;
	float far_distance = 10.0f;
	float far_transition = 5.0f;
	bool near_enabled = false;
	float near_distance = 2.0f;
	float near_transition = 1.0f;
	float blur_amount = 0.1f;
	Method method = METHOD_RENDERER;
	float max_blur_radius = 0.025f;
	Quality quality = QUALITY_AUTOMATIC;
	int blade_count = 0;
	float blade_curvature = 0.0f;
	float blade_rotation = 0.0f;
	bool highlight_discs = true;
	float highlight_threshold = 4.0f;
	float highlight_intensity = 1.0f;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_blade_count(int p_count);
	int get_blade_count() const;
	void set_blade_curvature(float p_curvature);
	float get_blade_curvature() const;
	void set_blade_rotation(float p_degrees);
	float get_blade_rotation() const;
	void set_highlight_discs(bool p_enabled);
	bool has_highlight_discs() const;
	void set_highlight_threshold(float p_threshold);
	float get_highlight_threshold() const;
	void set_highlight_intensity(float p_intensity);
	float get_highlight_intensity() const;
	void set_method(Method p_method);
	Method get_method() const;
	void set_max_blur_radius(float p_radius);
	float get_max_blur_radius() const;
	void set_quality(Quality p_quality);
	Quality get_quality() const;
	void set_mode(Mode p_mode);
	Mode get_mode() const;
	void set_focus_distance(float p_distance);
	float get_focus_distance() const;
	void set_focal_length(float p_length);
	float get_focal_length() const;
	void set_aperture(float p_aperture);
	float get_aperture() const;
	void set_far_enabled(bool p_enabled);
	bool is_far_enabled() const;
	void set_far_distance(float p_distance);
	float get_far_distance() const;
	void set_far_transition(float p_distance);
	float get_far_transition() const;
	void set_near_enabled(bool p_enabled);
	bool is_near_enabled() const;
	void set_near_distance(float p_distance);
	float get_near_distance() const;
	void set_near_transition(float p_distance);
	float get_near_transition() const;
	void set_blur_amount(float p_amount);
	float get_blur_amount() const;

	// The values for the renderer. p_intensity scales the blur, p_near and p_far are the camera's clip distances (a far field
	// beyond the far plane or a near field in front of the near plane has nothing to blur).
	static Result compute(Mode p_mode, float p_focus_distance, float p_focal_length, float p_aperture, bool p_far_enabled, float p_far_distance, float p_far_transition, bool p_near_enabled, float p_near_distance, float p_near_transition, float p_blur_amount, float p_intensity, float p_near, float p_far);
	Result get_result(float p_near, float p_far) const;

	PostProcessDepthOfField();
};

VARIANT_ENUM_CAST(PostProcessDepthOfField::Mode);
VARIANT_ENUM_CAST(PostProcessDepthOfField::Method);
VARIANT_ENUM_CAST(PostProcessDepthOfField::Quality);
