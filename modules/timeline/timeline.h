/**************************************************************************/
/*  timeline.h                                                            */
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

#include "timeline_asset.h"

#include "scene/main/node.h"

class AnimationPlayer;

// Plays a TimelineAsset. Track targets are NodePaths relative to the parent of this node.
class Timeline : public Node {
	GDCLASS(Timeline, Node);

	Ref<TimelineAsset> asset;
	bool autoplay = false;
	bool seeking = false;
	bool loop = false;
	float speed_scale = 1.0;

	AnimationPlayer *player = nullptr;

	void _rebuild();
	void _animation_finished(const StringName &p_name);
	void _timeline_fire(const String &p_target, const StringName &p_method, const Array &p_args);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_asset(const Ref<TimelineAsset> &p_asset);
	Ref<TimelineAsset> get_asset() const { return asset; }
	void set_autoplay(bool p_autoplay);
	bool is_autoplay() const { return autoplay; }
	void set_loop(bool p_loop);
	bool is_loop() const { return loop; }
	void set_speed_scale(float p_speed);
	float get_speed_scale() const { return speed_scale; }

	void play(bool p_from_start = true);
	void pause();
	void stop();
	void seek(double p_time);
	double get_time() const;
	double get_duration() const;
	bool is_playing() const;
	// Paths of tracks whose target node does not exist (or has the wrong type), for warnings in the editor.
	PackedStringArray get_missing_targets() const;
};
