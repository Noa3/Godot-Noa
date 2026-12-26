/**************************************************************************/
/*  sdf_auto_proxies.h                                                    */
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

#include "core/object/object.h"
#include "core/templates/local_vector.h"

class MeshInstance3D;
class Node;

// BBLight (Godot-Noa): gives every moving mesh a proxy without the developer placing one.
// A MeshInstance3D whose GI mode is "Dynamic" (the setting Godot already uses for objects that move) gets an oriented box
// that follows its mesh bounds. Opt out per object: set the GI mode to something else, add the meta "bblight_no_proxy",
// or give it an SDFShadowProxy3D of its own (that one is used instead).
// Only active while rendering/global_illumination/bblight/dynamic_objects is on, otherwise no proxy exists and nothing is tracked.
class SDFAutoProxies : public Object {
	GDCLASS(SDFAutoProxies, Object);

	struct Entry {
		ObjectID id;
		uint32_t handle = 0;
		bool has_proxy = false;
	};

	static SDFAutoProxies *singleton;

	LocalVector<Entry> entries;
	bool connected = false;
	bool active = false;

	void _node_added(Node *p_node);
	void _scan(Node *p_node);
	void _track(MeshInstance3D *p_mesh);
	void _release_all();
	void _update();

protected:
	static void _bind_methods() {}

public:
	static void idle_callback();
	static void create();
	static void destroy();
	~SDFAutoProxies();
};
