/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "post_process.h"
#include "post_process_compositor.h"
#include "post_process_custom_shader.h"
#include "post_process_depth_of_field.h"
#include "post_process_motion_blur.h"
#include "post_process_overrides.h"
#include "post_process_profile.h"
#include "post_process_shader_effect.h"
#include "post_process_volume.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "scene/main/scene_tree.h"

#ifdef TOOLS_ENABLED
#include "editor/plugins/editor_plugin.h"
#include "editor/post_process_editor_plugin.h"
#endif

static PostProcess *post_process = nullptr;

void initialize_post_process_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::add_by_type<PostProcessEditorPlugin>();
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	GDREGISTER_ABSTRACT_CLASS(PostProcessOverride);
	GDREGISTER_CLASS(PostProcessVignette);
	GDREGISTER_CLASS(PostProcessChromaticAberration);
	GDREGISTER_CLASS(PostProcessFilmGrain);
	GDREGISTER_CLASS(PostProcessLocalExposure);
	GDREGISTER_CLASS(PostProcessAmbientOcclusion);
	GDREGISTER_CLASS(PostProcessDepthOfField);
	GDREGISTER_CLASS(PostProcessMotionBlur);
	GDREGISTER_CLASS(PostProcessShaderEffect);
	GDREGISTER_CLASS(PostProcessProfile);
	GDREGISTER_CLASS(PostProcessVolume3D);
	GDREGISTER_CLASS(PostProcess);
	GDREGISTER_INTERNAL_CLASS(PostProcessCompositorEffect);
	GDREGISTER_INTERNAL_CLASS(PostProcessMotionBlurEffect);
	GDREGISTER_INTERNAL_CLASS(PostProcessDepthOfFieldEffect);

	GLOBAL_DEF_BASIC("rendering/post_process/enabled", true);
	// Whether a volume may switch motion blur on at all. The player-facing switch is PostProcess.motion_blur_enabled.
	GLOBAL_DEF("rendering/post_process/motion_blur/enabled", true);

	// Lets materials with a post_process shader compile on the RenderingDevice renderers.
	PostProcessCustomRD::create();

	post_process = memnew(PostProcess);
	Engine::get_singleton()->add_singleton(Engine::Singleton("PostProcess", PostProcess::get_singleton()));

	// Blends the volumes around each camera once per frame.
	SceneTree::add_idle_callback(&PostProcess::idle_callback);
}

void uninitialize_post_process_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	if (post_process) {
		Engine::get_singleton()->remove_singleton("PostProcess");
		memdelete(post_process);
		post_process = nullptr;
	}
	PostProcessCustomRD::release();
}
