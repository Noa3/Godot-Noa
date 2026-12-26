/**************************************************************************/
/*  bblight_fields_export.cpp                                             */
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

#ifdef TOOLS_ENABLED

#include "bblight_fields_export.h"

#include "../mesh_sdf.h"
#include "../sdf_auto_proxies.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/resources/packed_scene.h"

void BBLightFieldsExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	handled.clear();
	active = bool(GLOBAL_GET("rendering/global_illumination/bblight/enabled")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/dynamic_objects")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/auto_proxies")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/mesh_fields"));
}

void BBLightFieldsExportPlugin::_walk(Node *p_node) {
	MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(p_node);
	if (instance && SDFAutoProxies::wants_field(instance)) {
		const Vector<Face3> faces = instance->get_mesh()->get_faces();
		if (!faces.is_empty() && faces.size() <= int(MeshSDF::MAX_TRIANGLES)) {
			const String key = MeshSDF::content_key(faces);
			if (!handled.has(key)) {
				handled.insert(key);
				MeshSDF sdf;
				bool ok = MeshSDF::load(key, sdf);
				if (!ok) {
					ok = MeshSDF::compute(faces, sdf);
					if (ok) {
						sdf.save(key); // Into the editor's cache, so the next export and the editor's own runs reuse it.
					}
				}
				// Meshes that a box describes well get no field, the game uses the box.
				if (ok && sdf.fill < 0.7f) {
					add_file(MeshSDF::cache_path(key), sdf.serialize(), false);
				}
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_walk(p_node->get_child(i));
	}
}

void BBLightFieldsExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (!active || p_type != "PackedScene") {
		return;
	}
	Ref<PackedScene> scene = ResourceLoader::load(p_path);
	if (scene.is_null()) {
		return;
	}
	Node *root = scene->instantiate();
	if (root) {
		_walk(root);
		memdelete(root);
	}
}

BBLightFieldsPlugin::BBLightFieldsPlugin() {
	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}

BBLightFieldsPlugin::~BBLightFieldsPlugin() {
	remove_export_plugin(export_plugin);
}

#endif // TOOLS_ENABLED
