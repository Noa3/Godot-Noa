/**************************************************************************/
/*  project_photo_look.cpp                                                */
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

#include "project_photo_look.h"

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"

const char *ProjectPhotoLook::get_environment_file() {
	return "default_env.tres";
}

const char *ProjectPhotoLook::get_environment_setting() {
	return "rendering/environment/defaults/default_environment";
}

HashMap<String, Variant> ProjectPhotoLook::get_settings() {
	HashMap<String, Variant> settings;
	// The level follows the hardware at the start of the game, and steps down by itself if the frame time misses the target
	// (docs/godot-noa/DEVICE_TIERS.md). With the GI ladder from High (new projects), Low and Medium draw no SDFGI.
	settings["rendering/quality/auto_level"] = true;
	settings["rendering/quality/auto_level_step_down"] = true;
	// Used only where the developer or player switches path tracing on (the preset never does). The engine default of 2 diffuse
	// bounces leaves indoor indirect light 1 to 1.5 stops too dark against Cycles; with 8 samples per pixel (below) 4 bounces
	// bring it within about a quarter stop (measured in the Foto-Raum, docs/godot-noa/PHOTO_LOOK.md).
	settings["rendering/pathtracing/max_diffuse_bounces"] = 4;
	return settings;
}

String ProjectPhotoLook::get_environment_text() {
	// Kept as one plain text so that tools/godot-noa/photo_room/extract_photo_look.py can read the same file the
	// editor writes (between the PHOTO_LOOK markers); change it only here.
	// PHOTO_LOOK_ENV_BEGIN
	return String::utf8(R"ENV([gd_resource type="Environment" format=3]

[sub_resource type="ProceduralSkyMaterial" id="sky_mat"]
sky_top_color = Color(0.3, 0.5, 0.82, 1)
sky_horizon_color = Color(0.8, 0.84, 0.88, 1)
sky_curve = 0.12
ground_bottom_color = Color(0.3, 0.32, 0.24, 1)
ground_horizon_color = Color(0.64, 0.68, 0.66, 1)
ground_curve = 0.04
sun_angle_max = 28.0
sun_curve = 0.12

[sub_resource type="Sky" id="sky"]
sky_material = SubResource("sky_mat")

[resource]
background_mode = 2
sky = SubResource("sky")
ambient_light_source = 3
ambient_light_sky_contribution = 0.65
reflected_light_source = 2
tonemap_mode = 4
ssr_enabled = true
ssao_enabled = true
ssao_method = 1
ssao_radius = 1.2
ssao_intensity = 1.6
ssil_enabled = true
sdfgi_enabled = true
sdfgi_use_occlusion = true
sdfgi_min_cell_size = 0.2
glow_enabled = true
glow_intensity = 0.35
glow_bloom = 0.02
glow_hdr_threshold = 1.1
pathtracing_samples_per_pixel = 8
pathtracing_max_bounces = 6
)ENV");
	// PHOTO_LOOK_ENV_END
}

Error ProjectPhotoLook::write_environment(const String &p_project_path) {
	const String path = p_project_path.path_join(get_environment_file());
	if (FileAccess::exists(path)) {
		return OK;
	}
	Error err;
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE, &err);
	if (err != OK) {
		return err;
	}
	f->store_string(get_environment_text());
	return OK;
}

bool ProjectPhotoLook::is_recommended_here() {
	// The RenderQuality module is optional (and not in a build without it), so ask by name.
	Engine *engine = Engine::get_singleton();
	if (!engine || !engine->has_singleton("RenderQuality")) {
		return false;
	}
	Object *quality = engine->get_singleton_object("RenderQuality");
	if (!quality) {
		return false;
	}
	Callable::CallError ce;
	const Variant level = quality->callp("get_recommended_level", nullptr, 0, ce);
	// RenderQuality.Level: 3 = High, 4 = Ultra.
	return ce.error == Callable::CallError::CALL_OK && int(level) >= 3;
}
