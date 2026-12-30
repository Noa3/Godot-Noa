/**************************************************************************/
/*  memory_snapshot.cpp                                                   */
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

#include "memory_snapshot.h"

#include "core/config/engine.h"
#include "core/io/compression.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "core/io/resource.h"
#include "core/object/object.h"
#include "core/object/script_language.h"
#include "core/os/memory.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"
#include "scene/resources/animation.h"
#include "scene/resources/mesh.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/texture.h"
#include "servers/rendering/rendering_server.h"

// Resources smaller than this are summed up per type instead of getting a row of their own.
static const int64_t INDIVIDUAL_ROW_MIN_BYTES = 1024;

int MemorySnapshot::intern(const String &p_string) {
	HashMap<String, int>::Iterator it = string_lookup.find(p_string);
	if (it) {
		return it->value;
	}
	const int index = strings.size();
	strings.push_back(p_string);
	string_lookup[p_string] = index;
	return index;
}

String MemorySnapshot::get_string(int p_index) const {
	if (p_index < 0 || p_index >= strings.size()) {
		return String();
	}
	return strings[p_index];
}

int64_t MemorySnapshot::get_total(const String &p_key) const {
	HashMap<String, int64_t>::ConstIterator it = totals.find(p_key);
	return it ? it->value : 0;
}

// Bytes that a value holds itself. Objects are not followed: resources are counted on their own.
static int64_t _estimate_variant(const Variant &p_value, int p_depth) {
	switch (p_value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::NODE_PATH: {
			return String(p_value).length() * 4;
		} break;
		case Variant::PACKED_BYTE_ARRAY: {
			return PackedByteArray(p_value).size();
		} break;
		case Variant::PACKED_INT32_ARRAY: {
			return int64_t(PackedInt32Array(p_value).size()) * 4;
		} break;
		case Variant::PACKED_INT64_ARRAY: {
			return int64_t(PackedInt64Array(p_value).size()) * 8;
		} break;
		case Variant::PACKED_FLOAT32_ARRAY: {
			return int64_t(PackedFloat32Array(p_value).size()) * 4;
		} break;
		case Variant::PACKED_FLOAT64_ARRAY: {
			return int64_t(PackedFloat64Array(p_value).size()) * 8;
		} break;
		case Variant::PACKED_VECTOR2_ARRAY: {
			return int64_t(PackedVector2Array(p_value).size()) * 8;
		} break;
		case Variant::PACKED_VECTOR3_ARRAY: {
			return int64_t(PackedVector3Array(p_value).size()) * 12;
		} break;
		case Variant::PACKED_VECTOR4_ARRAY: {
			return int64_t(PackedVector4Array(p_value).size()) * 16;
		} break;
		case Variant::PACKED_COLOR_ARRAY: {
			return int64_t(PackedColorArray(p_value).size()) * 16;
		} break;
		case Variant::PACKED_STRING_ARRAY: {
			int64_t total = 0;
			for (const String &s : PackedStringArray(p_value)) {
				total += s.length() * 4;
			}
			return total;
		} break;
		case Variant::ARRAY: {
			if (p_depth >= 3) {
				return 0;
			}
			int64_t total = 0;
			const Array array = p_value;
			for (int i = 0; i < array.size(); i++) {
				total += _estimate_variant(array[i], p_depth + 1);
			}
			return total;
		} break;
		case Variant::DICTIONARY: {
			if (p_depth >= 3) {
				return 0;
			}
			int64_t total = 0;
			const Dictionary dict = p_value;
			for (const Variant &key : dict.get_key_list()) {
				total += _estimate_variant(key, p_depth + 1) + _estimate_variant(dict[key], p_depth + 1);
			}
			return total;
		} break;
		default:
			return 0;
	}
}

