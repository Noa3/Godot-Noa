/**************************************************************************/
/*  post_process_volume.h                                                 */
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

#include "post_process_profile.h"

#include "scene/3d/node_3d.h"

// A region (or the whole scene) that applies a post-processing profile to the cameras inside it.
class PostProcessVolume3D : public Node3D {
	GDCLASS(PostProcessVolume3D, Node3D);

	bool global = true;
	Vector3 size = Vector3(10, 10, 10);
	float blend_distance = 1.0f;
	float priority = 0.0f;
	float weight = 1.0f;
	Ref<PostProcessProfile> profile;

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_global(bool p_global);
	bool is_global() const;

	void set_size(const Vector3 &p_size);
	Vector3 get_size() const;

	void set_blend_distance(float p_distance);
	float get_blend_distance() const;

	void set_priority(float p_priority);
	float get_priority() const;

	void set_weight(float p_weight);
	float get_weight() const;

	void set_profile(const Ref<PostProcessProfile> &p_profile);
	Ref<PostProcessProfile> get_profile() const;

	// Strength (0..1) with which this volume affects a point in world space.
	float get_influence_at(const Vector3 &p_point) const;
};
