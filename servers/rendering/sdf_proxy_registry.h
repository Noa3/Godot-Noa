/**************************************************************************/
/*  sdf_proxy_registry.h                                                  */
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

#include "core/math/color.h"
#include "core/math/transform_3d.h"
#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"

// Simple shapes (box, sphere, capsule) that stand in for moving objects in the SDF far shadows.
// The SDFGI distance field only knows static geometry, so a character would cast no shadow beyond the shadow map range.
// A proxy is an analytic shape that the far shadow ray tracing tests next to the field. Nodes (SDFShadowProxy3D) register
// their shape here, the Forward+ renderer reads the list once per frame. The registry holds no scene state besides this list.
class SDFProxyRegistry {
public:
	enum Shape {
		SHAPE_BOX, // size = half extents.
		SHAPE_SPHERE, // size.x = radius.
		SHAPE_CAPSULE, // size.x = radius, size.y = half length of the straight part, along the local Y axis.
		SHAPE_FIELD, // BBLight (Godot-Noa): a baked distance field of a mesh. size = half extents of the field box, see Proxy::field.
	};

	// The shader can test this many proxies per pixel. The nearest ones to the camera are used.
	static constexpr uint32_t MAX_PROXIES = 32;

	struct Proxy {
		Transform3D transform; // World space, orthonormal basis (scale is already in size).
		Shape shape = SHAPE_BOX;
		Vector3 size;
		uint32_t field = 0; // SHAPE_FIELD: id from create_field().
		uint32_t handle = 0; // Set by get_proxies(): stays the same while the proxy exists.
		float field_scale = 1.0; // SHAPE_FIELD: distance range of the field in meters (distance of a stored value 1.0 from the surface).
		Color albedo = Color(0.5, 0.5, 0.5); // BBLight: color of the light the object throws back (surface color, linear).
	};

	// A baked signed distance field of a mesh, a cube of 8-bit values: 0.5 = on the surface, below = inside, above = outside,
	// 0 and 1 = field_range away. The field box has the mesh bounds plus a margin. Fields are made on the CPU (see sdf_auto_proxies)
	// and uploaded to the GPU by the renderer when a proxy uses them.
	struct Field {
		Vector<uint8_t> data;
		uint32_t size = 0; // Cells per axis.
		float range = 1.0; // Meters at scale 1.
		bool used = false;
	};

private:
	struct Entry {
		Proxy proxy;
		bool used = false;
	};

	mutable Mutex mutex;
	LocalVector<Field> fields;
	LocalVector<uint32_t> free_fields;
	uint64_t field_bytes = 0;
	LocalVector<Entry> entries;
	LocalVector<uint32_t> free_slots;
	SafeNumeric<uint32_t> count;

public:
	static SDFProxyRegistry *get_singleton();

	// Returns a handle for update_proxy() and free_proxy().
	uint32_t create_proxy();
	void update_proxy(uint32_t p_handle, const Transform3D &p_world_transform, Shape p_shape, const Vector3 &p_size, uint32_t p_field = 0, float p_field_scale = 1.0, const Color &p_albedo = Color(0.5, 0.5, 0.5));

	// Ids start at 1. A field stays until free_field(); proxies that use a freed field are drawn as boxes by the renderer.
	// Returns 0 (and stores nothing) when the fields would use more than p_max_bytes in total: the object then keeps its box.
	uint32_t create_field(const Vector<uint8_t> &p_data, uint32_t p_size, float p_range, uint64_t p_max_bytes = UINT64_MAX);
	void free_field(uint32_t p_id);
	bool get_field(uint32_t p_id, Field &r_field) const; // Copies the data: call it only when a texture must be made.
	bool has_field(uint32_t p_id) const;
	void free_proxy(uint32_t p_handle);

	// Number of registered proxies, readable without taking the lock.
	uint32_t get_count() const { return count.get(); }
	void get_proxies(LocalVector<Proxy> &r_proxies) const;
};
