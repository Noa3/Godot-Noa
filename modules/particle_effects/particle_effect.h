/**************************************************************************/
/*  particle_effect.h                                                     */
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
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"

// One particle emitter of an effect: how the particles are made (process material, usually a particle shader) and
// how they are drawn (mesh with material), plus the amount, lifetime and so on. An effect bundles several of these.
class ParticleEffectEmitter : public Resource {
	GDCLASS(ParticleEffectEmitter, Resource);

public:
	enum DrawOrder {
		DRAW_ORDER_INDEX,
		DRAW_ORDER_LIFETIME,
		DRAW_ORDER_REVERSE_LIFETIME,
		DRAW_ORDER_VIEW_DEPTH,
	};

private:
	String emitter_name = "Emitter";
	Ref<Material> process_material;
	Ref<Mesh> draw_mesh;
	int amount = 32;
	double lifetime = 1.0;
	bool one_shot = false;
	double explosiveness = 0.0;
	double pre_process_time = 0.0;
	bool local_coords = false;
	DrawOrder draw_order = DRAW_ORDER_INDEX;
	Vector3 position;
	AABB visibility_aabb = AABB(Vector3(-4, -4, -4), Vector3(8, 8, 8));

protected:
	static void _bind_methods();

public:
	void set_emitter_name(const String &p_name);
	String get_emitter_name() const { return emitter_name; }
	void set_process_material(const Ref<Material> &p_material);
	Ref<Material> get_process_material() const { return process_material; }
	void set_draw_mesh(const Ref<Mesh> &p_mesh);
	Ref<Mesh> get_draw_mesh() const { return draw_mesh; }
	void set_amount(int p_amount);
	int get_amount() const { return amount; }
	void set_lifetime(double p_lifetime);
	double get_lifetime() const { return lifetime; }
	void set_one_shot(bool p_one_shot);
	bool get_one_shot() const { return one_shot; }
	void set_explosiveness(double p_ratio);
	double get_explosiveness() const { return explosiveness; }
	void set_pre_process_time(double p_time);
	double get_pre_process_time() const { return pre_process_time; }
	void set_local_coords(bool p_enable);
	bool get_local_coords() const { return local_coords; }
	void set_draw_order(DrawOrder p_order);
	DrawOrder get_draw_order() const { return draw_order; }
	void set_position(const Vector3 &p_position);
	Vector3 get_position() const { return position; }
	void set_visibility_aabb(const AABB &p_aabb);
	AABB get_visibility_aabb() const { return visibility_aabb; }
};

VARIANT_ENUM_CAST(ParticleEffectEmitter::DrawOrder)

// A particle effect as one asset: several emitters (for example flames, smoke and sparks of a campfire) that play
// together. Played by a ParticleEffect3D node.
class ParticleEffect : public Resource {
	GDCLASS(ParticleEffect, Resource);

public:
	enum Template {
		TEMPLATE_NONE,
		TEMPLATE_FIRE,
		TEMPLATE_SMOKE,
		TEMPLATE_SPARKS,
		TEMPLATE_CAMPFIRE,
		TEMPLATE_MAX,
	};

private:
	TypedArray<ParticleEffectEmitter> emitters;

	void _emitter_changed();
	void _connect_emitters();
	void _disconnect_emitters();

protected:
	static void _bind_methods();

public:
	void set_emitters(const TypedArray<ParticleEffectEmitter> &p_emitters);
	TypedArray<ParticleEffectEmitter> get_emitters() const { return emitters; }

	// Replaces the emitters with a ready-made effect. The shaders are visual shaders that can be edited.
	void apply_template(Template p_template);
	// Only for the inspector: a drop-down that applies a template when it is set. Always reads as "none".
	void set_load_template(int p_template) { apply_template((Template)p_template); }
	int get_load_template() const { return TEMPLATE_NONE; }
	static Ref<ParticleEffect> create_from_template(Template p_template);

	~ParticleEffect();
};

VARIANT_ENUM_CAST(ParticleEffect::Template)
