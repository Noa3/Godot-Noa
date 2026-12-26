/**************************************************************************/
/*  sprite_sheet.cpp                                                      */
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

#include "sprite_sheet.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/2d/sprite_2d.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/bit_map.h"

TypedArray<SpriteSlice> SpriteSheet::_get_slices() const {
	TypedArray<SpriteSlice> result;
	for (const Ref<SpriteSlice> &slice : slices) {
		result.push_back(slice);
	}
	return result;
}

void SpriteSheet::_set_slices(const TypedArray<SpriteSlice> &p_slices) {
	clear_slices();
	for (int i = 0; i < p_slices.size(); i++) {
		Ref<SpriteSlice> slice = p_slices[i];
		if (slice.is_valid()) {
			add_slice(slice);
		}
	}
}

Ref<Image> SpriteSheet::_get_image() const {
	ERR_FAIL_COND_V_MSG(texture.is_null(), Ref<Image>(), "SpriteSheet has no texture.");
	Ref<Image> image = texture->get_image();
	ERR_FAIL_COND_V_MSG(image.is_null() || image->is_empty(), Ref<Image>(), "Could not read the pixels of the texture.");
	if (image->is_compressed()) {
		image = image->duplicate();
		ERR_FAIL_COND_V_MSG(image->decompress() != OK, Ref<Image>(), "The texture is compressed in a way that cannot be decompressed.");
	}
	return image;
}

void SpriteSheet::set_texture(const Ref<Texture2D> &p_texture) {
	texture = p_texture;
	emit_changed();
}

Ref<Texture2D> SpriteSheet::get_texture() const {
	return texture;
}

int SpriteSheet::get_slice_count() const {
	return slices.size();
}

Ref<SpriteSlice> SpriteSheet::get_slice(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, slices.size(), Ref<SpriteSlice>());
	return slices[p_index];
}

Ref<SpriteSlice> SpriteSheet::find_slice(const String &p_name) const {
	for (const Ref<SpriteSlice> &slice : slices) {
		if (slice->get_slice_name() == p_name) {
			return slice;
		}
	}
	return Ref<SpriteSlice>();
}

void SpriteSheet::add_slice(const Ref<SpriteSlice> &p_slice) {
	ERR_FAIL_COND(p_slice.is_null());
	slices.push_back(p_slice);
	p_slice->connect_changed(callable_mp(this, &SpriteSheet::_slice_changed));
	emit_changed();
}

void SpriteSheet::remove_slice(int p_index) {
	ERR_FAIL_INDEX(p_index, slices.size());
	slices[p_index]->disconnect_changed(callable_mp(this, &SpriteSheet::_slice_changed));
	slices.remove_at(p_index);
	emit_changed();
}

void SpriteSheet::clear_slices() {
	for (const Ref<SpriteSlice> &slice : slices) {
		slice->disconnect_changed(callable_mp(this, &SpriteSheet::_slice_changed));
	}
	slices.clear();
	emit_changed();
}

int SpriteSheet::slice_grid(const Vector2i &p_cell_size, const Vector2i &p_offset, const Vector2i &p_padding, bool p_skip_empty, const String &p_prefix, bool p_replace) {
	ERR_FAIL_COND_V_MSG(texture.is_null(), 0, "SpriteSheet has no texture.");
	ERR_FAIL_COND_V_MSG(p_cell_size.x < 1 || p_cell_size.y < 1, 0, "The cell size must be at least 1 x 1.");
	Ref<Image> image;
	if (p_skip_empty) {
		image = _get_image();
		ERR_FAIL_COND_V(image.is_null(), 0);
	}
	if (p_replace) {
		clear_slices();
	}
	const Vector2i size = Vector2i(texture->get_width(), texture->get_height());
	int added = 0;
	for (int y = p_offset.y; y + p_cell_size.y <= size.y; y += p_cell_size.y + MAX(0, p_padding.y)) {
		for (int x = p_offset.x; x + p_cell_size.x <= size.x; x += p_cell_size.x + MAX(0, p_padding.x)) {
			const Rect2i cell(Vector2i(x, y), p_cell_size);
			if (p_skip_empty && image->get_region(cell)->get_used_rect().size == Vector2i()) {
				continue;
			}
			Ref<SpriteSlice> slice;
			slice.instantiate();
			slice->set_slice_name(vformat("%s_%d", p_prefix, added));
			slice->set_rect(cell);
			add_slice(slice);
			added++;
		}
	}
	return added;
}

namespace {
struct Component {
	Rect2i rect;
};

bool rects_close(const Rect2i &a, const Rect2i &b, int p_distance) {
	return a.grow(p_distance).intersects(b);
}
} // namespace

