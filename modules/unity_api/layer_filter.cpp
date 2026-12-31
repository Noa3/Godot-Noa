/**************************************************************************/
/*  render_texture_link.cpp                                                    */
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
#include "layer_filter.h"

#include "core/object/class_db.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"

void UnityLayerFilter::_collect_tracks(const Ref<AnimationNode> &p_node, HashSet<String> &r_tracks, int p_depth) const {
	if (p_node.is_null() || p_depth > 8) {
		return;
	}
	AnimationTree *tree = Object::cast_to<AnimationTree>(get_parent());
	if (Ref<AnimationNodeAnimation> an = p_node; an.is_valid()) {
		AnimationPlayer *player = tree ? Object::cast_to<AnimationPlayer>(tree->get_node_or_null(tree->get_animation_player())) : nullptr;
		if (player && player->has_animation(an->get_animation())) {
			Ref<Animation> anim = player->get_animation(an->get_animation());
			for (int i = 0; i < anim->get_track_count(); i++) {
				r_tracks.insert(String(anim->track_get_path(i)));
			}
		}
		return;
	}
	LocalVector<AnimationNode::ChildNode> children;
	p_node->get_child_nodes(&children);
	for (const AnimationNode::ChildNode &c : children) {
		_collect_tracks(c.node, r_tracks, p_depth + 1);
	}
}

void UnityLayerFilter::_setup() {
	layers.clear();
	AnimationTree *tree = Object::cast_to<AnimationTree>(get_parent());
	if (!tree) {
		return;
	}
	Ref<AnimationNodeBlendTree> bt = tree->get_root_animation_node();
	if (bt.is_null()) {
		return;
	}
	for (int li = 1; li < 64; li++) {
		const StringName mix_name = vformat("Mix%d", li);
		const StringName layer_name = vformat("Layer%d", li);
		if (!bt->has_node(mix_name) || !bt->has_node(layer_name)) {
			break;
		}
		Layer l;
		l.mix = mix_name;
		l.layer = layer_name;
		l.mix_node = bt->get_node(mix_name);
		if (l.mix_node.is_null() || !l.mix_node->is_filter_enabled()) {
			continue;
		}
		Array filters = l.mix_node->get("filters");
		for (const Variant &f : filters) {
			l.allowed.insert(String(NodePath(f)));
		}
		layers.push_back(l);
	}
	ready = true;
}

void UnityLayerFilter::update_filters() {
	AnimationTree *tree = Object::cast_to<AnimationTree>(get_parent());
	if (!tree || !ready) {
		return;
	}
	Ref<AnimationNodeBlendTree> bt = tree->get_root_animation_node();
	if (bt.is_null()) {
		return;
	}
	for (Layer &l : layers) {
		const String parameter = "parameters/" + String(l.layer) + "/playback";
		Ref<AnimationNodeStateMachinePlayback> pb = tree->get(parameter);
		if (pb.is_null()) {
			continue;
		}
		const String state = String(pb->get_current_node()) + "|" + String(pb->get_fading_from_node());
		if (l.known && state == l.last_state) {
			continue;
		}
		l.known = true;
		l.last_state = state;
		Ref<AnimationNodeStateMachine> sm = bt->get_node(l.layer);
		if (sm.is_null()) {
			continue;
		}
		HashSet<String> tracks;
		const StringName names[2] = { pb->get_current_node(), pb->get_fading_from_node() };
		for (int i = 0; i < 2; i++) {
			if (!String(names[i]).is_empty() && sm->has_node(names[i])) {
				_collect_tracks(sm->get_node(names[i]), tracks, 0);
			}
		}
		for (const String &path : l.allowed) {
			l.mix_node->set_filter_path(NodePath(path), tracks.has(path));
		}
	}
}

void UnityLayerFilter::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_setup();
			set_process(true);
		} break;
		case NOTIFICATION_PROCESS: {
			update_filters();
		} break;
	}
}

void UnityLayerFilter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("update_filters"), &UnityLayerFilter::update_filters);
	ClassDB::bind_method(D_METHOD("get_layer_count"), &UnityLayerFilter::get_layer_count);
}
