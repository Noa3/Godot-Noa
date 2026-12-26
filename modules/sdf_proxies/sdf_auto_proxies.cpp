/**************************************************************************/
/*  sdf_auto_proxies.cpp                                                  */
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

#include "sdf_auto_proxies.h"

#include "sdf_shadow_proxy_3d.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/rendering/sdf_proxy_registry.h"

SDFAutoProxies *SDFAutoProxies::singleton = nullptr;

void SDFAutoProxies::create() {
	if (singleton == nullptr) {
		singleton = memnew(SDFAutoProxies);
		SceneTree::add_idle_callback(&SDFAutoProxies::idle_callback);
	}
}

void SDFAutoProxies::destroy() {
	if (singleton) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

SDFAutoProxies::~SDFAutoProxies() {
	_release_all();
}

void SDFAutoProxies::idle_callback() {
	if (singleton) {
		singleton->_update();
	}
}

void SDFAutoProxies::_track(MeshInstance3D *p_mesh) {
	for (const Entry &e : entries) {
		if (e.id == p_mesh->get_instance_id()) {
			return;
		}
	}
	Entry e;
	e.id = p_mesh->get_instance_id();
	entries.push_back(e);
}

void SDFAutoProxies::_node_added(Node *p_node) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(p_node);
	if (mesh) {
		_track(mesh);
	}
}

void SDFAutoProxies::_scan(Node *p_node) {
	_node_added(p_node);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_scan(p_node->get_child(i));
	}
}

void SDFAutoProxies::_release_all() {
	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	for (Entry &e : entries) {
		if (e.has_proxy && registry) {
			registry->free_proxy(e.handle);
		}
		e.has_proxy = false;
	}
}

void SDFAutoProxies::_update() {
	SceneTree *tree = SceneTree::get_singleton();
	if (tree == nullptr || tree->get_root() == nullptr) {
		return;
	}

	const bool want_active = bool(GLOBAL_GET("rendering/global_illumination/bblight/enabled")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/dynamic_objects")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/auto_proxies"));
	if (!want_active) {
		if (active) {
			_release_all();
			active = false;
		}
		return;
	}
	if (!active) {
		active = true;
		if (!connected) {
			tree->connect("node_added", callable_mp(this, &SDFAutoProxies::_node_added));
			connected = true;
		}
		// Meshes that were added while the feature was off.
		entries.clear();
		_scan(tree->get_root());
	}

	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	for (uint32_t i = 0; i < entries.size();) {
		Entry &e = entries[i];
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(ObjectDB::get_instance(e.id));
		if (mesh == nullptr) {
			if (e.has_proxy) {
				registry->free_proxy(e.handle);
			}
			entries.remove_at_unordered(i);
			continue;
		}

		bool want = mesh->is_inside_tree() && mesh->is_visible_in_tree() && mesh->get_gi_mode() == GeometryInstance3D::GI_MODE_DYNAMIC && mesh->get_mesh().is_valid() && !mesh->has_meta("bblight_no_proxy");
		if (want) {
			for (int c = 0; c < mesh->get_child_count(); c++) {
				if (Object::cast_to<SDFShadowProxy3D>(mesh->get_child(c))) {
					want = false; // The developer placed a proxy by hand.
					break;
				}
			}
		}

		if (want) {
			const AABB aabb = mesh->get_aabb();
			const Transform3D global = mesh->get_global_transform();
			const Vector3 scale = global.basis.get_scale_abs();
			Transform3D t;
			t.basis = global.basis.orthonormalized();
			t.origin = global.xform(aabb.get_center());
			const Vector3 half = aabb.size * 0.5 * scale;
			if (!e.has_proxy) {
				e.handle = registry->create_proxy();
				e.has_proxy = true;
			}
			registry->update_proxy(e.handle, t, SDFProxyRegistry::SHAPE_BOX, half);
		} else if (e.has_proxy) {
			registry->free_proxy(e.handle);
			e.has_proxy = false;
		}
		i++;
	}
}
