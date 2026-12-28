/**************************************************************************/
/*  post_process_compositor.h                                             */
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

#include "post_process_profile.h"

#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "scene/resources/compositor.h"

class PostProcessShaderState;
class UniformSetCacheRD;

// Applies the built-in post-processing effects with one compute pass on the 3D renderer's colour buffer.
// Internal: PostProcess creates one per camera and feeds it the blended profile every frame.
class PostProcessCompositorEffect : public CompositorEffect {
	GDCLASS(PostProcessCompositorEffect, CompositorEffect);

	enum Flags {
		FLAG_VIGNETTE = 1 << 0,
		FLAG_CHROMATIC_ABERRATION = 1 << 1,
		FLAG_FILM_GRAIN = 1 << 2,
	};

	// Matches the push constant of post_process.glsl.
	struct Params {
		int32_t size[2] = { 0, 0 };
		uint32_t frame = 0;
		uint32_t flags = 0;
		float vignette[4] = { 0, 0, 0, 0 };
		float vignette_color[4] = { 0, 0, 0, 0 };
		float chromatic_aberration[4] = { 0, 0, 0, 0 };
		float film_grain[4] = { 0, 0, 0, 0 };
		float scale[4] = { 1, 1, 0, 0 }; // Colour buffer to real colour, and back. See the luminance multiplier.
	};

	// Matches the push constant of post_process_exposure.glsl.
	struct ExposureParams {
		int32_t size[2] = { 0, 0 };
		int32_t src_size[2] = { 0, 0 };
		float a[4] = { 0, 0, 0, 0 };
		float scale[4] = { 1, 1, 0, 0 }; // Colour buffer to real colour, and back (Mobile stores the colour scaled down), dither, frame.
		float extra[4] = { 0, 0, 0, 0 };
	};

	struct LocalExposure {
		bool enabled = false;
		float shadows = 0.0f;
		float highlights = 0.0f;
		float max_stops = 0.0f;
		float intensity = 0.0f;
		float blur_radius = 0.0f;
		float edge_preserve = 0.0f;
	};

public:
	// One user-made post_process shader, run after the built-in effects in the order given.
	struct CustomPass {
		RID material;
		float intensity = 1.0f;
	};

private:
	// Matches PassData in post_process_custom.glsl.
	struct PassData {
		float inv_projection[16];
		float inv_view[16];
		float size[2];
		float pixel_size[2];
		float time;
		float intensity;
		float source_scale; // Colour buffer to real colour.
		float dest_scale; // Real colour to colour buffer.
	};

	Mutex mutex; // The profile is set on the main thread and read on the render thread.
	Params params;
	LocalExposure local_exposure;
	Vector<CustomPass> custom_passes;
	LocalVector<RID> pass_buffers; // Render thread. One uniform buffer per pass and view.

	static void _free_buffers(const Array &p_buffers);
	bool warned_unsupported = false;

	void _run_exposure(PostProcessShaderState *p_state, UniformSetCacheRD *p_cache, RID p_sampler, RID p_source, RID p_dest, RID p_map_a, RID p_map_b, RID p_map_raw, RID p_reference, const Size2i &p_size, const LocalExposure &p_exposure, float p_luminance_multiplier, float p_dither, uint32_t p_frame);
	void _render(int p_effect_callback_type, const RenderData *p_render_data);

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	// Takes over the values of a blended profile. Returns true if any effect is visible.
	bool set_profile(const Ref<PostProcessProfile> &p_profile);
	// The user-made shaders, in the order they are applied. Returns true if there is anything to run.
	bool set_custom_passes(const Vector<CustomPass> &p_passes);
	~PostProcessCompositorEffect();

	PostProcessCompositorEffect();
};
