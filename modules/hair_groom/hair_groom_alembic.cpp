/**************************************************************************/
/*  hair_groom_alembic.cpp                                                */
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

#include "hair_groom_formats.h"

#include "core/io/file_access.h"

// Reads the curves of an Alembic file (.abc) in the Ogawa layout, which is what every tool has written since Alembic 1.5.
//
// The layout is described by the Alembic project (BSD-3-Clause, Sony Pictures Imageworks and Industrial Light & Magic,
// https://github.com/alembic/alembic, lib/Alembic/Ogawa and lib/Alembic/AbcCoreOgawa). This is a new, small reader written for
// this one purpose; no Alembic code is used. It reads:
//  - the object tree, with the transforms of Xform objects (translate, scale, rotate, rotateX/Y/Z and matrix operations);
//  - Curves objects: P, nVertices and width (per point, per curve or constant, plain or as a ".vals" compound);
//  - the first sample of everything. Animated grooms are read at their first frame.
// The control points of a curve are the strand's points. Alembic has no up axis: the file is taken as y up.
//
// Layout in short. The file is a tree of groups and data blocks. A group is a count and that many 64 bit positions, the top bit
// of a position tells a data block from a group. An object is a group: child 0 is the group of its properties, then one group per
// child object, then (when there are children) a data block with their names. A compound property is a group with one child per
// property and a last data block with their headers. Array and scalar properties are groups with one data block per sample, which
// starts with a 16 byte key; arrays add a block of dimensions after each sample.

namespace {

class OgawaFile {
public:
	struct Child {
		bool is_data = false;
		uint64_t pos = 0;
	};

private:
	Ref<FileAccess> file;
	uint64_t size = 0;

public:
	Error open(const String &p_path, uint64_t &r_root, String &r_error) {
		file = FileAccess::open(p_path, FileAccess::READ);
		if (file.is_null()) {
			r_error = "The file cannot be opened.";
			return ERR_FILE_CANT_OPEN;
		}
		size = file->get_length();
		uint8_t head[16];
		if (size < 16 || file->get_buffer(head, 16) != 16) {
			r_error = "The file is too small to be an Alembic file.";
			return ERR_FILE_CORRUPT;
		}
		if (memcmp(head, "Ogawa", 5) != 0) {
			if (memcmp(head + 1, "HDF", 3) == 0) {
				r_error = "This is an Alembic file in the old HDF5 layout, which is not supported. Export it again as Ogawa, or convert it with abcconvert.";
			} else {
				r_error = "This is not an Alembic file.";
			}
			return ERR_FILE_UNRECOGNIZED;
		}
		if (head[5] != 0xFF) {
			r_error = "The Alembic file was not closed properly (it is not finished).";
			return ERR_FILE_CORRUPT;
		}
		memcpy(&r_root, head + 8, 8);
		return OK;
	}

	bool read_group(uint64_t p_pos, LocalVector<Child> &r_children) {
		r_children.clear();
		if (p_pos == 0) {
			return true;
		}
		if (p_pos + 8 > size) {
			return false;
		}
		file->seek(p_pos);
		const uint64_t count = file->get_64();
		if (count > (size - p_pos - 8) / 8) {
			return false;
		}
		r_children.resize(count);
		for (uint64_t i = 0; i < count; i++) {
			const uint64_t v = file->get_64();
			r_children[i].is_data = (v >> 63) != 0;
			r_children[i].pos = v & 0x7FFFFFFFFFFFFFFFULL;
		}
		return !file->get_error();
	}

	bool read_data(uint64_t p_pos, Vector<uint8_t> &r_bytes) {
		r_bytes.clear();
		if (p_pos == 0) {
			return true;
		}
		if (p_pos + 8 > size) {
			return false;
		}
		file->seek(p_pos);
		const uint64_t n = file->get_64();
		if (n > size - p_pos - 8) {
			return false;
		}
		r_bytes.resize(n);
		return n == 0 || file->get_buffer(r_bytes.ptrw(), n) == n;
	}
};

struct ByteReader {
	const uint8_t *p;
	size_t n;
	size_t pos = 0;
	bool ok = true;

