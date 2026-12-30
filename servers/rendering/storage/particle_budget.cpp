/**************************************************************************/
/*  particle_budget.cpp                                                   */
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

#include "particle_budget.h"

#include "core/config/project_settings.h"

ParticleBudget::Settings &ParticleBudget::get_settings() {
	static Settings settings;
	return settings;
}

void ParticleBudget::load_project_settings() {
	Settings &s = get_settings();
	s.distance_enabled = GLOBAL_GET("rendering/particles/distance_reduction/enabled");
	s.start_distance = GLOBAL_GET("rendering/particles/distance_reduction/start_distance");
	s.end_distance = GLOBAL_GET("rendering/particles/distance_reduction/end_distance");
	s.min_ratio = GLOBAL_GET("rendering/particles/distance_reduction/min_ratio");
	s.max_particles = int64_t(GLOBAL_GET("rendering/particles/budget/max_particles"));
	s.living_only = GLOBAL_GET("rendering/particles/draw_living_only/enabled");
	s.living_only_min_amount = GLOBAL_GET("rendering/particles/draw_living_only/min_amount");
}