// Data of one resource held in main memory. Textures, meshes and multimeshes keep theirs on the GPU, which is counted from the rendering server.
// Reading the "buffer" property of a MultiMesh would read the buffer back from the GPU.
static int64_t _estimate_cpu_bytes(Resource *p_resource) {
	if (Object::cast_to<Texture>(p_resource) || Object::cast_to<Mesh>(p_resource) || Object::cast_to<MultiMesh>(p_resource)) {
		return 0;
	}
	if (Image *image = Object::cast_to<Image>(p_resource)) {
		return image->get_data().size();
	}
	if (Animation *animation = Object::cast_to<Animation>(p_resource)) {
		int64_t keys = 0;
		for (int i = 0; i < animation->get_track_count(); i++) {
			keys += animation->track_get_key_count(i);
		}
		return keys * 48 + int64_t(animation->get_track_count()) * 128;
	}
	// Everything else: add up the arrays and strings among the stored properties.
	int64_t total = 0;
	List<PropertyInfo> properties;
	p_resource->get_property_list(&properties);
	const bool errors_were_printed = Engine::get_singleton()->is_printing_error_messages();
	Engine::get_singleton()->set_print_error_messages(false);
	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE) || property.type == Variant::OBJECT || property.type == Variant::NIL) {
			continue;
		}
		total += _estimate_variant(p_resource->get(property.name), 0);
	}
	Engine::get_singleton()->set_print_error_messages(errors_were_printed);
	return total;
}

namespace {
struct GpuEntry {
	String path;
	String type;
	int64_t bytes = 0;
	bool used = false;
};
} // namespace