	ByteReader(const Vector<uint8_t> &p_bytes, size_t p_length) :
			p(p_bytes.ptr()), n(p_length) {}

	uint32_t read(int p_bytes) {
		if (pos + p_bytes > n) {
			ok = false;
			return 0;
		}
		uint32_t v = 0;
		memcpy(&v, p + pos, p_bytes);
		pos += p_bytes;
		return v;
	}
	uint32_t read_hinted(int p_hint) { return read(p_hint == 0 ? 1 : (p_hint == 1 ? 2 : 4)); }
	String read_string(size_t p_size) {
		if (pos + p_size > n) {
			ok = false;
			return String();
		}
		const String s = String::utf8((const char *)p + pos, (int)p_size);
		pos += p_size;
		return s;
	}
};

enum Pod {
	POD_BOOL = 0,
	POD_UINT8 = 1,
	POD_INT32 = 6,
	POD_UINT32 = 5,
	POD_FLOAT32 = 10,
	POD_FLOAT64 = 11,
};

struct PropertyHeader {
	String name;
	int type = 0; // 0 compound, 1 scalar, 2 and 3 arrays.
	int pod = 0;
	int extent = 1;
};

enum XformOp {
	XFORM_SCALE = 0,
	XFORM_TRANSLATE = 1,
	XFORM_ROTATE = 2,
	XFORM_MATRIX = 3,
	XFORM_ROTATE_X = 4,
	XFORM_ROTATE_Y = 5,
	XFORM_ROTATE_Z = 6,
};

class AlembicReader {
	OgawaFile ogawa;
	Vector<String> indexed_meta;
	HairGroomFormats::Scene *scene = nullptr;
	String error;
	int curve_objects = 0;

	static int pod_size(int p_pod) {
		switch (p_pod) {
			case POD_BOOL:
			case POD_UINT8:
				return 1;
			case 2: // int8
				return 1;
			case 3:
			case 4: // 16 bit
			case 9: // half
				return 2;
			case POD_INT32:
			case POD_UINT32:
			case POD_FLOAT32:
				return 4;
			default:
				return 8;
		}
	}

	bool parse_property_headers(const Vector<uint8_t> &p_bytes, Vector<PropertyHeader> &r_headers) {
		ByteReader r(p_bytes, p_bytes.size());
		while (r.ok && r.pos < r.n) {
			const uint32_t info = r.read(4);
			PropertyHeader h;
			h.type = info & 3;
			const int hint = (info >> 2) & 3;
			if (h.type != 0) {
				h.pod = (info >> 4) & 0xF;
				h.extent = (info >> 12) & 0xFF;
				r.read_hinted(hint); // The index of the next sample.
				if (info & 0x200) {
					r.read_hinted(hint); // First and last changed sample.
					r.read_hinted(hint);
				}
				if (info & 0x100) {
					r.read_hinted(hint); // Time sampling.
				}
			}
			const uint32_t name_size = r.read_hinted(hint);
			h.name = r.read_string(name_size);
			if (((info >> 20) & 0xFF) == 0xFF) {
				const uint32_t meta_size = r.read_hinted(hint);
				[[maybe_unused]] const String skipped = r.read_string(meta_size);
			}
			if (!r.ok) {
				return false;
			}
			r_headers.push_back(h);
		}
		return r.ok;
	}

