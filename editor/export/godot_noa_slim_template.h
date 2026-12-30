/**************************************************************************/
/*  godot_noa_slim_template.h                                             */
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

class EditorExportPreset;
template <typename T>
class Ref;

class GodotNoaSlimTemplate {
public:
	static constexpr const char *OPTION_NAME = "godot_noa/slim_template";
	// Modules (comma separated, names as in modules/) that stay in the slim template whatever the scan finds, for classes
	// that the scan cannot see: created from strings, in .pck files, in C# code.
	static constexpr const char *KEEP_MODULES_OPTION_NAME = "godot_noa/keep_modules";

	// Web presets: "Template Size". Full is the stock template, Slim a template built for the project (on the export click),
	// Auto uses a slim template that is already built and otherwise the stock one. Presets saved before the option existed
	// are Full (editor_export.cpp).
	static constexpr const char *WEB_OPTION_NAME = "godot_noa/template_size";
	enum WebTemplateSize {
		WEB_SIZE_AUTO,
		WEB_SIZE_FULL,
		WEB_SIZE_SLIM,
	};
	static WebTemplateSize get_web_template_size(const Ref<EditorExportPreset> &p_preset);

	// Returns true when the preset asks for a slim template.
	static bool is_enabled(const Ref<EditorExportPreset> &p_preset);

	// Checks that everything needed to build is present. Returns an empty string when OK,
	// otherwise a human readable explanation of what is missing. For Web it also needs Emscripten (emcc) on the PATH.
	static String check_requirements(bool p_web = false);

	// Web: the slim template for the Template Size option, or an empty string when the stock template is to be used.
	// r_error is set when the export must stop (Slim was chosen and cannot be done). r_hint is a short reason, shown
	// as information, when Auto or Slim could not use a slim template. Never builds for Auto; a build for Slim starts
	// only because the export was started, shows progress and can be canceled. C# projects (p_csharp) and WebGPU projects
	// (p_webgpu, experimental renderer) use the stock template; Slim stops with a message for them.
	static String get_web_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, bool p_csharp, bool p_webgpu, String &r_error, String &r_hint);

	// Scans the project, builds (or reuses a cached) slim template for the preset and returns its path.
	// On failure returns an empty string and puts the reason in r_error.
	static String get_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, String &r_error);
};
