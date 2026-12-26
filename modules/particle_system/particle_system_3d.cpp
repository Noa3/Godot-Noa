/**************************************************************************/
/*  particle_system_3d.cpp                                                */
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

#include "particle_system_3d.h"

#include "core/config/engine.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/main/scene_tree.h"
#include "scene/scene_string_names.h"
#include "servers/rendering/rendering_server.h"

bool ParticleSystem3D::_can_emit_by_hand() const {
	// The Compatibility renderer cannot emit particles by hand.
	return !RenderingServer::get_singleton()->is_low_end();
}

bool ParticleSystem3D::_wants_manual() const {
	return _can_emit_by_hand() && (script_emit || rate_over_distance > 0.0 || bursts.size() > 0 || rate_curve.is_valid());
}

double ParticleSystem3D::_cycle_length() const {
	return delay_before_loop + duration + delay_after_loop;
}

double ParticleSystem3D::_curve_average() const {
	if (rate_curve.is_null()) {
		return 1.0;
	}
	double sum = 0.0;
	const int n = 32;
	for (int i = 0; i < n; i++) {
		sum += MAX(rate_curve->sample((i + 0.5f) / n), 0.0f);
	}
	return sum / n;
}

double ParticleSystem3D::_curve_max() const {
	if (rate_curve.is_null()) {
		return 1.0;
	}
	double best = 0.0;
	const int n = 32;
	for (int i = 0; i <= n; i++) {
		best = MAX(best, (double)rate_curve->sample(float(i) / n));
	}
	return best;
}

// The rate over time is a rate per second, multiplied by the curve (over the normalized time of the loop).
double ParticleSystem3D::_rate_integral(double p_from, double p_to) const {
	if (rate_curve.is_null()) {
		return rate_over_time * (p_to - p_from);
	}
	const int steps = CLAMP((int)Math::ceil((p_to - p_from) / (duration / 32.0)), 1, 16);
	const double dt = (p_to - p_from) / steps;
	double sum = 0.0;
	for (int i = 0; i < steps; i++) {
		const double t = p_from + (i + 0.5) * dt;
		sum += MAX(rate_curve->sample(CLAMP(t / duration, 0.0, 1.0)), 0.0f) * dt;
	}
	return rate_over_time * sum;
}

// The engine emits by itself without a manual path. A delay of a loop switches that emission off and on again.
void ParticleSystem3D::_set_engine_emission(bool p_on) {
	if (manual || single_burst || engine_emitting == p_on) {
		return;
	}
	if (p_on && _effective_rate() <= 0.0) {
		return;
	}
	engine_emitting = p_on;
	set_emitting(p_on);
}

// Without emit_particle() (Compatibility renderer), the bursts of a loop are spread over the loop as extra rate.
double ParticleSystem3D::_effective_rate() const {
	double rate = rate_over_time * _curve_average();
	for (int i = 0; i < bursts.size(); i++) {
		const Ref<ParticleBurst> b = bursts[i];
		if (b.is_null()) {
			continue;
		}
		const double avg = 0.5 * (b->get_count_min() + b->get_count_max());
		rate += avg * b->get_probability() * b->count_firings(0.0, duration) / MAX(duration, 0.001);
	}
	return rate;
}

int ParticleSystem3D::_capacity_estimate() const {
	if (rate_over_distance > 0.0 || script_emit) {
		return max_particles;
	}
	const double life = get_lifetime();
	// Particles alive at once: the steady rate plus every burst that can still be alive.
	double total = rate_over_time * _curve_max() * life;
	// A loop shorter than the lifetime lets the bursts of several loops overlap.
	const double loops_in_life = looping ? MAX(1.0, Math::ceil(life / MAX(_cycle_length(), 0.001)) + 1.0) : 1.0;
	for (int i = 0; i < bursts.size(); i++) {
		const Ref<ParticleBurst> b = bursts[i];
		if (b.is_null()) {
			continue;
		}
		total += double(b->get_count_max()) * b->max_firings_in_window(life) * loops_in_life;
	}
	return CLAMP((int)Math::ceil(total) + 1, 1, max_particles);
}

void ParticleSystem3D::_queue_setup() {
	if (setup_queued || !is_inside_tree()) {
		return;
	}
	setup_queued = true;
	callable_mp(this, &ParticleSystem3D::_setup_deferred).call_deferred();
}

void ParticleSystem3D::_setup_deferred() {
	setup_queued = false;
	const bool was_playing = playing;
	_setup();
	if (was_playing && Engine::get_singleton()->is_editor_hint()) {
		// Show the new settings in the editor preview from the start.
		stop(STOP_EMITTING_AND_CLEAR);
		play();
	}
}

