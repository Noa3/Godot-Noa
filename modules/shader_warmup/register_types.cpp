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

#include "pso_trace.h"
#include "shader_warmup.h"
#include "shader_warmup_screen.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"

static PSOTrace *pso_trace = nullptr;

void initialize_shader_warmup_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	GDREGISTER_CLASS(ShaderWarmup);
	GDREGISTER_CLASS(ShaderWarmupScreen);
	GDREGISTER_CLASS(PSOTrace);

	pso_trace = memnew(PSOTrace);
	Engine::get_singleton()->add_singleton(Engine::Singleton("PSOTrace", PSOTrace::get_singleton()));

	// Project-wide defaults. Every ShaderWarmup node adds these to its own lists.
	GLOBAL_DEF("rendering/shader_compiler/warm_up/paths", PackedStringArray());
	GLOBAL_DEF("rendering/shader_compiler/warm_up/skip_when_cached", false);
	// Recording of used shaders and vertex formats. Only works in editor and debug builds. Off by default.
	GLOBAL_DEF("rendering/shader_compiler/pso_trace/record", false);
	GLOBAL_DEF(PropertyInfo(Variant::STRING, "rendering/shader_compiler/pso_trace/output_path", PROPERTY_HINT_NONE, ""), "user://pso_trace.psotrace");
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/shader_compiler/warm_up/timeout_seconds", PROPERTY_HINT_RANGE, "1,600,1,or_greater,suffix:s"), 30.0);

	// The game itself (not the editor) records from the first frame and writes the file when it quits.
	if (!Engine::get_singleton()->is_editor_hint() && bool(GLOBAL_GET("rendering/shader_compiler/pso_trace/record"))) {
		pso_trace->start_recording();
	}
}

void uninitialize_shader_warmup_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	if (pso_trace) {
		if (pso_trace->is_recording() && bool(GLOBAL_GET("rendering/shader_compiler/pso_trace/record"))) {
			pso_trace->save(GLOBAL_GET("rendering/shader_compiler/pso_trace/output_path"));
		}
		Engine::get_singleton()->remove_singleton("PSOTrace");
		memdelete(pso_trace);
		pso_trace = nullptr;
	}
}
