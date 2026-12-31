/**************************************************************************/
/*  unity_volume_converter.h                                              */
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

#include "core/string/ustring.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/environment.h"

// Volume profiles of Unity's Universal render pipeline as far as Godot has a counterpart: Bloom becomes glow, Tonemapping the
// tone mapper, Color Adjustments exposure, contrast and saturation, and Motion Blur, Depth of Field, Vignette, Chromatic Aberration
// and Film Grain the overrides of the post_process module (when that module is built in; they go into a PostProcessProfile).
// Without the module Depth of Field becomes the far blur of the camera attributes. The other effects have no counterpart and are
// counted in the import report.
class UnityVolumeConverter {
public:
	// Applies one profile file ("*.asset" with a VolumeProfile) to the environment. Depth of field goes into r_attributes (created
	// when needed) and the post_process effects into r_post_profile (a PostProcessProfile, created on first use). Returns how many
	// effects were applied.
	static int apply_profile(const String &p_profile_path, const Ref<Environment> &p_env, Ref<CameraAttributesPractical> &r_attributes, Ref<Resource> &r_post_profile);
};