	// The properties of a compound: their headers and their groups.
	bool read_compound(uint64_t p_pos, Vector<PropertyHeader> &r_headers, LocalVector<OgawaFile::Child> &r_children) {
		r_headers.clear();
		if (!ogawa.read_group(p_pos, r_children)) {
			return false;
		}
		if (r_children.is_empty()) {
			return true;
		}
		const OgawaFile::Child &last = r_children[r_children.size() - 1];
		if (!last.is_data) {
			return false;
		}
		Vector<uint8_t> bytes;
		if (!ogawa.read_data(last.pos, bytes) || !parse_property_headers(bytes, r_headers)) {
			return false;
		}
		return (uint32_t)r_headers.size() + 1 == r_children.size();
	}

	// Finds a property of a compound. True when it is there and fits the wanted type (-1: any).
	bool find_property(uint64_t p_compound, const String &p_name, PropertyHeader &r_header, uint64_t &r_pos) {
		Vector<PropertyHeader> headers;
		LocalVector<OgawaFile::Child> children;
		if (p_compound == 0 || !read_compound(p_compound, headers, children)) {
			return false;
		}
		for (int i = 0; i < headers.size(); i++) {
			if (headers[i].name == p_name && !children[i].is_data) {
				r_header = headers[i];
				r_pos = children[i].pos;
				return true;
			}
		}
		return false;
	}

	// The first sample of a scalar or array property, without its key.
	bool read_sample(uint64_t p_property, Vector<uint8_t> &r_payload) {
		LocalVector<OgawaFile::Child> children;
		if (!ogawa.read_group(p_property, children) || children.is_empty() || !children[0].is_data) {
			return false;
		}
		Vector<uint8_t> bytes;
		if (!ogawa.read_data(children[0].pos, bytes) || bytes.size() < 16) {
			return false;
		}
		r_payload = bytes.slice(16);
		return true;
	}

	bool read_floats(uint64_t p_compound, const String &p_name, Vector<float> &r_out) {
		PropertyHeader h;
		uint64_t pos;
		Vector<uint8_t> payload;
		if (!find_property(p_compound, p_name, h, pos) || h.type == 0 || !read_sample(pos, payload)) {
			return false;
		}
		if (h.pod == POD_FLOAT32) {
			r_out.resize(payload.size() / 4);
			memcpy(r_out.ptrw(), payload.ptr(), r_out.size() * 4);
		} else if (h.pod == POD_FLOAT64) {
			r_out.resize(payload.size() / 8);
			for (int i = 0; i < r_out.size(); i++) {
				double d;
				memcpy(&d, payload.ptr() + i * 8, 8);
				r_out.write[i] = d;
			}
		} else {
			return false;
		}
		return true;
	}

	bool read_ints(uint64_t p_compound, const String &p_name, Vector<int> &r_out) {
		PropertyHeader h;
		uint64_t pos;
		Vector<uint8_t> payload;
		if (!find_property(p_compound, p_name, h, pos) || h.type == 0 || (h.pod != POD_INT32 && h.pod != POD_UINT32) || !read_sample(pos, payload)) {
			return false;
		}
		r_out.resize(payload.size() / 4);
		memcpy(r_out.ptrw(), payload.ptr(), r_out.size() * 4);
		return true;
	}

	Transform3D op_transform(int p_type, const double *p_channels) {
		Transform3D t;
		switch (p_type) {
			case XFORM_SCALE: {
				t.basis.scale(Vector3(p_channels[0], p_channels[1], p_channels[2]));
			} break;
			case XFORM_TRANSLATE: {
				t.origin = Vector3(p_channels[0], p_channels[1], p_channels[2]);
			} break;
			case XFORM_ROTATE: {
				const Vector3 axis(p_channels[0], p_channels[1], p_channels[2]);
				if (axis.length_squared() > CMP_EPSILON) {
					t.basis = Basis(axis.normalized(), Math::deg_to_rad(p_channels[3]));
				}
			} break;
			case XFORM_MATRIX: {
				// Alembic stores the matrix for row vectors: the translation is in the last row.
				Basis basis;
				for (int r = 0; r < 3; r++) {
					for (int c = 0; c < 3; c++) {
						basis.rows[r][c] = p_channels[c * 4 + r];
					}
				}
				t = Transform3D(basis, Vector3(p_channels[12], p_channels[13], p_channels[14]));
			} break;
			default: {
				Vector3 axis;
				axis[p_type - XFORM_ROTATE_X] = 1.0;
				t.basis = Basis(axis, Math::deg_to_rad(p_channels[0]));
			} break;
		}
		return t;
	}