void MemorySnapshot::collect(MemorySnapshot &r_snapshot) {
	r_snapshot = MemorySnapshot();

	// What the rendering server holds.
	HashMap<RID, GpuEntry> gpu;
	if (RenderingServer::get_singleton()) {
		List<RenderingServerTypes::TextureInfo> texture_infos;
		RenderingServer::get_singleton()->texture_debug_usage(&texture_infos);
		for (const RenderingServerTypes::TextureInfo &info : texture_infos) {
			GpuEntry entry;
			entry.path = info.path;
			entry.bytes = info.bytes;
			entry.type = info.type == RSE::TEXTURE_TYPE_3D ? "Texture3D" : (info.type == RSE::TEXTURE_TYPE_LAYERED ? "TextureLayered" : "Texture2D");
			gpu[info.texture] = entry;
		}
		List<RenderingServerTypes::MeshInfo> mesh_infos;
		RenderingServer::get_singleton()->mesh_debug_usage(&mesh_infos);
		for (const RenderingServerTypes::MeshInfo &info : mesh_infos) {
			GpuEntry entry;
			entry.path = info.path;
			entry.bytes = int64_t(info.vertex_buffer_size) + info.attribute_buffer_size + info.skin_buffer_size + info.index_buffer_size + info.blend_shape_buffer_size + info.lod_index_buffers_size;
			entry.type = "Mesh";
			gpu[info.mesh] = entry;
		}
	}

	// Collect the ids first: the ObjectDB is locked while it is walked.
	LocalVector<ObjectID> ids;
	ids.reserve(ObjectDB::get_object_count());
	ObjectDB::debug_objects(
			[](Object *p_obj, void *p_user_data) {
				static_cast<LocalVector<ObjectID> *>(p_user_data)->push_back(p_obj->get_instance_id());
			},
			&ids);

	struct Group {
		int64_t count = 0;
		int64_t cpu = 0;
		int64_t gpu = 0;
	};
	HashMap<String, Group> resource_groups;
	HashMap<String, int64_t> node_counts;
	HashMap<String, int64_t> orphan_counts;
	int64_t resource_count = 0;
	int64_t node_count = 0;
	int64_t orphan_count = 0;
	int64_t cpu_attributed = 0;
	int64_t gpu_attributed = 0;

	for (const ObjectID &id : ids) {
		Object *object = ObjectDB::get_instance(id);
		if (object == nullptr) {
			continue;
		}
		if (Node *node = Object::cast_to<Node>(object)) {
			node_count++;
			const String type = node->get_class();
			if (!node->is_inside_tree() && node->get_parent() == nullptr) {
				orphan_count++;
				orphan_counts[type]++;
			} else {
				node_counts[type]++;
			}
			continue;
		}
		Resource *resource = Object::cast_to<Resource>(object);
		if (resource == nullptr) {
			continue;
		}
		resource_count++;
		String type = resource->get_class();
		Ref<Script> script = resource->get_script();
		if (script.is_valid()) {
			// Resources made from scripts all have the same engine class; tell them apart by script.
			String script_name = script->get_global_name();
			if (script_name.is_empty()) {
				script_name = script->get_path().get_file();
			}
#ifdef TOOLS_ENABLED
			if (script_name.is_empty()) {
				script_name = script->get_doc_class_name();
			}
#endif
			if (!script_name.is_empty()) {
				type += " (" + script_name + ")";
			}
		}
		const int64_t cpu = _estimate_cpu_bytes(resource);
		int64_t gpu_bytes = 0;
		const RID rid = resource->get_rid();
		if (rid.is_valid()) {
			HashMap<RID, GpuEntry>::Iterator it = gpu.find(rid);
			if (it) {
				gpu_bytes = it->value.bytes;
				it->value.used = true;
			}
		}
		cpu_attributed += cpu;
		gpu_attributed += gpu_bytes;

		if (cpu + gpu_bytes >= INDIVIDUAL_ROW_MIN_BYTES) {
			Row row;
			const String path = resource->get_path();
			row.name = r_snapshot.intern(path.is_empty() ? vformat("(built-in) %s %d", type, (int64_t)id) : path);
			row.type = r_snapshot.intern(type);
			row.kind = KIND_RESOURCE;
			row.refs = resource->get_reference_count();
			row.cpu_bytes = cpu;
			row.gpu_bytes = gpu_bytes;
			r_snapshot.rows.push_back(row);
		} else {
			Group &group = resource_groups[type];
			group.count++;
			group.cpu += cpu;
			group.gpu += gpu_bytes;
		}
	}

	for (const KeyValue<String, Group> &kv : resource_groups) {
		Row row;
		row.name = r_snapshot.intern(vformat("(small or empty) %s", kv.key));
		row.type = r_snapshot.intern(kv.key);
		row.kind = KIND_RESOURCE_GROUP;
		row.count = kv.value.count;
		row.cpu_bytes = kv.value.cpu;
		row.gpu_bytes = kv.value.gpu;
		r_snapshot.rows.push_back(row);
	}
	for (const KeyValue<String, int64_t> &kv : node_counts) {
		Row row;
		row.name = r_snapshot.intern(kv.key);
		row.type = r_snapshot.intern(kv.key);
		row.kind = KIND_NODES;
		row.count = kv.value;
		r_snapshot.rows.push_back(row);
	}
	for (const KeyValue<String, int64_t> &kv : orphan_counts) {
		Row row;
		row.name = r_snapshot.intern(kv.key);
		row.type = r_snapshot.intern(kv.key);
		row.kind = KIND_ORPHAN_NODES;
		row.count = kv.value;
		r_snapshot.rows.push_back(row);
	}
	// GPU memory that no resource owns: rows for the ones with a path, the rest summed per type.
	HashMap<String, Group> gpu_groups;
	for (const KeyValue<RID, GpuEntry> &kv : gpu) {
		if (kv.value.used) {
			continue;
		}
		gpu_attributed += kv.value.bytes;
		if (!kv.value.path.is_empty() && kv.value.bytes >= INDIVIDUAL_ROW_MIN_BYTES) {
			Row row;
			row.name = r_snapshot.intern(kv.value.path);
			row.type = r_snapshot.intern(kv.value.type);
			row.kind = KIND_GPU_ONLY;
			row.gpu_bytes = kv.value.bytes;
			r_snapshot.rows.push_back(row);
		} else {
			Group &group = gpu_groups[kv.value.type];
			group.count++;
			group.gpu += kv.value.bytes;
		}
	}
	for (const KeyValue<String, Group> &kv : gpu_groups) {
		Row row;
		row.name = r_snapshot.intern(vformat("(internal, no resource) %s", kv.key));
		row.type = r_snapshot.intern(kv.key);
		row.kind = KIND_GPU_ONLY;
		row.count = kv.value.count;
		row.gpu_bytes = kv.value.gpu;
		r_snapshot.rows.push_back(row);
	}

	r_snapshot.totals["static_memory"] = (int64_t)OS::get_singleton()->get_static_memory_usage();
	r_snapshot.totals["static_peak"] = (int64_t)OS::get_singleton()->get_static_memory_peak_usage();
	if (RenderingServer::get_singleton()) {
		r_snapshot.totals["texture_mem"] = (int64_t)RenderingServer::get_singleton()->get_rendering_info(RSE::RENDERING_INFO_TEXTURE_MEM_USED);
		r_snapshot.totals["buffer_mem"] = (int64_t)RenderingServer::get_singleton()->get_rendering_info(RSE::RENDERING_INFO_BUFFER_MEM_USED);
		r_snapshot.totals["video_mem"] = (int64_t)RenderingServer::get_singleton()->get_rendering_info(RSE::RENDERING_INFO_VIDEO_MEM_USED);
	}
	r_snapshot.totals["objects"] = (int64_t)ObjectDB::get_object_count();
	r_snapshot.totals["nodes"] = node_count;
	r_snapshot.totals["orphan_nodes"] = orphan_count;
	r_snapshot.totals["resources"] = resource_count;
	r_snapshot.totals["cpu_attributed"] = cpu_attributed;
	r_snapshot.totals["gpu_attributed"] = gpu_attributed;
	r_snapshot.totals["timestamp"] = (int64_t)Time::get_singleton()->get_unix_time_from_system();
	r_snapshot.totals["frame"] = (int64_t)Engine::get_singleton()->get_frames_drawn();
}