void ParticleSystem3D::_setup() {
	manual = _wants_manual();
	setup_lifetime = get_lifetime();
	single_burst = false;
	if (!_can_emit_by_hand() && !looping && rate_over_time <= 0.0 && rate_over_distance <= 0.0 && bursts.size() == 1) {
		const Ref<ParticleBurst> b = bursts[0];
		if (b.is_valid() && b->get_cycles() == 1 && b->get_probability() >= 1.0f) {
			single_burst = true;
			single_burst_time = b->get_time();
		}
	}
	set_amount_ratio(1.0);
	int count;
	if (single_burst) {
		const Ref<ParticleBurst> b = bursts[0];
		set_one_shot(true);
		set_explosiveness_ratio(1.0);
		count = CLAMP(MAX(b->get_count_min(), b->get_count_max()), 1, max_particles);
	} else {
		set_one_shot(false);
		set_explosiveness_ratio(0.0);
		if (manual) {
			count = _capacity_estimate();
		} else {
			count = CLAMP((int)Math::ceil(_effective_rate() * get_lifetime()), 1, max_particles);
		}
	}
	set_amount(count);
	set_pre_process_time((!manual && !single_burst && looping && prewarm) ? get_lifetime() : 0.0);
	update_configuration_warnings();
}

void ParticleSystem3D::_begin_emission() {
	if (manual) {
		// Clear what is left from an earlier run, then stop the engine's own emission, so that emit_particle() does not do it.
		restart(true);
		set_emitting(false);
		engine_emitting = false;
	} else if (single_burst || _effective_rate() > 0.0) {
		restart(true);
		engine_emitting = true;
	} else {
		set_emitting(false);
		engine_emitting = false;
	}
	has_last_position = false;
	if (delay_before_loop > 0.0) {
		_set_engine_emission(false);
	}
}

void ParticleSystem3D::_emit_count(int p_count) {
	p_count = MIN(p_count, max_particles);
	for (int i = 0; i < p_count; i++) {
		// No flags: the process material makes position, velocity, color and size.
		emit_particle(Transform3D(), Vector3(), Color(), Color(), 0);
	}
}

void ParticleSystem3D::_advance_interval(double p_from, double p_to) {
	if (!manual || p_to <= p_from) {
		return;
	}
	rate_accum += _rate_integral(p_from, p_to);
	const int n = (int)Math::floor(rate_accum);
	if (n > 0) {
		rate_accum -= n;
		_emit_count(n);
	}
	for (int i = 0; i < bursts.size(); i++) {
		const Ref<ParticleBurst> b = bursts[i];
		if (b.is_null()) {
			continue;
		}
		const int firings = b->count_firings(p_from, p_to);
		for (int f = 0; f < firings; f++) {
			if (b->get_probability() >= 1.0f || Math::randf() < b->get_probability()) {
				_emit_count(Math::random(b->get_count_min(), b->get_count_max()));
			}
		}
	}
}

void ParticleSystem3D::_finish_emission() {
	playing = false;
	if (!manual) {
		set_emitting(false);
	}
	engine_emitting = false;
	finish_left = get_lifetime();
}

void ParticleSystem3D::_advance(double p_delta) {
	if (delay_left > 0.0) {
		delay_left -= p_delta;
		if (delay_left > 0.0) {
			return;
		}
		p_delta = -delay_left;
		delay_left = 0.0;
		_begin_emission();
	}

	// One loop = delay before, the timeline, delay after. Several short loops can pass in one frame.
	double left = p_delta;
	for (int guard = 0; left > 0.0 && guard < 600; guard++) {
		if (phase == PHASE_BEFORE) {
			const double need = delay_before_loop - phase_time;
			if (left < need) {
				phase_time += left;
				left = 0.0;
			} else {
				left -= MAX(need, 0.0);
				phase = PHASE_ACTIVE;
				phase_time = 0.0;
				system_time = 0.0;
				_set_engine_emission(true);
			}
		} else if (phase == PHASE_ACTIVE) {
			const double step = MIN(left, duration - system_time);
			_advance_interval(system_time, system_time + step);
			system_time += step;
			left -= step;
			if (system_time >= duration - 1e-9) {
				loops_done++;
				if (!looping || (loop_count > 0 && loops_done >= loop_count)) {
					system_time = duration;
					_finish_emission();
					return;
				}
				phase = PHASE_AFTER;
				phase_time = 0.0;
				if (delay_after_loop > 0.0) {
					_set_engine_emission(false);
				}
			}
		} else {
			const double need = delay_after_loop - phase_time;
			if (left < need) {
				phase_time += left;
				left = 0.0;
			} else {
				left -= MAX(need, 0.0);
				phase = PHASE_BEFORE;
				phase_time = 0.0;
				system_time = 0.0;
				if (delay_before_loop > 0.0) {
					_set_engine_emission(false);
				}
			}
		}
	}

	if (manual && rate_over_distance > 0.0) {
		const Vector3 pos = get_global_position();
		if (has_last_position) {
			distance_accum += pos.distance_to(last_position) * rate_over_distance;
			const int n = (int)Math::floor(distance_accum);
			if (n > 0) {
				distance_accum -= n;
				_emit_count(n);
			}
		}
		last_position = pos;
		has_last_position = true;
	}
}