int SpriteSheet::slice_automatic(float p_alpha_threshold, int p_min_size, int p_merge_distance, const String &p_prefix, bool p_replace) {
	Ref<Image> source = _get_image();
	ERR_FAIL_COND_V(source.is_null(), 0);
	Ref<Image> image = source->duplicate();
	image->convert(Image::FORMAT_RGBA8);
	const int w = image->get_width();
	const int h = image->get_height();
	const Vector<uint8_t> data = image->get_data();
	const uint8_t *px = data.ptr();
	const int threshold = CLAMP(int(Math::round(p_alpha_threshold * 255.0)), 0, 254);

	// Connected areas of non-transparent pixels (8 neighbors).
	Vector<uint8_t> visited;
	visited.resize(w * h);
	visited.fill(0);
	Vector<Rect2i> found;
	Vector<int> stack;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			const int start = y * w + x;
			if (visited[start] || px[start * 4 + 3] <= threshold) {
				continue;
			}
			int min_x = x, max_x = x, min_y = y, max_y = y;
			stack.clear();
			stack.push_back(start);
			visited.write[start] = 1;
			while (!stack.is_empty()) {
				const int current = stack[stack.size() - 1];
				stack.resize(stack.size() - 1);
				const int cx = current % w;
				const int cy = current / w;
				min_x = MIN(min_x, cx);
				max_x = MAX(max_x, cx);
				min_y = MIN(min_y, cy);
				max_y = MAX(max_y, cy);
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						const int nx = cx + dx;
						const int ny = cy + dy;
						if (nx < 0 || ny < 0 || nx >= w || ny >= h) {
							continue;
						}
						const int n = ny * w + nx;
						if (!visited[n] && px[n * 4 + 3] > threshold) {
							visited.write[n] = 1;
							stack.push_back(n);
						}
					}
				}
			}
			found.push_back(Rect2i(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1));
		}
	}

	// Parts that lie close together belong to one sprite (for example an arm next to a body).
	if (p_merge_distance > 0) {
		bool merged = true;
		while (merged) {
			merged = false;
			for (int i = 0; i < found.size() && !merged; i++) {
				for (int j = i + 1; j < found.size() && !merged; j++) {
					if (rects_close(found[i], found[j], p_merge_distance)) {
						found.write[i] = found[i].merge(found[j]);
						found.remove_at(j);
						merged = true;
					}
				}
			}
		}
	}

	Vector<Rect2i> kept;
	for (const Rect2i &r : found) {
		if (r.size.x >= p_min_size && r.size.y >= p_min_size) {
			kept.push_back(r);
		}
	}
	// Reading order: rows from top to bottom, left to right inside a row.
	struct ReadingOrder {
		bool operator()(const Rect2i &a, const Rect2i &b) const {
			const int ay = a.position.y + a.size.y / 2;
			const int by = b.position.y + b.size.y / 2;
			const int row_tolerance = MIN(a.size.y, b.size.y) / 2;
			if (Math::abs(ay - by) > row_tolerance) {
				return ay < by;
			}
			return a.position.x < b.position.x;
		}
	};
	kept.sort_custom<ReadingOrder>();

	if (p_replace) {
		clear_slices();
	}
	for (int i = 0; i < kept.size(); i++) {
		Ref<SpriteSlice> slice;
		slice.instantiate();
		slice->set_slice_name(vformat("%s_%d", p_prefix, i));
		slice->set_rect(kept[i]);
		add_slice(slice);
	}
	return kept.size();
}

void SpriteSheet::generate_outline(int p_index, float p_alpha_threshold, float p_epsilon) {
	ERR_FAIL_INDEX(p_index, slices.size());
	Ref<Image> image = _get_image();
	ERR_FAIL_COND(image.is_null());
	const Rect2i rect = slices[p_index]->get_rect();
	Ref<BitMap> bitmap;
	bitmap.instantiate();
	bitmap->create_from_image_alpha(image, p_alpha_threshold);
	const Vector<Vector<Vector2>> polygons = bitmap->clip_opaque_to_polygons(rect, p_epsilon);
	// The largest polygon is the sprite's outline.
	PackedVector2Array best;
	real_t best_area = -1;
	for (const Vector<Vector2> &polygon : polygons) {
		PackedVector2Array candidate;
		Rect2 bounds;
		for (int i = 0; i < polygon.size(); i++) {
			candidate.push_back(polygon[i]); // Already relative to the rectangle.
			bounds = i == 0 ? Rect2(polygon[i], Vector2()) : bounds.expand(polygon[i]);
		}
		const real_t area = bounds.get_area();
		if (area > best_area) {
			best_area = area;
			best = candidate;
		}
	}
	slices.write[p_index]->set_outline(best);
}

