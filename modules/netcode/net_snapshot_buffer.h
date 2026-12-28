/**************************************************************************/
/*  net_snapshot_buffer.h                                                 */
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

#include "core/object/ref_counted.h"
#include "core/templates/local_vector.h"
#include "core/variant/array.h"
#include "core/variant/typed_array.h"

// Time stamped states of one networked object, and the math to read a state at any time between them.
// Used for rendering remote objects a little in the past (snapshot interpolation).
class NetSnapshotBuffer : public RefCounted {
	GDCLASS(NetSnapshotBuffer, RefCounted);

public:
	struct Snapshot {
		double time = 0.0;
		Array values;
	};

private:
	LocalVector<Snapshot> snapshots; // Sorted by time, oldest first.
	int capacity = 64;
	double max_extrapolation = 0.25;
	double teleport_distance = 0.0;
	PackedInt32Array angle_indices;

	static void _bind_methods();

public:
	static Variant interpolate_values(const Variant &p_from, const Variant &p_to, double p_weight, double p_teleport_distance = 0.0);
	static Variant extrapolate_values(const Variant &p_prev, const Variant &p_last, double p_prev_time, double p_last_time, double p_time);

	void set_capacity(int p_capacity);
	int get_capacity() const { return capacity; }
	void set_max_extrapolation(double p_seconds);
	double get_max_extrapolation() const { return max_extrapolation; }
	void set_teleport_distance(double p_distance);
	double get_teleport_distance() const { return teleport_distance; }

	void set_angle_indices(const PackedInt32Array &p_indices) { angle_indices = p_indices; }
	PackedInt32Array get_angle_indices() const { return angle_indices; }

	void push(double p_time, const Array &p_values);
	Array sample(double p_time) const;
	bool has_samples_around(double p_time) const;
	int get_size() const { return snapshots.size(); }
	double get_oldest_time() const;
	double get_newest_time() const;
	void trim_before(double p_time);
	void clear();
};
