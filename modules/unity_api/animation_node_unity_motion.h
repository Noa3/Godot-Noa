/**************************************************************************/
/*  animation_node_unity_motion.h                                                    */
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

#include "scene/animation/animation_tree.h"

// The motion of an imported Unity state whose speed is not plain playback. Unity's state has a speed (a factor), an optional speed parameter
// that multiplies it, and an optional time parameter: with it the float parameter is the normalized time of the motion and the state does
// not play at all, it shows the pose at that time (a pose selector driven by a script or a slider). One input: the motion itself.
class AnimationNodeUnityMotion : public AnimationNode {
	GDCLASS(AnimationNodeUnityMotion, AnimationNode);

	double speed = 1.0;
	String speed_parameter;
	String time_parameter;
	double length = 0.0; // Seconds of the motion; 0 = use what the motion reported last.
	double last_length = 0.0;

protected:
	static void _bind_methods();

public:
	void set_speed(double p_speed) { speed = p_speed; }
	double get_speed() const { return speed; }
	void set_speed_parameter(const String &p_name) { speed_parameter = p_name; }
	String get_speed_parameter() const { return speed_parameter; }
	void set_time_parameter(const String &p_name) { time_parameter = p_name; }
	String get_time_parameter() const { return time_parameter; }
	void set_length(double p_length) { length = p_length; }
	double get_length() const { return length; }

	virtual String get_caption() const override;
	virtual NodeTimeInfo _process(ProcessState &p_process_state, AnimationNodeInstance &p_instance, const AnimationMixer::PlaybackInfo &p_playback_info, bool p_test_only = false) override;

	AnimationNodeUnityMotion();
};
