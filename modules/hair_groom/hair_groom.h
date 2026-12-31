/**************************************************************************/
/*  hair_groom.h                                                          */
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

#include "core/io/resource.h"
#include "core/math/aabb.h"
#include "core/math/transform_3d.h"
#include "core/variant/typed_array.h"

class ArrayMesh;
class Image;

// A groom: many hair strands, each a polyline from the root to the tip, in meters and in the groom's own space.
// Made by a hair tool (Blender, Maya, Houdini, XGen, ...), read from Alembic (.abc, Ogawa) or USD (.usda), and turned into the
// ribbon mesh that StrandHairMaterial shades.
class HairGroom : public Resource {
	GDCLASS(HairGroom, Resource);

public:
	enum UpAxis {
		UP_AXIS_AUTO,
		UP_AXIS_Y,
		UP_AXIS_Z,
	};

	struct LoadOptions {
		float scale = 1.0;
		UpAxis up_axis = UP_AXIS_AUTO;
		bool apply_units = true;
	};

	// Settings of build_ribbon_mesh().
	struct MeshOptions {
		float width = 0.0; // Meters at the root, 0 = use the widths of the groom, else DEFAULT_WIDTH.
		float width_scale = 1.0;
		float tip_width_scale = 0.1;
		bool has_center = false;
		Vector3 center;
		bool occlusion = true;
		float occlusion_cell_size = 0.003;
		bool dynamic = false; // The vertices will be updated by the rendering server later (hair simulation).
	};

	// Settings of build_card_mesh().
	struct CardOptions {
		float card_width = 0.02; // Meters: the edge of the grid cell whose strands share one card, and the width of a full card.
		int points_per_card = 8;
		int layers = 3; // Cards over each other: a base layer and thinner, denser ones on top (1 to MAX_CARD_LAYERS).
		float layer_gap = 0.0; // Meters between layers, 0 = a fraction of card_width.
		float tip_width_scale = 0.8;
		bool has_center = false;
		Vector3 center;
		bool occlusion = true;
		float occlusion_cell_size = 0.003;
	};

	// The default of StrandHairMaterial.strand_width.
	static constexpr float DEFAULT_WIDTH = 0.00028;
	static constexpr int MAX_CARD_LAYERS = 4;

private:
	PackedInt32Array strand_offsets;
	PackedVector3Array points;
	PackedFloat32Array widths;

	mutable bool aabb_valid = false;
	mutable AABB aabb;

protected:
	static void _bind_methods();

public:
	void set_strand_offsets(const PackedInt32Array &p_offsets);
	PackedInt32Array get_strand_offsets() const { return strand_offsets; }
	void set_points(const PackedVector3Array &p_points);
	PackedVector3Array get_points() const { return points; }
	void set_widths(const PackedFloat32Array &p_widths);
	PackedFloat32Array get_widths() const { return widths; }

	// True when the arrays agree: offsets grow from 0 to the point count and widths are empty or one per point.
	bool is_valid() const;

	int get_strand_count() const;
	int get_point_count() const { return points.size(); }
	int get_strand_point_count(int p_strand) const;
	PackedVector3Array get_strand_points(int p_strand) const;
	float get_strand_length(int p_strand) const;
	float get_average_strand_length() const;
	float get_average_width() const;
	AABB get_aabb() const;

	Ref<HairGroom> get_resampled(int p_points_per_strand) const;
	Ref<HairGroom> get_thinned(int p_max_strands) const;
	Ref<HairGroom> get_transformed(const Transform3D &p_transform) const;

	Ref<ArrayMesh> build_ribbon_mesh(const Dictionary &p_options = Dictionary()) const;
	// p_strands: the strands to build (null = all). p_occlusion: one value per point of this groom (null = computed from the options).
	Ref<ArrayMesh> build_ribbon_mesh_with(const MeshOptions &p_options, const PackedInt32Array *p_strands = nullptr, const PackedFloat32Array *p_occlusion = nullptr) const;
	// Flat cards for far distances: one strip per group of strands, textured with make_card_image(). COLOR holds the occlusion as gray.
	Ref<ArrayMesh> build_card_mesh(const Dictionary &p_options = Dictionary()) const;
	Ref<ArrayMesh> build_card_mesh_with(const CardOptions &p_options, const PackedFloat32Array *p_occlusion = nullptr) const;
	int get_card_count(float p_card_width, int p_layers = 3) const;
	static Ref<Image> make_card_image(int p_width = 128, int p_height = 256, int p_strand_lines = 24);
	Vector3 get_root_center() const;
	// How open the hair is at each point (1 = open, 0.1 = deepest): what build_ribbon_mesh() puts in COLOR.a.
	PackedFloat32Array compute_occlusion(float p_cell_size, const Vector3 &p_center, bool p_use_center) const;
	PackedFloat32Array _compute_occlusion_bound(float p_cell_size, const Variant &p_center) const {
		return compute_occlusion(p_cell_size, p_center.get_type() == Variant::VECTOR3 ? (Vector3)p_center : Vector3(), p_center.get_type() == Variant::VECTOR3);
	}
	// Strands spread evenly over the groom (by the positions of their roots), for thinning and levels of detail.
	PackedInt32Array get_strand_selection(int p_count) const;

	static Ref<HairGroom> load_from_file(const String &p_path, const Dictionary &p_options = Dictionary());
	static Ref<HairGroom> load_from_file_with(const String &p_path, const LoadOptions &p_options, Error *r_error = nullptr);
	static PackedStringArray get_supported_extensions();

	HairGroom() {}
};

VARIANT_ENUM_CAST(HairGroom::UpAxis);
