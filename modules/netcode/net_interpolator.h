/**************************************************************************/
/*  net_interpolator.h                                                    */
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

#include "net_snapshot_buffer.h"

#include "scene/main/node.h"

// Shows a remote object smoothly: keeps the states received from the server and draws the object a short time in
// the past, between two of them. Put it next to the object (as a child), list the properties, and feed it states
// (by hand or from a MultiplayerSynchronizer).
class NetInterpolator : public Node {
	GDCLASS(NetInterpolator, Node);

private:
	NodePath target_path = NodePath("..");
	PackedStringArray properties;
	PackedStringArray angle_properties;
	NodePath synchronizer_path;
	double interpolation_delay = 0.1;
	double max_extrapolation = 0.25;
	double teleport_distance = 0.0;
	bool enabled = true;
	bool skip_authority = true;

	Ref<NetSnapshotBuffer> buffer;
	Array last_applied;
	Array authoritative;
	bool has_applied = false;
	bool took_interpolation = false; // Set the target's physics interpolation to Off (restored on exit).
	ObjectID took_interpolation_target;
	int starved_frames = 0;
	ObjectID synchronizer_id;

	Vector<Vector<StringName>> _property_paths() const;
	Node *_get_target() const;
	double _now() const;
	void _connect_synchronizer();
	void _disconnect_synchronizer();
	void _on_synchronized();
	void _refresh_buffer_settings();
	bool _is_local_owner() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_target_path(const NodePath &p_path);
	NodePath get_target_path() const { return target_path; }
	void set_properties(const PackedStringArray &p_properties);
	PackedStringArray get_properties() const { return properties; }
	void set_angle_properties(const PackedStringArray &p_properties);
	PackedStringArray get_angle_properties() const { return angle_properties; }
	void set_synchronizer_path(const NodePath &p_path);
	NodePath get_synchronizer_path() const { return synchronizer_path; }
	void set_interpolation_delay(double p_seconds);
	double get_interpolation_delay() const { return interpolation_delay; }
	void set_max_extrapolation(double p_seconds);
	double get_max_extrapolation() const { return max_extrapolation; }
	void set_teleport_distance(double p_distance);
	double get_teleport_distance() const { return teleport_distance; }
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_skip_authority(bool p_skip);
	bool is_skip_authority() const { return skip_authority; }

	void push_values(const Array &p_values, double p_server_time = -1.0);
	void capture_target(double p_server_time = -1.0);
	Ref<NetSnapshotBuffer> get_buffer() const { return buffer; }
	double get_render_time() const;
	int get_starved_frames() const { return starved_frames; }
	void apply_at(double p_time);

	NetInterpolator();
};
