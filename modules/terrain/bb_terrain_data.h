/**************************************************************************/
/*  bb_terrain_data.h                                                     */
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

#include "core/io/image.h"
#include "core/io/resource.h"
#include "core/math/color.h"
#include "core/math/rect2i.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/templates/vector.h"

// Godot-Noa: the height map and the texture weights of a BBTerrain.
// Heights are stored as one float per vertex. The splat map stores four texture weights (RGBA, one byte each) per vertex.
// Vertex (x, z) lies at local position (x * cell_size, height, z * cell_size).
class BBTerrainData : public Resource {
	GDCLASS(BBTerrainData, Resource);

public:
	enum BrushMode {
		BRUSH_RAISE,
		BRUSH_LOWER,
		BRUSH_SMOOTH,
		BRUSH_FLATTEN,
		BRUSH_PAINT,
	};

	static constexpr int MIN_RESOLUTION = 3;
	static constexpr int MAX_RESOLUTION = 8193;

private:
	int resolution = 0;
	float cell_size = 1.0f;
	Vector<float> heights;
	Vector<uint8_t> splat;
	float min_height = 0.0f;
	float max_height = 0.0f;
	bool range_dirty = false;

	void _update_range();
	void _reset_splat();
	void _ensure_splat_size();

protected:
	static void _bind_methods();

public:
	void create(int p_resolution, float p_cell_size = 1.0f, float p_base_height = 0.0f);
	bool is_valid() const { return resolution >= MIN_RESOLUTION && heights.size() == resolution * resolution; }

	int get_resolution() const { return resolution; }
	void set_resolution(int p_resolution);
	void resize(int p_resolution);
	void set_cell_size(float p_cell_size);
	float get_cell_size() const { return cell_size; }
	Vector2 get_size() const;

	void set_heights(const Vector<float> &p_heights);
	Vector<float> get_heights() const { return heights; }
	void set_splat_bytes(const Vector<uint8_t> &p_splat);
	Vector<uint8_t> get_splat_bytes();

	float get_height(int p_x, int p_z) const;
	void set_height(int p_x, int p_z, float p_height);
	float get_height_bilinear(const Vector2 &p_cell) const;
	float get_height_at_position(const Vector2 &p_local_xz) const;
	Vector3 get_normal(int p_x, int p_z) const;
	float get_min_height();
	float get_max_height();

	Color get_splat(int p_x, int p_z);
	void set_splat(int p_x, int p_z, const Color &p_weights);
	void fill_splat(int p_layer);

	void import_heightmap(const Ref<Image> &p_image, float p_min_height, float p_max_height);
	Ref<Image> get_height_image() const;
	Ref<Image> get_splat_image();
	Ref<Image> get_normal_image() const;

	// Region access (used by the editor for undo). A region is clipped to the grid; the arrays are row by row.
	Rect2i clip_region(const Rect2i &p_region) const;
	Vector<float> get_height_region(const Rect2i &p_region) const;
	void set_height_region(const Rect2i &p_region, const Vector<float> &p_heights);
	Vector<uint8_t> get_splat_region(const Rect2i &p_region);
	void set_splat_region(const Rect2i &p_region, const Vector<uint8_t> &p_splat);

	// One brush dab at a local position (x, z in meters). p_strength is meters for raise and lower, a fraction (0..1) for the other modes.
	// p_falloff 0 gives a hard edge, 1 a fully soft one. Returns the changed cell region (empty when nothing was hit).
	Rect2i apply_brush(BrushMode p_mode, const Vector2 &p_local_xz, float p_radius, float p_strength, float p_falloff, int p_layer = 0, float p_target_height = 0.0f);

	Vector3 intersect_ray(const Vector3 &p_origin, const Vector3 &p_direction, float p_max_distance = 100000.0f);
	void notify_changed();
};

VARIANT_ENUM_CAST(BBTerrainData::BrushMode);
