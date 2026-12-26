/**************************************************************************/
/*  sprite_sheet.h                                                        */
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

#include "sprite_slice.h"

#include "core/io/resource.h"
#include "core/variant/typed_array.h"
#include "scene/resources/texture.h"

class AtlasTexture;
class NinePatchRect;
class Sprite2D;

// A texture plus named slices (rectangles with pivot, 9-slice border and outline). Slices can be
// made by a grid or automatically from the image's transparency, and turned into sprites.
class SpriteSheet : public Resource {
	GDCLASS(SpriteSheet, Resource);

	Ref<Texture2D> texture;
	Vector<Ref<SpriteSlice>> slices;

	TypedArray<SpriteSlice> _get_slices() const;
	void _set_slices(const TypedArray<SpriteSlice> &p_slices);
	Ref<Image> _get_image() const;
	void _slice_changed() { emit_changed(); }

protected:
	static void _bind_methods();

public:
	void set_texture(const Ref<Texture2D> &p_texture);
	Ref<Texture2D> get_texture() const;

	int get_slice_count() const;
	Ref<SpriteSlice> get_slice(int p_index) const;
	Ref<SpriteSlice> find_slice(const String &p_name) const;
	void add_slice(const Ref<SpriteSlice> &p_slice);
	void remove_slice(int p_index);
	void clear_slices();

	int slice_grid(const Vector2i &p_cell_size, const Vector2i &p_offset = Vector2i(), const Vector2i &p_padding = Vector2i(), bool p_skip_empty = true, const String &p_prefix = "sprite", bool p_replace = true);
	int slice_automatic(float p_alpha_threshold = 0.05, int p_min_size = 4, int p_merge_distance = 0, const String &p_prefix = "sprite", bool p_replace = true);
	void generate_outline(int p_index, float p_alpha_threshold = 0.1, float p_epsilon = 2.0);

	Ref<AtlasTexture> get_slice_texture(const String &p_name) const;
	Sprite2D *create_sprite(const String &p_name) const;
	NinePatchRect *create_nine_patch(const String &p_name) const;
};
