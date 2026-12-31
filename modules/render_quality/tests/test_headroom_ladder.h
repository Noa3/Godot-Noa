/**************************************************************************/
/*  test_headroom_ladder.h                                                */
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

#include "../render_quality.h"

#include "tests/test_macros.h"

// The steps the headroom option can raise on top of a level (render_quality.cpp, HEADROOM_DEFS): which ones a level has,
// that the developer's choice filters them and that all steps together reach the next level for those effects.

namespace TestHeadroomLadder {

static bool has(const PackedStringArray &p_steps, const String &p_name) {
	return p_steps.has(p_name);
}

TEST_CASE("[Headroom] The ladder of a level lists what the next level adds") {
	const PackedStringArray low = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_LOW);
	CHECK(low.size() > 0);
	CHECK(has(low, "shadow_filter"));
	CHECK(has(low, "screen_space_ao_il"));
	CHECK(has(low, "render_scale"));
	CHECK(has(low, "shadow_maps"));
	// The cheap steps that need no pause come first, the render scale after the effects.
	CHECK(low.find("shadow_filter") < low.find("screen_space_ao_il"));
	CHECK(low.find("screen_space_ao_il") < low.find("render_scale"));
	// Nothing above Ultra, nothing for Custom.
	CHECK(RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_ULTRA).size() == 0);
	CHECK(RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_CUSTOM).size() == 0);
}

TEST_CASE("[Headroom] The developer's choice filters the ladder") {
	const PackedStringArray only_shadows = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_SHADOW_FILTER | RenderQuality::HEADROOM_SHADOW_MAPS);
	CHECK(only_shadows.size() == 2);
	CHECK(has(only_shadows, "shadow_filter"));
	CHECK(has(only_shadows, "shadow_maps"));
	CHECK(RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_LOW, 0).size() == 0);
}

TEST_CASE("[Headroom] No step changes the level's settings, all steps reach the next level for their effects") {
	const RenderQuality::Preset low = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_ALL, 0);
	const RenderQuality::Preset none = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_ALL, 0);
	CHECK(low.directional_shadow_filter == none.directional_shadow_filter);
	CHECK(low.scaling_3d_scale == doctest::Approx(0.67));

	const int steps = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_LOW).size();
	const RenderQuality::Preset full = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_ALL, steps);
	const RenderQuality::Preset medium = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_MEDIUM, 0, 0);
	CHECK(full.directional_shadow_filter == medium.directional_shadow_filter);
	CHECK(full.positional_shadow_filter == medium.positional_shadow_filter);
	CHECK(full.ssao_quality == medium.ssao_quality);
	CHECK(full.allow_ssao == medium.allow_ssao);
	CHECK(full.scaling_3d_scale == doctest::Approx(medium.scaling_3d_scale));
	CHECK(full.directional_shadow_size == medium.directional_shadow_size);
	CHECK(full.mesh_lod_threshold == doctest::Approx(medium.mesh_lod_threshold));
	// What the headroom option does not handle stays as the level has it (the sun's shadow distance cap).
	CHECK(full.directional_shadow_max_distance == doctest::Approx(low.directional_shadow_max_distance));
}

TEST_CASE("[Headroom] One step changes only its own effect") {
	const RenderQuality::Preset base = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_SHADOW_FILTER, 0);
	const RenderQuality::Preset one = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_SHADOW_FILTER, 1);
	CHECK(one.scaling_3d_scale == doctest::Approx(base.scaling_3d_scale));
	CHECK(one.ssao_quality == base.ssao_quality);
	CHECK(one.directional_shadow_size == base.directional_shadow_size);
	CHECK(one.directional_shadow_filter >= base.directional_shadow_filter);
}

TEST_CASE("[Headroom] The battery ladder gives the render scale up first and the effects last") {
	const PackedStringArray steps = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_HIGH, RenderQuality::HEADROOM_ALL, true);
	CHECK(steps.size() > 0);
	// Taking back goes from the end: the render scale steps are the last ones, so they go first.
	CHECK(steps[steps.size() - 1] == "render_scale_100");
	CHECK(has(steps, "shadow_filter"));
	// The steps that spend memory or only exist for the PC are not part of it.
	CHECK(!has(steps, "shadow_maps"));
	CHECK(!has(steps, "render_scale"));
	// Low has no level below it: only the render scale.
	const PackedStringArray low = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_LOW, RenderQuality::HEADROOM_ALL, true);
	for (const String &step : low) {
		CHECK(step.begins_with("render_scale_"));
	}
	CHECK(RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_CUSTOM, RenderQuality::HEADROOM_ALL, true).size() == 0);
}

TEST_CASE("[Headroom] The battery mode starts at the full level and gives steps back down to the level below") {
	const int total = RenderQuality::get_headroom_ladder(RenderQuality::LEVEL_HIGH, RenderQuality::HEADROOM_ALL, true).size();
	const RenderQuality::Preset full = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_HIGH, RenderQuality::HEADROOM_ALL, total, true);
	const RenderQuality::Preset high = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_HIGH, 0, 0, false);
	// Every step on is the level itself.
	CHECK(full.directional_shadow_filter == high.directional_shadow_filter);
	CHECK(full.ssao_quality == high.ssao_quality);
	CHECK(full.scaling_3d_scale == doctest::Approx(high.scaling_3d_scale));
	CHECK(full.directional_shadow_size == high.directional_shadow_size);
	CHECK(full.directional_shadow_max_distance == doctest::Approx(high.directional_shadow_max_distance));
	// No step on: the render scale is at its floor and the effects are those of the level below.
	const RenderQuality::Preset none = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_HIGH, RenderQuality::HEADROOM_ALL, 0, true);
	const RenderQuality::Preset medium = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_MEDIUM, 0, 0, false);
	CHECK(none.scaling_3d_scale < high.scaling_3d_scale);
	CHECK(none.scaling_3d_scale >= 0.5f);
	CHECK(none.ssao_quality == medium.ssao_quality);
	CHECK(none.directional_shadow_filter == medium.directional_shadow_filter);
	// One step less than all: only the last step (the render scale) is given up.
	const RenderQuality::Preset one_less = RenderQuality::get_preset_with_headroom_steps(RenderQuality::LEVEL_HIGH, RenderQuality::HEADROOM_ALL, total - 1, true);
	CHECK(one_less.scaling_3d_scale < high.scaling_3d_scale);
	CHECK(one_less.ssao_quality == high.ssao_quality);
}

} // namespace TestHeadroomLadder