Vector<MemorySnapshot::Difference> MemorySnapshot::compare(const MemorySnapshot &p_before, const MemorySnapshot &p_after) {
	// Rows are matched by kind and name. Names of built-in resources contain the object id, which does not change while the object lives.
	auto key_of = [](const MemorySnapshot &p_snapshot, const Row &p_row) {
		return vformat("%d|%s", (int)p_row.kind, p_snapshot.get_string(p_row.name));
	};
	HashMap<String, const Row *> before;
	for (const Row &row : p_before.rows) {
		before[key_of(p_before, row)] = &row;
	}
	Vector<Difference> result;
	HashSet<String> seen;
	for (const Row &row : p_after.rows) {
		const String key = key_of(p_after, row);
		seen.insert(key);
		Difference d;
		d.name = p_after.get_string(row.name);
		d.type = p_after.get_string(row.type);
		d.kind = row.kind;
		d.count_after = row.count;
		d.cpu_after = row.cpu_bytes;
		d.gpu_after = row.gpu_bytes;
		HashMap<String, const Row *>::Iterator it = before.find(key);
		if (it == before.end()) {
			d.change = CHANGE_NEW;
		} else {
			d.count_before = it->value->count;
			d.cpu_before = it->value->cpu_bytes;
			d.gpu_before = it->value->gpu_bytes;
			if (d.cpu_after + d.gpu_after > d.cpu_before + d.gpu_before || d.count_after > d.count_before) {
				d.change = CHANGE_GREW;
			} else if (d.cpu_after + d.gpu_after < d.cpu_before + d.gpu_before || d.count_after < d.count_before) {
				d.change = CHANGE_SHRANK;
			}
		}
		if (d.change != CHANGE_SAME) {
			result.push_back(d);
		}
	}
	for (const Row &row : p_before.rows) {
		if (seen.has(key_of(p_before, row))) {
			continue;
		}
		Difference d;
		d.name = p_before.get_string(row.name);
		d.type = p_before.get_string(row.type);
		d.kind = row.kind;
		d.change = CHANGE_REMOVED;
		d.count_before = row.count;
		d.cpu_before = row.cpu_bytes;
		d.gpu_before = row.gpu_bytes;
		result.push_back(d);
	}
	struct Order {
		bool operator()(const Difference &p_a, const Difference &p_b) const {
			const int64_t da = p_a.get_delta();
			const int64_t db = p_b.get_delta();
			if (da != db) {
				return da > db;
			}
			return (p_a.count_after - p_a.count_before) > (p_b.count_after - p_b.count_before);
		}
	};
	result.sort_custom<Order>();
	return result;
}

