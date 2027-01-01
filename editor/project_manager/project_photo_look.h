/**************************************************************************/
/*  project_photo_look.h                                                  */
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

#include "core/error/error_list.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/variant/variant.h"

// The "photo look" for NEW Forward+ projects: what the engine already has for a realistic picture, switched on in
// a sensible mix, when the person leaves the box in the New Project dialog ticked (docs/godot-noa/PHOTO_LOOK.md).
//
// It adds to the project:
//  - the quality levels with the automatic level, so a weak device is not given what it cannot carry
//    (Low and Medium turn SDFGI off, and with it the far shadows and BBLight's visibility test), and
//  - a default environment (default_env.tres) with sky light, SDFGI, GTAO, screen space reflections and AgX.
// Nothing here touches an existing project. The settings that cost nothing without SDFGI (far shadows, BBLight)
// are not part of this list: they are on for every new project (EditorNode::get_initial_settings).
class ProjectPhotoLook {
public:
	// File name in the project folder and the project setting that points to it.
	static const char *get_environment_file();
	static const char *get_environment_setting();

	// Project settings of the photo look (without the default environment setting, see above).
	static HashMap<String, Variant> get_settings();
	static String get_environment_text();
	// Writes <project>/default_env.tres. Never overwrites a file that is already there (a template may bring its own).
	static Error write_environment(const String &p_project_path);

	// True when this computer would run the photo look at High quality or better. The New Project dialog ticks
	// the box by default only then, because the editor itself draws the environment with SDFGI.
	static bool is_recommended_here();
};