Ref<AtlasTexture> SpriteSheet::get_slice_texture(const String &p_name) const {
	Ref<SpriteSlice> slice = find_slice(p_name);
	ERR_FAIL_COND_V_MSG(slice.is_null(), Ref<AtlasTexture>(), vformat("No slice named \"%s\".", p_name));
	Ref<AtlasTexture> atlas;
	atlas.instantiate();
	atlas->set_atlas(texture);
	atlas->set_region(Rect2(slice->get_rect()));
	atlas->set_filter_clip(true);
	return atlas;
}

Sprite2D *SpriteSheet::create_sprite(const String &p_name) const {
	Ref<SpriteSlice> slice = find_slice(p_name);
	ERR_FAIL_COND_V_MSG(slice.is_null(), nullptr, vformat("No slice named \"%s\".", p_name));
	Sprite2D *sprite = memnew(Sprite2D);
	sprite->set_name(p_name);
	sprite->set_texture(get_slice_texture(p_name));
	// The node's origin is the slice's pivot.
	sprite->set_centered(false);
	sprite->set_offset(-slice->get_pivot() * Vector2(slice->get_rect().size));
	return sprite;
}

NinePatchRect *SpriteSheet::create_nine_patch(const String &p_name) const {
	Ref<SpriteSlice> slice = find_slice(p_name);
	ERR_FAIL_COND_V_MSG(slice.is_null(), nullptr, vformat("No slice named \"%s\".", p_name));
	NinePatchRect *patch = memnew(NinePatchRect);
	patch->set_name(p_name);
	patch->set_texture(get_slice_texture(p_name));
	const Vector4i border = slice->get_border();
	patch->set_patch_margin(SIDE_LEFT, border.x);
	patch->set_patch_margin(SIDE_TOP, border.y);
	patch->set_patch_margin(SIDE_RIGHT, border.z);
	patch->set_patch_margin(SIDE_BOTTOM, border.w);
	const Vector2 size = Vector2(slice->get_rect().size);
	patch->set_size(size);
	patch->set_position(-slice->get_pivot() * size);
	return patch;
}

void SpriteSheet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_texture", "texture"), &SpriteSheet::set_texture);
	ClassDB::bind_method(D_METHOD("get_texture"), &SpriteSheet::get_texture);
	ClassDB::bind_method(D_METHOD("_set_slices", "slices"), &SpriteSheet::_set_slices);
	ClassDB::bind_method(D_METHOD("_get_slices"), &SpriteSheet::_get_slices);

	ClassDB::bind_method(D_METHOD("get_slice_count"), &SpriteSheet::get_slice_count);
	ClassDB::bind_method(D_METHOD("get_slice", "index"), &SpriteSheet::get_slice);
	ClassDB::bind_method(D_METHOD("find_slice", "name"), &SpriteSheet::find_slice);
	ClassDB::bind_method(D_METHOD("add_slice", "slice"), &SpriteSheet::add_slice);
	ClassDB::bind_method(D_METHOD("remove_slice", "index"), &SpriteSheet::remove_slice);
	ClassDB::bind_method(D_METHOD("clear_slices"), &SpriteSheet::clear_slices);

	ClassDB::bind_method(D_METHOD("slice_grid", "cell_size", "offset", "padding", "skip_empty", "prefix", "replace"), &SpriteSheet::slice_grid, DEFVAL(Vector2i()), DEFVAL(Vector2i()), DEFVAL(true), DEFVAL("sprite"), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("slice_automatic", "alpha_threshold", "min_size", "merge_distance", "prefix", "replace"), &SpriteSheet::slice_automatic, DEFVAL(0.05), DEFVAL(4), DEFVAL(0), DEFVAL("sprite"), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("generate_outline", "index", "alpha_threshold", "epsilon"), &SpriteSheet::generate_outline, DEFVAL(0.1), DEFVAL(2.0));

	ClassDB::bind_method(D_METHOD("get_slice_texture", "name"), &SpriteSheet::get_slice_texture);
	ClassDB::bind_method(D_METHOD("create_sprite", "name"), &SpriteSheet::create_sprite);
	ClassDB::bind_method(D_METHOD("create_nine_patch", "name"), &SpriteSheet::create_nine_patch);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_texture", "get_texture");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "slices", PROPERTY_HINT_TYPE_STRING, itos(Variant::OBJECT) + "/" + itos(PROPERTY_HINT_RESOURCE_TYPE) + ":SpriteSlice"), "_set_slices", "_get_slices");
}