Dictionary MemorySnapshot::to_dictionary() const {
	Dictionary result;
	PackedStringArray strings_array;
	for (const String &s : strings) {
		strings_array.push_back(s);
	}
	result["strings"] = strings_array;
	PackedInt64Array row_array;
	row_array.resize(rows.size() * ROW_STRIDE);
	int64_t *w = row_array.ptrw();
	for (int i = 0; i < rows.size(); i++) {
		const Row &r = rows[i];
		w[i * ROW_STRIDE + 0] = r.name;
		w[i * ROW_STRIDE + 1] = r.type;
		w[i * ROW_STRIDE + 2] = r.kind;
		w[i * ROW_STRIDE + 3] = r.count;
		w[i * ROW_STRIDE + 4] = r.refs;
		w[i * ROW_STRIDE + 5] = r.cpu_bytes;
		w[i * ROW_STRIDE + 6] = r.gpu_bytes;
	}
	result["rows"] = row_array;
	Dictionary totals_dict;
	for (const KeyValue<String, int64_t> &kv : totals) {
		totals_dict[kv.key] = kv.value;
	}
	result["totals"] = totals_dict;
	return result;
}

bool MemorySnapshot::from_dictionary(const Dictionary &p_dict, MemorySnapshot &r_snapshot) {
	r_snapshot = MemorySnapshot();
	if (!p_dict.has("strings") || !p_dict.has("rows") || !p_dict.has("totals")) {
		return false;
	}
	const PackedStringArray strings_array = p_dict["strings"];
	for (const String &s : strings_array) {
		r_snapshot.strings.push_back(s);
	}
	const PackedInt64Array row_array = p_dict["rows"];
	ERR_FAIL_COND_V(row_array.size() % ROW_STRIDE != 0, false);
	r_snapshot.rows.resize(row_array.size() / ROW_STRIDE);
	for (int i = 0; i < r_snapshot.rows.size(); i++) {
		Row &r = r_snapshot.rows.write[i];
		const int64_t *p = row_array.ptr() + i * ROW_STRIDE;
		r.name = (int)p[0];
		r.type = (int)p[1];
		r.kind = (Kind)p[2];
		r.count = p[3];
		r.refs = p[4];
		r.cpu_bytes = p[5];
		r.gpu_bytes = p[6];
	}
	const Dictionary totals_dict = p_dict["totals"];
	for (const Variant &key : totals_dict.get_key_list()) {
		r_snapshot.totals[key] = (int64_t)totals_dict[key];
	}
	return true;
}

Vector<uint8_t> MemorySnapshot::to_packed_bytes() const {
	const Dictionary dict = to_dictionary();
	int len = 0;
	Error err = encode_variant(dict, nullptr, len, false);
	ERR_FAIL_COND_V(err != OK, Vector<uint8_t>());
	Vector<uint8_t> raw;
	raw.resize(len);
	err = encode_variant(dict, raw.ptrw(), len, false);
	ERR_FAIL_COND_V(err != OK, Vector<uint8_t>());

	Vector<uint8_t> packed;
	packed.resize(4 + Compression::get_max_compressed_buffer_size(len, Compression::MODE_DEFLATE));
	uint8_t *w = packed.ptrw();
	encode_uint32((uint32_t)len, w);
	const int64_t compressed = Compression::compress(w + 4, raw.ptr(), len, Compression::MODE_DEFLATE);
	ERR_FAIL_COND_V(compressed < 0, Vector<uint8_t>());
	packed.resize(4 + compressed);
	return packed;
}

bool MemorySnapshot::from_packed_bytes(const Vector<uint8_t> &p_bytes, MemorySnapshot &r_snapshot) {
	ERR_FAIL_COND_V(p_bytes.size() < 4, false);
	const uint32_t raw_size = decode_uint32(p_bytes.ptr());
	ERR_FAIL_COND_V(raw_size == 0 || raw_size > (256u << 20), false);
	Vector<uint8_t> raw;
	raw.resize(raw_size);
	const int64_t got = Compression::decompress(raw.ptrw(), raw_size, p_bytes.ptr() + 4, p_bytes.size() - 4, Compression::MODE_DEFLATE);
	ERR_FAIL_COND_V(got != (int64_t)raw_size, false);
	Variant v;
	const Error err = decode_variant(v, raw.ptr(), raw_size, nullptr, false);
	ERR_FAIL_COND_V(err != OK || v.get_type() != Variant::DICTIONARY, false);
	return from_dictionary(v, r_snapshot);
}
