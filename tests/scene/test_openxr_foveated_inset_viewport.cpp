/**************************************************************************/
/*  test_openxr_foveated_inset_viewport.cpp                               */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_openxr_foveated_inset_viewport)

#include "modules/modules_enabled.gen.h" // For the module define.

#ifdef MODULE_OPENXR_ENABLED

#include "core/config/engine.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/xr/xr_server.h"

#include "modules/openxr/scene/openxr_foveated_inset_viewport.h"

namespace TestOpenXRFoveatedInsetViewport {

TEST_CASE("[SceneTree][OpenXR] Foveated inset viewport without the extension does not crash") {
	// Without OpenXR running the extension singleton is missing, so the viewport has no XR origin or camera.
	OpenXRFoveatedInsetViewport *viewport = memnew(OpenXRFoveatedInsetViewport);
	SceneTree::get_singleton()->get_root()->add_child(viewport);

	CHECK(viewport->get_xr_origin3d() == nullptr);
	CHECK(viewport->get_xr_camera3d() == nullptr);

	// The viewport does nothing in the editor, a running game is what used to dereference the missing origin.
	// The origin is only touched when there is an XR server.
	XRServer *xr_server = nullptr;
	if (XRServer::get_singleton() == nullptr) {
		xr_server = memnew(XRServer);
	}
	const bool was_editor_hint = Engine::get_singleton()->is_editor_hint();
	Engine::get_singleton()->set_editor_hint(false);
	viewport->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
	Engine::get_singleton()->set_editor_hint(was_editor_hint);
	if (xr_server) {
		memdelete(xr_server);
	}

	memdelete(viewport);
}

} // namespace TestOpenXRFoveatedInsetViewport

#endif // MODULE_OPENXR_ENABLED