void ParticleSystem3D::play() {
	if (playing && paused) {
		paused = false;
		set_speed_scale(saved_speed_scale);
		return;
	}
	if (playing) {
		return;
	}
	_setup();
	playing = true;
	paused = false;
	system_time = 0.0;
	phase = PHASE_BEFORE;
	phase_time = 0.0;
	loops_done = 0;
	rate_accum = 0.0;
	distance_accum = 0.0;
	finish_left = -1.0;
	delay_left = start_delay + (single_burst ? single_burst_time : 0.0);
	if (delay_left <= 0.0) {
		_begin_emission();
	} else {
		set_emitting(false);
		engine_emitting = false;
	}
	set_process(true);
}

void ParticleSystem3D::stop(StopBehavior p_behavior) {
	if (paused) {
		paused = false;
		set_speed_scale(saved_speed_scale);
	}
	if (playing) {
		playing = false;
		if (!manual) {
			set_emitting(false);
		}
		engine_emitting = false;
		finish_left = get_lifetime();
	}
	if (p_behavior == STOP_EMITTING_AND_CLEAR) {
		clear();
	}
}

void ParticleSystem3D::pause() {
	if (!playing || paused) {
		return;
	}
	paused = true;
	saved_speed_scale = get_speed_scale();
	set_speed_scale(0.0);
}

void ParticleSystem3D::clear() {
	restart(true);
	if (manual || !playing) {
		set_emitting(false);
	}
	finish_left = -1.0;
}

void ParticleSystem3D::emit(int p_count) {
	if (p_count <= 0) {
		return;
	}
	if (!_can_emit_by_hand()) {
		WARN_PRINT_ONCE("ParticleSystem3D.emit() needs the Forward+ or Mobile renderer. The Compatibility renderer cannot emit particles by hand.");
		return;
	}
	if (!manual) {
		// From now on this node emits every particle by itself, as the engine's own emission cannot run next to emit_particle().
		script_emit = true;
		_setup();
		if (playing) {
			set_emitting(false);
			engine_emitting = false;
		}
	}
	_emit_count(p_count);
}

void ParticleSystem3D::set_duration(double p_duration) {
	duration = MAX(0.05, p_duration);
	_queue_setup();
}

void ParticleSystem3D::set_looping(bool p_looping) {
	looping = p_looping;
	_queue_setup();
}

void ParticleSystem3D::set_prewarm(bool p_prewarm) {
	prewarm = p_prewarm;
	_queue_setup();
}

void ParticleSystem3D::set_start_delay(double p_delay) {
	start_delay = MAX(0.0, p_delay);
}

void ParticleSystem3D::set_loop_count(int p_count) {
	loop_count = MAX(0, p_count);
}

void ParticleSystem3D::set_delay_before_loop(double p_delay) {
	delay_before_loop = MAX(0.0, p_delay);
	_queue_setup();
}

void ParticleSystem3D::set_delay_after_loop(double p_delay) {
	delay_after_loop = MAX(0.0, p_delay);
	_queue_setup();
}

void ParticleSystem3D::_on_rate_curve_changed() {
	_queue_setup();
}

void ParticleSystem3D::set_rate_curve(const Ref<Curve> &p_curve) {
	const Callable changed = callable_mp(this, &ParticleSystem3D::_on_rate_curve_changed);
	if (rate_curve.is_valid() && rate_curve->is_connected(CoreStringName(changed), changed)) {
		rate_curve->disconnect(CoreStringName(changed), changed);
	}
	rate_curve = p_curve;
	if (rate_curve.is_valid()) {
		rate_curve->connect(CoreStringName(changed), changed);
	}
	_queue_setup();
}

void ParticleSystem3D::set_play_on_awake(bool p_play) {
	play_on_awake = p_play;
}

