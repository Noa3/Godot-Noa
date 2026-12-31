/**************************************************************************/
/*  layer_filter.h                                                    */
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

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

class AnimationNode;
class AnimationNodeBlendTree;
class AnimationNodeStateMachine;
class AnimationTree;

// Unity layers only override what the CURRENT state of the layer animates; everything else of the layers below shows through. A Godot blend node
// with a filter blends the filtered tracks away from the lower input whenever the upper input has nothing for them, so a bone that another state of
// the same layer animates would drop to its rest pose while the layer plays a state without a curve for it. This node (a child of the
// AnimationTree of an imported Animator with several layers) narrows each layer's filter to the tracks of the clips of the layer's current state
// (and of the state it fades from), every frame the state changes.
class UnityLayerFilter : public Node {
	GDCLASS(UnityLayerFilter, Node);

	struct Layer {
		StringName mix;
		StringName layer;
		Ref<AnimationNode> mix_node;
		HashSet<String> allowed; // The tracks the layer may decide (its avatar mask or all tracks of its clips).
		String last_state;
		bool known = false;
	};
	LocalVector<Layer> layers;
	bool ready = false;

	void _setup();
	void _collect_tracks(const Ref<AnimationNode> &p_node, HashSet<String> &r_tracks, int p_depth) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// Re-reads the current state of every layer and updates the filters; also called once per frame.
	void update_filters();
	int get_layer_count() const { return layers.size(); }
};
