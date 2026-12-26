/**************************************************************************/
/*  particle_burst.cpp                                                    */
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

#include "particle_burst.h"

#include "core/object/class_db.h"

void ParticleBurst::set_time(double p_time) {
	time = MAX(0.0, p_time);
}

void ParticleBurst::set_count_min(int p_count) {
	count_min = MAX(0, p_count);
	if (count_max < count_min) {
		count_max = count_min;
		notify_property_list_changed();
	}
}

void ParticleBurst::set_count_max(int p_count) {
	count_max = MAX(0, p_count);
	if (count_min > count_max) {
		count_min = count_max;
		notify_property_list_changed();
	}
}

void ParticleBurst::set_cycles(int p_cycles) {
	cycles = MAX(0, p_cycles);
}

void ParticleBurst::set_interval(double p_interval) {
	interval = MAX(0.001, p_interval);
}

void ParticleBurst::set_probability(float p_probability) {
	probability = CLAMP(p_probability, 0.0f, 1.0f);
}

int ParticleBurst::count_firings(double p_from, double p_to) const {
	if (p_to <= p_from) {
		return 0;
	}
	int n = 0;
	// cycles == 0 means "forever", the loop is bounded by the time window.
	const int limit = cycles == 0 ? 100000 : cycles;
	for (int k = 0; k < limit; k++) {
		const double t = time + k * interval;
		if (t >= p_to) {
			break;
		}
		if (t >= p_from) {
			n++;
		}
	}
	return n;
}

int ParticleBurst::max_firings_in_window(double p_window) const {
	if (cycles == 1) {
		return 1;
	}
	const int in_window = (int)Math::ceil(p_window / interval) + 1;
	return cycles == 0 ? in_window : MIN(cycles, in_window);
}

void ParticleBurst::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_time", "time"), &ParticleBurst::set_time);
	ClassDB::bind_method(D_METHOD("get_time"), &ParticleBurst::get_time);
	ClassDB::bind_method(D_METHOD("set_count_min", "count"), &ParticleBurst::set_count_min);
	ClassDB::bind_method(D_METHOD("get_count_min"), &ParticleBurst::get_count_min);
	ClassDB::bind_method(D_METHOD("set_count_max", "count"), &ParticleBurst::set_count_max);
	ClassDB::bind_method(D_METHOD("get_count_max"), &ParticleBurst::get_count_max);
	ClassDB::bind_method(D_METHOD("set_cycles", "cycles"), &ParticleBurst::set_cycles);
	ClassDB::bind_method(D_METHOD("get_cycles"), &ParticleBurst::get_cycles);
	ClassDB::bind_method(D_METHOD("set_interval", "interval"), &ParticleBurst::set_interval);
	ClassDB::bind_method(D_METHOD("get_interval"), &ParticleBurst::get_interval);
	ClassDB::bind_method(D_METHOD("set_probability", "probability"), &ParticleBurst::set_probability);
	ClassDB::bind_method(D_METHOD("get_probability"), &ParticleBurst::get_probability);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_RANGE, "0,60,0.001,or_greater,suffix:s"), "set_time", "get_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_min", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), "set_count_min", "get_count_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_max", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), "set_count_max", "get_count_max");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cycles", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_cycles", "get_cycles");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "interval", PROPERTY_HINT_RANGE, "0.001,60,0.001,or_greater,suffix:s"), "set_interval", "get_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "probability", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_probability", "get_probability");
}