	static int channel_count(int p_type) {
		switch (p_type) {
			case XFORM_SCALE:
			case XFORM_TRANSLATE:
				return 3;
			case XFORM_ROTATE:
				return 4;
			case XFORM_MATRIX:
				return 16;
			default:
				return 1;
		}
	}

	void read_xform(uint64_t p_properties, Transform3D &r_local, bool &r_inherits) {
		r_local = Transform3D();
		r_inherits = true;
		PropertyHeader h;
		uint64_t xform;
		if (!find_property(p_properties, ".xform", h, xform) || h.type != 0) {
			return;
		}
		uint64_t pos;
		Vector<uint8_t> payload;
		if (find_property(xform, ".inherits", h, pos) && h.type != 0 && read_sample(pos, payload) && !payload.is_empty()) {
			r_inherits = payload[0] != 0;
		}
		Vector<uint8_t> ops;
		if (!find_property(xform, ".ops", h, pos) || h.type == 0 || !read_sample(pos, ops)) {
			return;
		}
		if (!find_property(xform, ".vals", h, pos) || h.type == 0 || h.pod != POD_FLOAT64 || !read_sample(pos, payload)) {
			return;
		}
		const int value_count = payload.size() / 8;
		Vector<double> values;
		values.resize(value_count);
		memcpy(values.ptrw(), payload.ptr(), value_count * 8);
		int at = 0;
		for (int i = 0; i < ops.size(); i++) {
			const int type = ops[i] >> 4;
			if (type > XFORM_ROTATE_Z) {
				WARN_PRINT("Alembic: an unknown transform operation was ignored.");
				return;
			}
			const int channels = channel_count(type);
			if (at + channels > value_count) {
				return;
			}
			r_local = r_local * op_transform(type, values.ptr() + at);
			at += channels;
		}
	}

