/**************************************************************************/
/*  justamcp_render_snapshot.h                                            */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/
/* Copyright (c) 2024-present Blazium Engine contributors.                */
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
#include "core/variant/array.h"
#include "core/variant/dictionary.h"

// render_snapshot: runs a scene or script of the opened project in a separate engine process (no editor, no play
// mode), waits until shaders and pipelines are compiled and returns a PNG plus the errors and warnings of the log.

// Returns an error text when p_path is not a plain res:// path with one of the extensions in p_extensions
// (comma separated, e.g. "gd" or "tscn,scn"); empty when it is fine.
String justamcp_snapshot_check_project_path(const String &p_path, const String &p_extensions);

// Returns an error text when the renderer or driver name is not one the engine knows; empty when it is fine.
String justamcp_snapshot_check_renderer(const String &p_method, const String &p_driver);

// Frame to capture: "frame" if given, else ceil(time_sec * fps), else the default. Clamped to a sane range.
int justamcp_snapshot_target_frame(const Dictionary &p_params, int p_fps);

// True when the GDScript source starts with "extends SceneTree" or "extends MainLoop" (it is the main loop itself).
bool justamcp_snapshot_script_is_main_loop(const String &p_source);

// Turns the log of a child engine process into [{severity, kind, message, file, line, function, count}].
Array justamcp_snapshot_parse_log(const String &p_log);

// The GDScript main loop that sets the scene up, waits for the renderer and saves the picture.
String justamcp_snapshot_runner_source();

// The whole tool. Blocks (worker thread only).
Dictionary justamcp_render_snapshot(const Dictionary &p_params);
