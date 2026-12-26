/**************************************************************************/
/*  particle_system_3d.h                                                  */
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

#include "particle_burst.h"

#include "core/variant/typed_array.h"
#include "scene/3d/gpu_particles_3d.h"
#include "scene/resources/curve.h"

// Godot-Noa: a GPUParticles3D that follows the timeline of Unity's Particle System: duration, looping, start delay,
// prewarm, rate over time, rate over distance, bursts, and Play/Stop/Pause/Emit/Clear.
//
// Without bursts and without rate over distance, the engine emits the particles itself (cheapest). With them, the
// node emits every particle with emit_particle() at the right time (GPUParticles3D stops its own emission then).
class ParticleSystem3D : public GPUParticles3D {
	GDCLASS(ParticleSystem3D, GPUParticles3D);

public:
	enum StopBehavior {
		STOP_EMITTING,
		STOP_EMITTING_AND_CLEAR,
	};

private:
	enum Phase {
		PHASE_BEFORE, // Delay before a loop.
		PHASE_ACTIVE, // The timeline of one loop runs.
		PHASE_AFTER, // Delay after a loop.
	};

	double duration = 5.0;
	bool looping = true;
	bool prewarm = false;
	double start_delay = 0.0;
	int loop_count = 0;
	double delay_before_loop = 0.0;
	double delay_after_loop = 0.0;
	Ref<Curve> rate_curve;
	bool play_on_awake = true;
	bool edit_preview = true;
	double rate_over_time = 10.0;
	double rate_over_distance = 0.0;
	int max_particles = 1000;
	TypedArray<ParticleBurst> bursts;

	bool playing = false;
	bool paused = false;
	bool manual = false; // Every particle is emitted with emit_particle().
	bool script_emit = false; // emit() was called: from now on the node emits by itself.
	bool single_burst = false; // Compatibility renderer: one burst as one_shot with explosiveness 1.
	double single_burst_time = 0.0;
	double saved_speed_scale = 1.0;
	double setup_lifetime = -1.0;
	bool setup_queued = false;
	bool engine_emitting = false;
	double system_time = 0.0;
	Phase phase = PHASE_BEFORE;
	double phase_time = 0.0;
	int loops_done = 0;
	double delay_left = 0.0;
	double rate_accum = 0.0;
	double distance_accum = 0.0;
	double finish_left = -1.0;
	Vector3 last_position;
	bool has_last_position = false;

	bool _wants_manual() const;
	bool _can_emit_by_hand() const;
	double _effective_rate() const;
	double _cycle_length() const;
	double _curve_average() const;
	double _curve_max() const;
	double _rate_integral(double p_from, double p_to) const;
	void _set_engine_emission(bool p_on);
	void _on_rate_curve_changed();
	int _capacity_estimate() const;
	void _queue_setup();
	void _setup_deferred();
	void _setup();
	void _begin_emission();
	void _emit_count(int p_count);
	void _advance_interval(double p_from, double p_to);
	void _advance(double p_delta);
	void _finish_emission();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_duration(double p_duration);
	double get_duration() const { return duration; }
	void set_looping(bool p_looping);
	bool is_looping() const { return looping; }
	void set_prewarm(bool p_prewarm);
	bool is_prewarm() const { return prewarm; }
	void set_start_delay(double p_delay);
	double get_start_delay() const { return start_delay; }
	void set_loop_count(int p_count);
	int get_loop_count() const { return loop_count; }
	void set_delay_before_loop(double p_delay);
	double get_delay_before_loop() const { return delay_before_loop; }
	void set_delay_after_loop(double p_delay);
	double get_delay_after_loop() const { return delay_after_loop; }
	void set_rate_curve(const Ref<Curve> &p_curve);
	Ref<Curve> get_rate_curve() const { return rate_curve; }
	void set_play_on_awake(bool p_play);
	bool get_play_on_awake() const { return play_on_awake; }
	void set_edit_preview(bool p_preview);
	bool get_edit_preview() const { return edit_preview; }
	void set_rate_over_time(double p_rate);
	double get_rate_over_time() const { return rate_over_time; }
	void set_rate_over_distance(double p_rate);
	double get_rate_over_distance() const { return rate_over_distance; }
	void set_max_particles(int p_max);
	int get_max_particles() const { return max_particles; }
	void set_bursts(const TypedArray<ParticleBurst> &p_bursts);
	TypedArray<ParticleBurst> get_bursts() const { return bursts; }

	void play();
	void stop(StopBehavior p_behavior = STOP_EMITTING);
	void pause();
	void clear();
	void emit(int p_count);
	bool is_playing() const { return playing && !paused; }
	bool is_paused() const { return playing && paused; }
	bool is_stopped() const { return !playing; }
	double get_system_time() const { return system_time; }

	PackedStringArray get_configuration_warnings() const override;

	ParticleSystem3D();
};

VARIANT_ENUM_CAST(ParticleSystem3D::StopBehavior);
