/**************************************************************************/
/*  particle_burst.h                                                      */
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

// Godot-Noa: one burst of Unity's emission module (time, count, cycles, interval, probability).
class ParticleBurst : public Resource {
	GDCLASS(ParticleBurst, Resource);

	double time = 0.0;
	int count_min = 30;
	int count_max = 30;
	int cycles = 1;
	double interval = 0.01;
	float probability = 1.0;

protected:
	static void _bind_methods();

public:
	void set_time(double p_time);
	double get_time() const { return time; }
	void set_count_min(int p_count);
	int get_count_min() const { return count_min; }
	void set_count_max(int p_count);
	int get_count_max() const { return count_max; }
	void set_cycles(int p_cycles);
	int get_cycles() const { return cycles; }
	void set_interval(double p_interval);
	double get_interval() const { return interval; }
	void set_probability(float p_probability);
	float get_probability() const { return probability; }

	// Number of times the burst goes off inside [p_from, p_to) of a loop (without the probability).
	int count_firings(double p_from, double p_to) const;
	// Upper bound of how many bursts of this kind can be alive at once within p_window seconds.
	int max_firings_in_window(double p_window) const;
};
