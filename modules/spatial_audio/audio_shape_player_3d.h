/**************************************************************************/
/*  audio_shape_player_3d.h                                               */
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

#include "core/templates/hash_map.h"
#include "scene/3d/audio_stream_player_3d.h"

class Path3D;
#ifndef PHYSICS_3D_DISABLED
class Area3D;
#endif // PHYSICS_3D_DISABLED

// One voice for a source that is not a point: a line (a stream, a road, a coast) or a volume
// (rain, a forest, a crowd). The sound comes from the point of the shape that is nearest to
// the listener and follows it smoothly, so that one node does the work of many players.
class AudioShapePlayer3D : public AudioStreamPlayer3D {
	GDCLASS(AudioShapePlayer3D, AudioStreamPlayer3D);

public:
	enum SourceShape {
		SHAPE_PATH,
		SHAPE_BOX,
		SHAPE_SPHERE,
		SHAPE_CAPSULE,
		SHAPE_AREA,
	};

private:
	struct ListenerState {
		bool valid = false;
		uint64_t last_usec = 0;
		float distance = 0.0f;
		Vector3 direction = Vector3(0, 0, -1);
	};

	SourceShape source_shape = SHAPE_BOX;
	NodePath path;
	NodePath area;
	Vector3 size = Vector3(4, 2, 4);
	float radius = 2.0f;
	float height = 4.0f;
	float spread_radius = 0.0f;
	float follow_smoothing = 0.1f;

	HashMap<uint64_t, ListenerState> listener_states;

	Path3D *_get_path_node() const;
#ifndef PHYSICS_3D_DISABLED
	Area3D *_get_area_node() const;
#endif // PHYSICS_3D_DISABLED

	float _get_auto_spread_radius() const;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;
	void _notification(int p_what);

	virtual bool _get_emitter_for_listener(uint64_t p_listener_id, const Vector3 &p_listener_origin, ListenerEmitter &r_emitter) override;

public:
	// Nearest point of the shape to a point, in global space. Returns false if the shape is not usable (for example no path set).
	// `r_inside` is true when the point is inside a volume.
	bool get_nearest_point(const Vector3 &p_global_point, Vector3 &r_point, bool &r_inside) const;
	Vector3 _get_nearest_point_bind(const Vector3 &p_global_point) const;

	void set_source_shape(SourceShape p_shape);
	SourceShape get_source_shape() const;

	void set_path_node(const NodePath &p_path);
	NodePath get_path_node() const;

	void set_area_node(const NodePath &p_area);
	NodePath get_area_node() const;

	void set_size(const Vector3 &p_size);
	Vector3 get_size() const;

	void set_radius(float p_radius);
	float get_radius() const;

	void set_height(float p_height);
	float get_height() const;

	void set_spread_radius(float p_radius);
	float get_spread_radius() const;

	void set_follow_smoothing(float p_seconds);
	float get_follow_smoothing() const;

	AudioShapePlayer3D();
};

VARIANT_ENUM_CAST(AudioShapePlayer3D::SourceShape);
