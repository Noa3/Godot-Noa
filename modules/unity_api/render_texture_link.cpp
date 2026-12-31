/**************************************************************************/
/*  render_texture_link.cpp                                                    */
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

#include "render_texture_link.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/texture_rect.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"

bool UnityRenderTextureLink::_link_viewport(Node *p_node) {
	SubViewport *vp = Object::cast_to<SubViewport>(p_node);
	if (!vp || !vp->has_meta("unity_render_texture") || String(vp->get_meta("unity_render_texture")) != guid) {
		return false;
	}
	TextureRect *rect = Object::cast_to<TextureRect>(get_parent());
	ERR_FAIL_NULL_V(rect, false);
	rect->set_texture(vp->get_texture());
	linked = true;
	return true;
}

void UnityRenderTextureLink::_try_link() {
	if (linked || !is_inside_tree() || guid.is_empty()) {
		return;
	}
	TypedArray<Node> found = get_tree()->get_root()->find_children("*", "SubViewport", true, false);
	for (int i = 0; i < found.size(); i++) {
		if (_link_viewport(Object::cast_to<Node>(found[i]))) {
			return;
		}
	}
	// Not there yet (a scene that is added later): wait for it.
	if (!get_tree()->is_connected(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added))) {
		get_tree()->connect(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added));
	}
}

void UnityRenderTextureLink::_on_node_added(Node *p_node) {
	if (linked) {
		return;
	}
	// The meta is set before the node enters the tree.
	if (_link_viewport(p_node) && get_tree()->is_connected(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added))) {
		get_tree()->disconnect(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added));
	}
}

void UnityRenderTextureLink::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			callable_mp(this, &UnityRenderTextureLink::_try_link).call_deferred();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (get_tree() && get_tree()->is_connected(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added))) {
				get_tree()->disconnect(SNAME("node_added"), callable_mp(this, &UnityRenderTextureLink::_on_node_added));
			}
		} break;
	}
}

void UnityRenderTextureLink::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_guid", "guid"), &UnityRenderTextureLink::set_guid);
	ClassDB::bind_method(D_METHOD("get_guid"), &UnityRenderTextureLink::get_guid);
	ClassDB::bind_method(D_METHOD("is_linked"), &UnityRenderTextureLink::is_linked);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "guid"), "set_guid", "get_guid");
}
