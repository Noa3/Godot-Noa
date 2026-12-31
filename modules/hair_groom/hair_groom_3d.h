/**************************************************************************/
/*  hair_groom_3d.h                                                       */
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

#include "hair_groom.h"

#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"

class MeshInstance3D;

// Draws a HairGroom with StrandHairMaterial and switches between levels of detail by distance: the full groom near the camera,
// then fewer and wider strands (spread evenly over the head, with the same baked occlusion) farther away.
class HairGroom3D : public Node3D {
	GDCLASS(HairGroom3D, Node3D);

public:
	enum ShadowCasting {
		SHADOWS_OFF,
		SHADOWS_ON,
	};

private:
	// A level is never wider than this many times the full strands, however few strands it keeps.
	static constexpr float MAX_WIDTH_BOOST = 4.0;

	Ref<HairGroom> groom;
	Ref<Material> material;
	float strand_width = 0.0;
	float tip_width_scale = 0.1;
	bool occlusion = true;
	float occlusion_cell_size = 0.003;
	int lod_levels = 3;
	float lod_distance = 3.0;
	float lod_strand_ratio = 0.3;
	float lod_fade_margin = 0.0;
	ShadowCasting shadow_casting = SHADOWS_OFF;

	LocalVector<MeshInstance3D *> instances;
	PackedInt32Array level_strand_counts;
	bool rebuild_queued = false;

	void _clear();
	void _queue_rebuild();
	void _on_groom_changed();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_groom(const Ref<HairGroom> &p_groom);
	Ref<HairGroom> get_groom() const { return groom; }
	void set_material(const Ref<Material> &p_material);
	Ref<Material> get_material() const { return material; }
	void set_strand_width(float p_width);
	float get_strand_width() const { return strand_width; }
	void set_tip_width_scale(float p_scale);
	float get_tip_width_scale() const { return tip_width_scale; }
	void set_occlusion(bool p_enabled);
	bool has_occlusion() const { return occlusion; }
	void set_occlusion_cell_size(float p_size);
	float get_occlusion_cell_size() const { return occlusion_cell_size; }
	void set_lod_levels(int p_levels);
	int get_lod_levels() const { return lod_levels; }
	void set_lod_distance(float p_distance);
	float get_lod_distance() const { return lod_distance; }
	void set_lod_strand_ratio(float p_ratio);
	float get_lod_strand_ratio() const { return lod_strand_ratio; }
	void set_lod_fade_margin(float p_margin);
	float get_lod_fade_margin() const { return lod_fade_margin; }
	void set_shadow_casting(ShadowCasting p_mode);
	ShadowCasting get_shadow_casting() const { return shadow_casting; }

	// Builds the meshes now. Normally this happens by itself, once, after a setting changed.
	void rebuild();
	PackedInt32Array get_level_strand_counts() const { return level_strand_counts; }
	int get_built_level_count() const { return instances.size(); }
	MeshInstance3D *get_level_instance(int p_level) const;

	HairGroom3D() {}
	~HairGroom3D() {}
};

VARIANT_ENUM_CAST(HairGroom3D::ShadowCasting);
