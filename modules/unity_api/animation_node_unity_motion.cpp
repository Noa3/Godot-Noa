/**************************************************************************/
/*  animation_node_unity_motion.cpp                                                    */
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

#include "animation_node_unity_motion.h"

#include "animator_variables.h"

#include "core/object/class_db.h"

String AnimationNodeUnityMotion::get_caption() const {
	return "UnityMotion";
}

AnimationNode::NodeTimeInfo AnimationNodeUnityMotion::_process(ProcessState &p_process_state, AnimationNodeInstance &p_instance, const AnimationMixer::PlaybackInfo &p_playback_info, bool p_test_only) {
	AnimationMixer::PlaybackInfo pi = p_playback_info;
	pi.weight = 1.0;
	AnimatorVariables *vars = nullptr;
	if (p_process_state.tree && (!time_parameter.is_empty() || !speed_parameter.is_empty())) {
		vars = Object::cast_to<AnimatorVariables>(p_process_state.tree->get_node_or_null(p_process_state.tree->get_advance_expression_base_node()));
	}
	double factor = speed;
	if (vars && !speed_parameter.is_empty() && vars->has_value(speed_parameter)) {
		factor *= double(vars->get_value(speed_parameter));
	}
	const double len = length > 0.0 ? length : last_length;
	if (vars && !time_parameter.is_empty() && vars->has_value(time_parameter) && len > 0.0) {
		// Normalized time, as Unity reads it: a looping motion wraps around, the position inside the clip is the fraction.
		const double normalized = double(vars->get_value(time_parameter));
		pi.time = CLAMP(normalized, 0.0, 1.0) * len;
		pi.seeked = true;
		pi.is_external_seeking = false;
		pi.delta = 0.0;
	} else if (!pi.seeked) {
		pi.delta *= factor;
	}
	NodeTimeInfo info = blend_input(p_process_state, p_instance, 0, pi, FILTER_IGNORE, true, p_test_only);
	if (info.length > 0.0 && !Math::is_inf(info.length)) {
		last_length = info.length;
	}
	return info;
}

AnimationNodeUnityMotion::AnimationNodeUnityMotion() {
	add_input("in");
}

void AnimationNodeUnityMotion::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_speed", "speed"), &AnimationNodeUnityMotion::set_speed);
	ClassDB::bind_method(D_METHOD("get_speed"), &AnimationNodeUnityMotion::get_speed);
	ClassDB::bind_method(D_METHOD("set_speed_parameter", "name"), &AnimationNodeUnityMotion::set_speed_parameter);
	ClassDB::bind_method(D_METHOD("get_speed_parameter"), &AnimationNodeUnityMotion::get_speed_parameter);
	ClassDB::bind_method(D_METHOD("set_time_parameter", "name"), &AnimationNodeUnityMotion::set_time_parameter);
	ClassDB::bind_method(D_METHOD("get_time_parameter"), &AnimationNodeUnityMotion::get_time_parameter);
	ClassDB::bind_method(D_METHOD("set_length", "length"), &AnimationNodeUnityMotion::set_length);
	ClassDB::bind_method(D_METHOD("get_length"), &AnimationNodeUnityMotion::get_length);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed"), "set_speed", "get_speed");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "speed_parameter"), "set_speed_parameter", "get_speed_parameter");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "time_parameter"), "set_time_parameter", "get_time_parameter");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "length", PROPERTY_HINT_RANGE, "0,3600,0.001,or_greater,suffix:s"), "set_length", "get_length");
}
