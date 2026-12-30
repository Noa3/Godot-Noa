/**************************************************************************/
/*  project_agent_guide.cpp                                               */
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

#include "project_agent_guide.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/version.h"

String ProjectAgentGuide::get_text() {
	const String text = String::utf8(R"GUIDE(# Agent guide for this project

Written by GodotN {VERSION} when the project was created. Everything here is true for that version. The engine never
reads this file and exports do not contain it; delete it if you do not want it. `godotn` below means the GodotN
editor binary this project was created with.

## Check, look up, look at

- `godotn --path . --check-project` checks every script, shader, scene, resource and project setting and prints
  `file:line: error: message`. Exit code 1 if anything is wrong. `--check-json` prints one JSON line instead.
  Fix the FIRST error and run it again: a script that fails to parse makes every user of it fail too, and those
  follow-up errors are marked as cascade.
- `godotn --describe Node3D.look_at` prints the signature and description of a class or member of this exact
  version (`--describe Node3D`, `--describe look_at`, `--describe-json`). Look names up, do not guess them.
- `godotn --path . --still /tmp/shot.png` renders a few frames of the main scene (or `application/run/main_script`)
  and keeps the last as a PNG; exit code 1 if an error was printed. Open the PNG: a run without errors can still
  be black or ugly. Without a GPU use `xvfb-run` and Mesa's software Vulkan (`VK_ICD_FILENAMES=.../lvp_icd.json`).
- To play the game from a script (press keys, wait, check nodes, compare screenshots) install the `test_framework`
  package from the package manager and read its README (`Playtest`). A run that shows no frame is killed
  instead of hanging.

## Things that cost time

- Write typed GDScript. `var x := some_untyped_value` fails to parse ("Cannot infer the type"), and then every
  line that uses that script reports a second error. Only the first one matters.
- `class_name` scripts are unknown to a project that was never opened in the editor (no class cache yet);
  `--check-project` refreshes it, or open the project once.
- In shaders, built-ins such as `TIME`, `VERTEX`, `INV_VIEW_MATRIX` are not visible inside your own functions:
  pass them as arguments.
- Colours differ between renderers: Compatibility treats `ALBEDO`, `COLOR` and vertex colours as sRGB, Forward+ and
  Mobile as linear. If the project must look the same everywhere, compute in linear and encode once at the end.
- A scene-less project needs `application/run/main_script` (a script that extends `SceneTree`) or `--script`.
- `Node` has no position: only `Node2D`, `Node3D` and `Control` do. Managers and other logic-only objects can be plain
  `Node`s or `RefCounted` objects.
- Software rendering is slow and its frame times mean nothing; judge cost on real hardware.
)GUIDE");
	return text.replace("{VERSION}", String(GODOT_VERSION_NAME) + " " + GODOT_VERSION_FULL_CONFIG);
}

Error ProjectAgentGuide::write(const String &p_project_path) {
	const String path = p_project_path.path_join("AGENTS.md");
	if (FileAccess::exists(path)) {
		return OK; // Never touch a file that is already there.
	}
	Error err;
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE, &err);
	if (err != OK) {
		return err;
	}
	f->store_string(get_text());
	return OK;
}