void ParticleSystem3D::set_edit_preview(bool p_preview) {
	edit_preview = p_preview;
	if (is_inside_tree() && Engine::get_singleton()->is_editor_hint()) {
		if (p_preview) {
			play();
		} else {
			stop(STOP_EMITTING_AND_CLEAR);
		}
	}
}

void ParticleSystem3D::set_rate_over_time(double p_rate) {
	rate_over_time = MAX(0.0, p_rate);
	_queue_setup();
}

void ParticleSystem3D::set_rate_over_distance(double p_rate) {
	rate_over_distance = MAX(0.0, p_rate);
	_queue_setup();
}

void ParticleSystem3D::set_max_particles(int p_max) {
	max_particles = MAX(1, p_max);
	_queue_setup();
}

void ParticleSystem3D::set_bursts(const TypedArray<ParticleBurst> &p_bursts) {
	bursts = p_bursts;
	_queue_setup();
}

PackedStringArray ParticleSystem3D::get_configuration_warnings() const {
	PackedStringArray warnings = GPUParticles3D::get_configuration_warnings();
	if (rate_over_time <= 0.0 && bursts.is_empty() && rate_over_distance <= 0.0 && !script_emit) {
		warnings.push_back(RTR("Nothing is emitted: set a rate over time, a burst or a rate over distance."));
	}
	if (!_can_emit_by_hand() && (bursts.size() > 0 || rate_over_distance > 0.0)) {
		warnings.push_back(RTR("The Compatibility renderer cannot emit particles by hand. Bursts are spread evenly over the duration, a single burst is played once, and the rate over distance is ignored."));
	}
	if (!_can_emit_by_hand() && rate_curve.is_valid()) {
		warnings.push_back(RTR("The Compatibility renderer cannot emit particles by hand. The rate curve is replaced by its average."));
	}
	return warnings;
}

void ParticleSystem3D::_validate_property(PropertyInfo &p_property) const {
	// These belong to the timeline of this node now.
	if (p_property.name == "emitting" || p_property.name == "amount" || p_property.name == "amount_ratio" || p_property.name == "one_shot" || p_property.name == "explosiveness" || p_property.name == "preprocess") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void ParticleSystem3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_setup();
			set_process(true);
			if (Engine::get_singleton()->is_editor_hint()) {
				if (edit_preview) {
					play();
				}
			} else if (play_on_awake) {
				play();
			} else {
				set_emitting(false);
			}
		} break;

		case NOTIFICATION_PROCESS: {
			// Follow a change of the lifetime in the inspector.
			if (get_lifetime() != setup_lifetime && !setup_queued) {
				_queue_setup();
			}
			const double dt = get_process_delta_time();
			if (playing && !paused) {
				_advance(dt * get_speed_scale());
			} else if (!playing && finish_left > 0.0) {
				finish_left -= dt * MAX(get_speed_scale(), 0.0);
				if (finish_left <= 0.0) {
					finish_left = -1.0;
					emit_signal(SceneStringName(finished));
				}
			}
		} break;
	}
}

