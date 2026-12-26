/**************************************************************************/
/*  sdf_proxy_registry.cpp                                                */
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

#include "sdf_proxy_registry.h"

SDFProxyRegistry *SDFProxyRegistry::get_singleton() {
	static SDFProxyRegistry instance;
	return &instance;
}

uint32_t SDFProxyRegistry::create_proxy() {
	MutexLock lock(mutex);
	uint32_t handle;
	if (!free_slots.is_empty()) {
		handle = free_slots[free_slots.size() - 1];
		free_slots.resize(free_slots.size() - 1);
	} else {
		handle = entries.size();
		entries.push_back(Entry());
	}
	entries[handle].used = true;
	entries[handle].proxy = Proxy();
	count.increment();
	return handle;
}

void SDFProxyRegistry::update_proxy(uint32_t p_handle, const Transform3D &p_world_transform, Shape p_shape, const Vector3 &p_size, uint32_t p_field, float p_field_scale, const Color &p_albedo) {
	MutexLock lock(mutex);
	ERR_FAIL_UNSIGNED_INDEX(p_handle, entries.size());
	ERR_FAIL_COND(!entries[p_handle].used);
	Proxy &proxy = entries[p_handle].proxy;
	proxy.transform = p_world_transform;
	proxy.shape = p_shape;
	proxy.size = p_size;
	proxy.field = p_field;
	proxy.field_scale = p_field_scale;
	proxy.albedo = p_albedo;
}

uint32_t SDFProxyRegistry::create_field(const Vector<uint8_t> &p_data, uint32_t p_size, float p_range, uint64_t p_max_bytes) {
	MutexLock lock(mutex);
	if (field_bytes + uint64_t(p_data.size()) > p_max_bytes) {
		return 0;
	}
	field_bytes += p_data.size();
	uint32_t index;
	if (!free_fields.is_empty()) {
		index = free_fields[free_fields.size() - 1];
		free_fields.resize(free_fields.size() - 1);
	} else {
		index = fields.size();
		fields.push_back(Field());
	}
	Field &f = fields[index];
	f.data = p_data;
	f.size = p_size;
	f.range = p_range;
	f.used = true;
	return index + 1;
}

void SDFProxyRegistry::free_field(uint32_t p_id) {
	MutexLock lock(mutex);
	ERR_FAIL_COND(p_id == 0 || p_id > fields.size());
	ERR_FAIL_COND(!fields[p_id - 1].used);
	field_bytes -= MIN<uint64_t>(field_bytes, fields[p_id - 1].data.size());
	fields[p_id - 1].used = false;
	fields[p_id - 1].data.clear();
	free_fields.push_back(p_id - 1);
}

bool SDFProxyRegistry::get_field(uint32_t p_id, Field &r_field) const {
	MutexLock lock(mutex);
	if (p_id == 0 || p_id > fields.size() || !fields[p_id - 1].used) {
		return false;
	}
	r_field = fields[p_id - 1];
	return true;
}

bool SDFProxyRegistry::has_field(uint32_t p_id) const {
	MutexLock lock(mutex);
	return p_id != 0 && p_id <= fields.size() && fields[p_id - 1].used;
}

void SDFProxyRegistry::free_proxy(uint32_t p_handle) {
	MutexLock lock(mutex);
	ERR_FAIL_UNSIGNED_INDEX(p_handle, entries.size());
	ERR_FAIL_COND(!entries[p_handle].used);
	entries[p_handle].used = false;
	free_slots.push_back(p_handle);
	count.decrement();
}

void SDFProxyRegistry::get_proxies(LocalVector<Proxy> &r_proxies) const {
	MutexLock lock(mutex);
	r_proxies.clear();
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (entries[i].used) {
			r_proxies.push_back(entries[i].proxy);
			r_proxies[r_proxies.size() - 1].handle = i;
		}
	}
}
