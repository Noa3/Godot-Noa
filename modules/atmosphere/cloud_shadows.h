/**************************************************************************/
/*  cloud_shadows.h                                                       */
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

#include "cloud_layer.h"

#include "scene/3d/decal.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/image_texture.h"

// Shadows of the clouds on the ground. A decal around the camera darkens the world where a cloud sits between a point
// and the sun. The shadow is computed on the CPU from the same cloud layer the sky draws, a few times a second, so it
// follows the wind and the sun and costs one decal in the frame.
class CloudShadows3D : public Node3D {
	GDCLASS(CloudShadows3D, Node3D);

	Ref<CloudLayer> clouds;
	NodePath light_path;
	bool enabled = true;
	float strength = 0.7f;
	float size = 600.0f; // m, the side of the square around the camera that gets shadows.
	float depth = 1500.0f; // m, how far along the sun direction the decal reaches.
	int resolution = 64;
	float update_interval = 0.25f; // s.
	bool follow_camera = true;
	uint32_t cull_mask = 0xFFFFF;

	Decal *decal = nullptr;
	Ref<ImageTexture> texture;
	Image::Format texture_format = Image::FORMAT_RGBA8;

	// State of the last update.
	Vector3 last_center;
	Vector3 last_sun;
	uint32_t last_revision = 0xFFFFFFFF;
	float last_fade = -1.0f;
	float since_update = 0.0f;
	bool dirty = true;

	DirectionalLight3D *_find_light() const;
	Vector3 _center() const;
	void _mark_dirty();
	void _update(bool p_force);
	void _apply_decal();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_clouds(const Ref<CloudLayer> &p_clouds);
	Ref<CloudLayer> get_clouds() const { return clouds; }
	void set_light(const NodePath &p_path);
	NodePath get_light() const { return light_path; }
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_strength(float p_strength);
	float get_strength() const { return strength; }
	void set_size(float p_size);
	float get_size() const { return size; }
	void set_depth(float p_depth);
	float get_depth() const { return depth; }
	void set_resolution(int p_resolution);
	int get_resolution() const { return resolution; }
	void set_update_interval(float p_seconds);
	float get_update_interval() const { return update_interval; }
	void set_follow_camera(bool p_follow);
	bool get_follow_camera() const { return follow_camera; }
	void set_cull_mask(uint32_t p_mask);
	uint32_t get_cull_mask() const { return cull_mask; }

	// How much the shadow darkens a point of the world right now (0 none, up to strength), as the decal does.
	float get_shadow_at(const Vector3 &p_position) const;
	// Recomputes the shadow now instead of at the next interval.
	void update_now();
	Ref<Texture2D> get_shadow_texture() const { return texture; }

	CloudShadows3D();
};