	void read_curves(uint64_t p_properties, const Transform3D &p_transform) {
		PropertyHeader h;
		uint64_t geom;
		if (!find_property(p_properties, ".geom", h, geom) || h.type != 0) {
			return;
		}
		Vector<float> p;
		Vector<int> counts;
		if (!read_floats(geom, "P", p) || !read_ints(geom, "nVertices", counts)) {
			WARN_PRINT("Alembic: a curves object without positions or curve counts was skipped.");
			return;
		}
		const int point_count = p.size() / 3;
		int64_t total = 0;
		for (const int c : counts) {
			total += MAX(c, 0);
		}
		if (total != point_count) {
			WARN_PRINT(vformat("Alembic: a curves object has %d points but its curve counts add up to %d. It was skipped.", point_count, total));
			return;
		}
		HairGroomFormats::CurveSet set;
		set.counts = counts;
		set.points.resize(point_count);
		Vector3 *dst = set.points.ptrw();
		for (int i = 0; i < point_count; i++) {
			dst[i] = Vector3(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
		}
		// The width is a plain array, or a compound with the values and (sometimes) indices into them.
		Vector<float> widths;
		uint64_t width_pos;
		if (find_property(geom, "width", h, width_pos)) {
			if (h.type == 0) {
				read_floats(width_pos, ".vals", widths);
				Vector<int> indices;
				if (!widths.is_empty() && read_ints(width_pos, ".indices", indices)) {
					Vector<float> expanded;
					expanded.resize(indices.size());
					for (int i = 0; i < indices.size(); i++) {
						expanded.write[i] = widths[CLAMP(indices[i], 0, widths.size() - 1)];
					}
					widths = expanded;
				}
			} else {
				read_floats(geom, "width", widths);
			}
		}
		set.widths = HairGroomFormats::expand_widths(widths, set.counts, point_count);
		set.transform = p_transform;
		scene->curves.push_back(set);
		curve_objects++;
	}

	struct ObjectHeader {
		String name;
		String meta;
	};

	bool read_object_headers(const Vector<uint8_t> &p_bytes, Vector<ObjectHeader> &r_headers) {
		if (p_bytes.size() < 32) {
			return true;
		}
		ByteReader r(p_bytes, p_bytes.size() - 32); // The last 32 bytes are a hash.
		while (r.ok && r.pos < r.n) {
			ObjectHeader h;
			h.name = r.read_string(r.read(4));
			const uint32_t meta_index = r.read(1);
			if (meta_index == 0xFF) {
				h.meta = r.read_string(r.read(4));
			} else if (meta_index < (uint32_t)indexed_meta.size()) {
				h.meta = indexed_meta[meta_index];
			}
			if (r.ok) {
				r_headers.push_back(h);
			}
		}
		return r.ok;
	}

	void walk(uint64_t p_object, const String &p_meta, const Transform3D &p_parent, int p_depth) {
		if (p_depth > 256) {
			return;
		}
		LocalVector<OgawaFile::Child> children;
		if (!ogawa.read_group(p_object, children) || children.is_empty()) {
			return;
		}
		Transform3D world = p_parent;
		if (!children[0].is_data) {
			if (p_meta.contains("AbcGeom_Xform")) {
				Transform3D local;
				bool inherits;
				read_xform(children[0].pos, local, inherits);
				world = inherits ? p_parent * local : local;
			} else if (p_meta.contains("AbcGeom_Curve")) {
				read_curves(children[0].pos, p_parent);
			}
		}
		if (children.size() >= 2 && children[children.size() - 1].is_data) {
			Vector<uint8_t> bytes;
			Vector<ObjectHeader> headers;
			if (ogawa.read_data(children[children.size() - 1].pos, bytes) && read_object_headers(bytes, headers)) {
				for (int i = 0; i < headers.size() && 1 + i < (int)children.size() - 1; i++) {
					walk(children[1 + i].pos, headers[i].meta, world, p_depth + 1);
				}
			}
		}
	}

public:
	String get_error() const { return error; }

	Error read(const String &p_path, HairGroomFormats::Scene &r_scene) {
		scene = &r_scene;
		uint64_t root_pos;
		Error err = ogawa.open(p_path, root_pos, error);
		if (err != OK) {
			return err;
		}
		LocalVector<OgawaFile::Child> root;
		if (!ogawa.read_group(root_pos, root) || root.size() < 6 || root[2].is_data || !root[5].is_data) {
			error = "The file is damaged (the root of the object tree is missing).";
			return ERR_FILE_CORRUPT;
		}
		Vector<uint8_t> meta_bytes;
		if (!ogawa.read_data(root[5].pos, meta_bytes)) {
			error = "The file is damaged (the metadata is unreadable).";
			return ERR_FILE_CORRUPT;
		}
		indexed_meta.push_back(String()); // Index 0 is the empty string.
		for (int i = 0; i < meta_bytes.size();) {
			const int n = meta_bytes[i++];
			if (i + n > meta_bytes.size()) {
				break;
			}
			indexed_meta.push_back(String::utf8((const char *)meta_bytes.ptr() + i, n));
			i += n;
		}
		r_scene.up_axis = 'Y';
		r_scene.meters_per_unit = 1.0;
		walk(root[2].pos, String(), Transform3D(), 0);
		return OK;
	}
};

} // namespace

Error HairGroomFormats::load_alembic(const String &p_path, Scene &r_scene) {
	AlembicReader reader;
	const Error err = reader.read(p_path, r_scene);
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Cannot read the Alembic file '%s': %s", p_path, reader.get_error()));
	return OK;
}
