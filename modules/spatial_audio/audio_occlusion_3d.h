/**************************************************************************/
/*  audio_occlusion_3d.h                                                  */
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
#include "scene/3d/audio_source_modifier_3d.h"

// Makes the sound of the parent AudioStreamPlayer3D quieter and duller when walls are between the listener and the sound.
// Rays through the physics world count the walls. The number of queries per frame is limited, and the result changes smoothly.
class AudioOcclusion3D : public AudioSourceModifier3D {
	GDCLASS(AudioOcclusion3D, AudioSourceModifier3D);

	struct ListenerState {
		bool valid = false;
		uint64_t last_usec = 0;
		uint64_t next_update_frame = 0;
		float target = 0.0f; // Walls in between, averaged over the rays.
		float current = 0.0f; // Smoothed.
	};

	bool enabled = true;
	uint32_t collision_mask = 1;
	float volume_per_wall_db = -6.0f;
	float filter_per_wall_db = -9.0f;
	int max_walls = 3;
	int ray_count = 3;
	float ray_spread = 0.5f;
	float source_clearance = 0.3f;
	float smoothing = 0.15f;

	HashMap<uint64_t, ListenerState> listener_states;

	float _count_walls(const Vector3 &p_from, const Vector3 &p_to, int &r_queries) const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	virtual void modify(uint64_t p_listener_id, const Vector3 &p_listener_origin, const Vector3 &p_source_position, Adjustment &r_adjustment) override;

	void set_enabled(bool p_enabled);
	bool is_enabled() const;
	void set_collision_mask(uint32_t p_mask);
	uint32_t get_collision_mask() const;
	void set_volume_per_wall_db(float p_db);
	float get_volume_per_wall_db() const;
	void set_filter_per_wall_db(float p_db);
	float get_filter_per_wall_db() const;
	void set_max_walls(int p_walls);
	int get_max_walls() const;
	void set_ray_count(int p_count);
	int get_ray_count() const;
	void set_ray_spread(float p_meters);
	float get_ray_spread() const;
	void set_source_clearance(float p_meters);
	float get_source_clearance() const;
	void set_smoothing(float p_seconds);
	float get_smoothing() const;

	// Smoothed number of walls between the primary listener and the sound, for debugging and effects.
	float get_wall_count() const;

	AudioOcclusion3D();
};
