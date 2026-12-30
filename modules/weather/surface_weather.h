/**************************************************************************/
/*  surface_weather.h                                                     */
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
#include "core/templates/hash_set.h"
#include "scene/main/node.h"
#include "scene/resources/material.h"
#include "scene/resources/shader.h"

// Godot-Noa: wet surfaces, puddles with rain ripples and snow cover for all meshes below a node.
// It works with a material overlay (a second, blended pass), so the materials of the meshes stay untouched.
class SurfaceWeather : public Node {
	GDCLASS(SurfaceWeather, Node);

	bool enabled = true;
	NodePath target = NodePath("..");
	StringName exempt_group = "weather_exempt";

	float wetness = 0.0f;
	float snow = 0.0f;
	float puddles = 0.5f;
	float ripples = 1.0f;
	float wet_darkening = 0.7f;
	Color snow_color = Color(0.93f, 0.95f, 1.0f);
	float snow_roughness = 0.75f;
	float noise_scale = 0.35f;
	float rain = 0.0f;
	float snowfall = 0.0f;
	float temperature = 0.0f;
	bool snowfall_sent = false;
	bool temperature_sent = false;
	bool use_surface_state = true;
	ObjectID state_map_id; // The SurfaceStateMap this weather reads, if the scene has one.
	bool rain_sent = false;

	Ref<Resource> clouds; // A CloudLayer (atmosphere module) that follows the weather, set by name so the modules do not depend on each other.

	Ref<ShaderMaterial> material;
	static Ref<Shader> shader;
	static Ref<Shader> shader_state;

	HashSet<ObjectID> tracked;
	// Meshes that have an overlay of their own (for example a SurfaceLayerMaterial). The developer's materials may be shared
	// with meshes outside of the target, so they are never changed: the weather works on a private copy of the whole chain,
	// with the weather as its last pass. One copy serves every mesh that uses the same original overlay.
	struct ChainCopy {
		Ref<Material> original;
		Ref<Material> copy;
		int refs = 0;
	};
	HashMap<ObjectID, ChainCopy> chain_copies; // Key: instance id of the original overlay.
	HashMap<ObjectID, ObjectID> chained; // Mesh -> instance id of the original overlay it replaced.
	bool overlay_active = false;

	bool transitioning = false;
	float transition_time = 0.0f;
	float transition_duration = 0.0f;
	float from_wetness = 0.0f;
	float from_snow = 0.0f;
	float to_wetness = 0.0f;
	float to_snow = 0.0f;

	static String _build_state_shader_code();
	Ref<Shader> _get_shader();
	void _update_state_map();
	void _sync_rain();
	void _ensure_material();
	void _push_parameters();
	void _push_material_parameters();
	bool _is_target_node(Node *p_node) const;
	void _track(Node *p_node);
	void _track_subtree(Node *p_node);
	void _untrack_all();
	void _set_overlay(Node *p_node, bool p_on);
	Ref<Material> _build_chain_copy(const Ref<Material> &p_original);
	void _original_changed(ObjectID p_original_id);
	void _update_active();
	void _node_added(Node *p_node);
	void _node_removed(Node *p_node);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static void cleanup_shader();

	void set_enabled(bool p_enabled);
	bool is_enabled() const;
	void set_target(const NodePath &p_target);
	NodePath get_target() const;
	void set_exempt_group(const StringName &p_group);
	StringName get_exempt_group() const;

	void set_wetness(float p_wetness);
	float get_wetness() const;
	void set_snow(float p_snow);
	float get_snow() const;
	void set_puddles(float p_puddles);
	float get_puddles() const;
	void set_ripples(float p_ripples);
	float get_ripples() const;
	void set_wet_darkening(float p_darkening);
	float get_wet_darkening() const;
	void set_snow_color(const Color &p_color);
	Color get_snow_color() const;
	void set_snow_roughness(float p_roughness);
	float get_snow_roughness() const;
	void set_clouds(const Ref<Resource> &p_clouds);
	Ref<Resource> get_clouds() const;
	void set_noise_scale(float p_scale);
	float get_noise_scale() const;

	void set_use_surface_state(bool p_use);
	bool is_using_surface_state() const;
	void set_rain(float p_rain);
	float get_rain() const;
	void set_snowfall(float p_snowfall);
	float get_snowfall() const;
	void set_temperature(float p_temperature);
	float get_temperature() const;

	void transition_to(float p_wetness, float p_snow, float p_duration);
	void refresh();

	SurfaceWeather();
};