void ParticleSystem3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_duration", "duration"), &ParticleSystem3D::set_duration);
	ClassDB::bind_method(D_METHOD("get_duration"), &ParticleSystem3D::get_duration);
	ClassDB::bind_method(D_METHOD("set_looping", "looping"), &ParticleSystem3D::set_looping);
	ClassDB::bind_method(D_METHOD("is_looping"), &ParticleSystem3D::is_looping);
	ClassDB::bind_method(D_METHOD("set_prewarm", "prewarm"), &ParticleSystem3D::set_prewarm);
	ClassDB::bind_method(D_METHOD("is_prewarm"), &ParticleSystem3D::is_prewarm);
	ClassDB::bind_method(D_METHOD("set_start_delay", "delay"), &ParticleSystem3D::set_start_delay);
	ClassDB::bind_method(D_METHOD("get_start_delay"), &ParticleSystem3D::get_start_delay);
	ClassDB::bind_method(D_METHOD("set_loop_count", "count"), &ParticleSystem3D::set_loop_count);
	ClassDB::bind_method(D_METHOD("get_loop_count"), &ParticleSystem3D::get_loop_count);
	ClassDB::bind_method(D_METHOD("set_delay_before_loop", "delay"), &ParticleSystem3D::set_delay_before_loop);
	ClassDB::bind_method(D_METHOD("get_delay_before_loop"), &ParticleSystem3D::get_delay_before_loop);
	ClassDB::bind_method(D_METHOD("set_delay_after_loop", "delay"), &ParticleSystem3D::set_delay_after_loop);
	ClassDB::bind_method(D_METHOD("get_delay_after_loop"), &ParticleSystem3D::get_delay_after_loop);
	ClassDB::bind_method(D_METHOD("set_rate_curve", "curve"), &ParticleSystem3D::set_rate_curve);
	ClassDB::bind_method(D_METHOD("get_rate_curve"), &ParticleSystem3D::get_rate_curve);
	ClassDB::bind_method(D_METHOD("set_play_on_awake", "play"), &ParticleSystem3D::set_play_on_awake);
	ClassDB::bind_method(D_METHOD("get_play_on_awake"), &ParticleSystem3D::get_play_on_awake);
	ClassDB::bind_method(D_METHOD("set_edit_preview", "preview"), &ParticleSystem3D::set_edit_preview);
	ClassDB::bind_method(D_METHOD("get_edit_preview"), &ParticleSystem3D::get_edit_preview);
	ClassDB::bind_method(D_METHOD("set_rate_over_time", "rate"), &ParticleSystem3D::set_rate_over_time);
	ClassDB::bind_method(D_METHOD("get_rate_over_time"), &ParticleSystem3D::get_rate_over_time);
	ClassDB::bind_method(D_METHOD("set_rate_over_distance", "rate"), &ParticleSystem3D::set_rate_over_distance);
	ClassDB::bind_method(D_METHOD("get_rate_over_distance"), &ParticleSystem3D::get_rate_over_distance);
	ClassDB::bind_method(D_METHOD("set_max_particles", "max"), &ParticleSystem3D::set_max_particles);
	ClassDB::bind_method(D_METHOD("get_max_particles"), &ParticleSystem3D::get_max_particles);
	ClassDB::bind_method(D_METHOD("set_bursts", "bursts"), &ParticleSystem3D::set_bursts);
	ClassDB::bind_method(D_METHOD("get_bursts"), &ParticleSystem3D::get_bursts);

	ClassDB::bind_method(D_METHOD("play"), &ParticleSystem3D::play);
	ClassDB::bind_method(D_METHOD("stop", "behavior"), &ParticleSystem3D::stop, DEFVAL(STOP_EMITTING));
	ClassDB::bind_method(D_METHOD("pause"), &ParticleSystem3D::pause);
	ClassDB::bind_method(D_METHOD("clear"), &ParticleSystem3D::clear);
	ClassDB::bind_method(D_METHOD("emit", "count"), &ParticleSystem3D::emit);
	ClassDB::bind_method(D_METHOD("is_playing"), &ParticleSystem3D::is_playing);
	ClassDB::bind_method(D_METHOD("is_paused"), &ParticleSystem3D::is_paused);
	ClassDB::bind_method(D_METHOD("is_stopped"), &ParticleSystem3D::is_stopped);
	ClassDB::bind_method(D_METHOD("get_system_time"), &ParticleSystem3D::get_system_time);

	ADD_GROUP("Main", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duration", PROPERTY_HINT_RANGE, "0.05,600,0.01,or_greater,suffix:s"), "set_duration", "get_duration");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "looping"), "set_looping", "is_looping");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_count", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_loop_count", "get_loop_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "delay_before_loop", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_delay_before_loop", "get_delay_before_loop");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "delay_after_loop", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_delay_after_loop", "get_delay_after_loop");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "prewarm"), "set_prewarm", "is_prewarm");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start_delay", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_start_delay", "get_start_delay");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_particles", PROPERTY_HINT_RANGE, "1,1000000,1,or_greater"), "set_max_particles", "get_max_particles");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "play_on_awake"), "set_play_on_awake", "get_play_on_awake");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edit_preview"), "set_edit_preview", "get_edit_preview");
	ADD_GROUP("Emission", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rate_over_time", PROPERTY_HINT_RANGE, "0,10000,0.01,or_greater,suffix:/s"), "set_rate_over_time", "get_rate_over_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "rate_curve", PROPERTY_HINT_RESOURCE_TYPE, "Curve"), "set_rate_curve", "get_rate_curve");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rate_over_distance", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater,suffix:/m"), "set_rate_over_distance", "get_rate_over_distance");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "bursts", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:ParticleBurst", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE)), "set_bursts", "get_bursts");

	BIND_ENUM_CONSTANT(STOP_EMITTING);
	BIND_ENUM_CONSTANT(STOP_EMITTING_AND_CLEAR);
}

ParticleSystem3D::ParticleSystem3D() {
	// The timeline of this node decides when to emit, not the engine's "emitting" switch.
	set_emitting(false);
}
