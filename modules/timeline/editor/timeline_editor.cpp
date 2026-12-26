/**************************************************************************/
/*  timeline_editor.cpp                                                   */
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

#ifdef TOOLS_ENABLED

#include "timeline_editor.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/scroll_container.h"

// The drawing and mouse handling area: ruler on top, one row per track, a gutter with track names.
class TimelineCanvas : public Control {
	GDCLASS(TimelineCanvas, Control);

	enum DragMode {
		DRAG_NONE,
		DRAG_SCRUB,
		DRAG_MOVE,
		DRAG_RESIZE,
	};
	enum MenuId {
		MENU_DELETE_CLIP,
		MENU_DELETE_TRACK,
	};

	static constexpr int GUTTER = 170;
	static constexpr int ROW_HEIGHT = 28;
	static constexpr int RULER_HEIGHT = 24;
	static constexpr int RESIZE_ZONE = 6;

	TimelineEditor *editor = nullptr;
	PopupMenu *menu = nullptr;
	float pixels_per_second = 100.0f;

	DragMode drag_mode = DRAG_NONE;
	Ref<TimelineClip> drag_clip;
	double drag_start_value = 0.0;
	double drag_duration_value = 0.0;
	double drag_grab_offset = 0.0;

	int menu_track = -1;
	int menu_clip = -1;

	float _time_to_x(double p_time) const { return GUTTER * EDSCALE + p_time * pixels_per_second; }
	double _x_to_time(float p_x) const { return MAX(0.0, (p_x - GUTTER * EDSCALE) / pixels_per_second); }
	static double _snap(double p_time) { return Math::round(p_time * 20.0) / 20.0; }
	int _row_at(float p_y) const {
		const float top = RULER_HEIGHT * EDSCALE;
		if (p_y < top) {
			return -1;
		}
		return int((p_y - top) / (ROW_HEIGHT * EDSCALE));
	}

	TypedArray<TimelineTrack> _tracks() const {
		Ref<TimelineAsset> asset = editor->get_asset();
		return asset.is_valid() ? asset->get_tracks() : TypedArray<TimelineTrack>();
	}

	// Finds the clip under p_pos in the given track row.
	Ref<TimelineClip> _clip_at(const Ref<TimelineTrack> &p_track, float p_x, int *r_index = nullptr) const {
		TypedArray<TimelineClip> clips = p_track->get_clips();
		for (int i = clips.size() - 1; i >= 0; i--) {
			Ref<TimelineClip> clip = clips[i];
			if (clip.is_valid() && p_x >= _time_to_x(clip->get_start()) && p_x <= _time_to_x(clip->get_end())) {
				if (r_index) {
					*r_index = i;
				}
				return clip;
			}
		}
		return Ref<TimelineClip>();
	}

	void _commit_clip_change(const Ref<TimelineClip> &p_clip, double p_old_start, double p_old_duration) {
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(drag_mode == DRAG_MOVE ? TTR("Move Timeline Clip") : TTR("Resize Timeline Clip"), UndoRedo::MERGE_DISABLE, editor->get_asset().ptr());
		ur->add_do_property(p_clip.ptr(), "start", p_clip->get_start());
		ur->add_do_property(p_clip.ptr(), "duration", p_clip->get_duration());
		ur->add_undo_property(p_clip.ptr(), "start", p_old_start);
		ur->add_undo_property(p_clip.ptr(), "duration", p_old_duration);
		ur->commit_action();
	}

	void _add_clip(const Ref<TimelineTrack> &p_track, double p_start) {
		Ref<TimelineClip> clip;
		clip.instantiate();
		clip->set_start(_snap(p_start));
		clip->set_duration(p_track->get_track_type() == TimelineTrack::TRACK_SIGNAL ? 0.1 : 1.0);
		TypedArray<TimelineClip> old_clips = p_track->get_clips();
		TypedArray<TimelineClip> new_clips = old_clips.duplicate();
		new_clips.push_back(clip);
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Add Timeline Clip"), UndoRedo::MERGE_DISABLE, editor->get_asset().ptr());
		ur->add_do_property(p_track.ptr(), "clips", new_clips);
		ur->add_undo_property(p_track.ptr(), "clips", old_clips);
		ur->commit_action();
		EditorNode::get_singleton()->push_item(clip.ptr());
	}

	void _delete_clip(const Ref<TimelineTrack> &p_track, int p_index) {
		TypedArray<TimelineClip> old_clips = p_track->get_clips();
		TypedArray<TimelineClip> new_clips = old_clips.duplicate();
		new_clips.remove_at(p_index);
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Delete Timeline Clip"), UndoRedo::MERGE_DISABLE, editor->get_asset().ptr());
		ur->add_do_property(p_track.ptr(), "clips", new_clips);
		ur->add_undo_property(p_track.ptr(), "clips", old_clips);
		ur->commit_action();
	}

	void _delete_track(int p_index) {
		Ref<TimelineAsset> asset = editor->get_asset();
		TypedArray<TimelineTrack> old_tracks = asset->get_tracks();
		TypedArray<TimelineTrack> new_tracks = old_tracks.duplicate();
		new_tracks.remove_at(p_index);
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Delete Timeline Track"), UndoRedo::MERGE_DISABLE, asset.ptr());
		ur->add_do_property(asset.ptr(), "tracks", new_tracks);
		ur->add_undo_property(asset.ptr(), "tracks", old_tracks);
		ur->commit_action();
	}

	void _menu_pressed(int p_id) {
		TypedArray<TimelineTrack> tracks = _tracks();
		if (menu_track < 0 || menu_track >= tracks.size()) {
			return;
		}
		Ref<TimelineTrack> track = tracks[menu_track];
		if (p_id == MENU_DELETE_CLIP && menu_clip >= 0) {
			_delete_clip(track, menu_clip);
		} else if (p_id == MENU_DELETE_TRACK) {
			_delete_track(menu_track);
		}
		update_size();
	}

public:
	void update_size() {
		TypedArray<TimelineTrack> tracks = _tracks();
		Ref<TimelineAsset> asset = editor->get_asset();
		const double total = MAX(10.0, (asset.is_valid() ? asset->get_duration() : 0.0) + 2.0);
		set_custom_minimum_size(Size2(_time_to_x(total), (RULER_HEIGHT + ROW_HEIGHT * MAX(tracks.size(), 1) + 10) * EDSCALE));
		queue_redraw();
	}

	void set_zoom(float p_pixels_per_second) {
		pixels_per_second = CLAMP(p_pixels_per_second, 20.0f, 800.0f);
		update_size();
	}
	float get_zoom() const { return pixels_per_second; }

	void gui_event(const Ref<InputEvent> &p_event) {
		Ref<TimelineAsset> asset = editor->get_asset();
		if (asset.is_null()) {
			return;
		}
		Ref<InputEventMouseButton> mb = p_event;
		if (mb.is_valid()) {
			const float x = mb->get_position().x;
			const float y = mb->get_position().y;
			if (mb->get_button_index() == MouseButton::LEFT && mb->is_pressed()) {
				if (y < RULER_HEIGHT * EDSCALE && x >= GUTTER * EDSCALE) {
					drag_mode = DRAG_SCRUB;
					editor->seek(_x_to_time(x));
					return;
				}
				TypedArray<TimelineTrack> tracks = asset->get_tracks();
				const int row = _row_at(y);
				if (row < 0 || row >= tracks.size()) {
					return;
				}
				Ref<TimelineTrack> track = tracks[row];
				if (x < GUTTER * EDSCALE) {
					EditorNode::get_singleton()->push_item(track.ptr());
					return;
				}
				Ref<TimelineClip> clip = _clip_at(track, x);
				if (clip.is_null()) {
					if (mb->is_double_click() || true) {
						_add_clip(track, _x_to_time(x));
						update_size();
					}
					return;
				}
				drag_clip = clip;
				drag_start_value = clip->get_start();
				drag_duration_value = clip->get_duration();
				if (x >= _time_to_x(clip->get_end()) - RESIZE_ZONE * EDSCALE) {
					drag_mode = DRAG_RESIZE;
				} else {
					drag_mode = DRAG_MOVE;
					drag_grab_offset = _x_to_time(x) - clip->get_start();
				}
				EditorNode::get_singleton()->push_item(clip.ptr());
			} else if (mb->get_button_index() == MouseButton::LEFT && !mb->is_pressed()) {
				if ((drag_mode == DRAG_MOVE || drag_mode == DRAG_RESIZE) && drag_clip.is_valid()) {
					_commit_clip_change(drag_clip, drag_start_value, drag_duration_value);
				}
				drag_mode = DRAG_NONE;
				drag_clip.unref();
				update_size();
			} else if (mb->get_button_index() == MouseButton::RIGHT && mb->is_pressed()) {
				TypedArray<TimelineTrack> tracks = asset->get_tracks();
				const int row = _row_at(y);
				if (row < 0 || row >= tracks.size()) {
					return;
				}
				Ref<TimelineTrack> track = tracks[row];
				menu_track = row;
				menu_clip = -1;
				menu->clear();
				if (x >= GUTTER * EDSCALE) {
					int index = -1;
					Ref<TimelineClip> clip = _clip_at(track, x, &index);
					if (clip.is_valid()) {
						menu_clip = index;
						menu->add_item(TTR("Delete Clip"), MENU_DELETE_CLIP);
					}
				}
				menu->add_item(TTR("Delete Track"), MENU_DELETE_TRACK);
				menu->set_position(get_screen_position() + mb->get_position());
				menu->reset_size();
				menu->popup();
			}
			return;
		}

		Ref<InputEventMouseMotion> mm = p_event;
		if (mm.is_valid()) {
			const float x = mm->get_position().x;
			if (drag_mode == DRAG_SCRUB) {
				editor->seek(_x_to_time(x));
			} else if (drag_mode == DRAG_MOVE && drag_clip.is_valid()) {
				drag_clip->set_start(_snap(_x_to_time(x) - drag_grab_offset));
				queue_redraw();
			} else if (drag_mode == DRAG_RESIZE && drag_clip.is_valid()) {
				drag_clip->set_duration(MAX(0.05, _snap(_x_to_time(x) - drag_clip->get_start())));
				queue_redraw();
			}
		}
	}

	void _notification(int p_what) {
		if (p_what != NOTIFICATION_DRAW) {
			return;
		}
		Ref<Font> font = get_theme_font(SceneStringName(font), SNAME("Label"));
		const int font_size = get_theme_font_size(SceneStringName(font_size), SNAME("Label"));
		const Color text_color = get_theme_color(SceneStringName(font_color), SNAME("Label"));
		const Color line_color = Color(text_color, 0.2);
		const Color accent = get_theme_color(SNAME("accent_color"), EditorStringName(Editor));
		const float gutter = GUTTER * EDSCALE;
		const float row_h = ROW_HEIGHT * EDSCALE;
		const float ruler_h = RULER_HEIGHT * EDSCALE;

		// Ruler with a tick every half second and a label every second.
		const float width = get_size().x;
		draw_rect(Rect2(0, 0, width, ruler_h), Color(0, 0, 0, 0.15));
		for (double t = 0.0; _time_to_x(t) < width; t += 0.5) {
			const float x = _time_to_x(t);
			const bool whole = Math::is_zero_approx(Math::fmod(t, 1.0));
			draw_line(Vector2(x, ruler_h - (whole ? 10 : 5) * EDSCALE), Vector2(x, ruler_h), text_color);
			if (whole) {
				draw_string(font, Vector2(x + 3 * EDSCALE, ruler_h - 12 * EDSCALE), vformat("%ds", (int)t), HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, text_color);
			}
		}

		TypedArray<TimelineTrack> tracks = _tracks();
		const PackedStringArray problems = editor->get_timeline() ? editor->get_timeline()->get_missing_targets() : PackedStringArray();
		for (int i = 0; i < tracks.size(); i++) {
			Ref<TimelineTrack> track = tracks[i];
			if (track.is_null()) {
				continue;
			}
			bool has_problem = false;
			const String problem_prefix = vformat("track %d:", i + 1);
			for (const String &p : problems) {
				has_problem = has_problem || p.begins_with(problem_prefix);
			}
			const float y = ruler_h + i * row_h;
			draw_line(Vector2(0, y + row_h), Vector2(width, y + row_h), line_color);
			String name = track->get_target().is_empty() ? String("(no target)") : String(track->get_target());
			switch (track->get_track_type()) {
				case TimelineTrack::TRACK_ACTIVATION:
					name += " [A]";
					break;
				case TimelineTrack::TRACK_ANIMATION:
					name += " [Anim]";
					break;
				case TimelineTrack::TRACK_AUDIO:
					name += " [Audio]";
					break;
				case TimelineTrack::TRACK_SIGNAL:
					name += " [Signal]";
					break;
			}
			if (has_problem) {
				name += " (!)";
			}
			draw_string(font, Vector2(6 * EDSCALE, y + row_h * 0.7), name, HORIZONTAL_ALIGNMENT_LEFT, gutter - 12 * EDSCALE, font_size, has_problem ? Color(1, 0.5, 0.4) : text_color);

			TypedArray<TimelineClip> clips = track->get_clips();
			for (int c = 0; c < clips.size(); c++) {
				Ref<TimelineClip> clip = clips[c];
				if (clip.is_null()) {
					continue;
				}
				const Rect2 r(_time_to_x(clip->get_start()), y + 3 * EDSCALE, MAX(2.0f, clip->get_duration() * pixels_per_second), row_h - 6 * EDSCALE);
				draw_rect(r, Color(accent, 0.55));
				draw_rect(r, accent, false, EDSCALE);
				if (track->get_track_type() == TimelineTrack::TRACK_ANIMATION && clip->get_animation().is_valid()) {
					String clip_name = clip->get_animation()->get_name();
					if (clip_name.is_empty()) {
						const String path = clip->get_animation()->get_path();
						if (!path.is_empty() && !path.contains("::")) {
							clip_name = path.get_file().get_basename();
						} else if (track->get_target().get_name_count() > 0) {
							clip_name = String(track->get_target().get_name(track->get_target().get_name_count() - 1));
						} else {
							clip_name = TTR("Animation");
						}
					}
					draw_string(font, Vector2(r.position.x + 4 * EDSCALE, r.position.y + r.size.y * 0.7), clip_name, HORIZONTAL_ALIGNMENT_LEFT, r.size.x - 6 * EDSCALE, font_size, text_color);
				} else if (track->get_track_type() == TimelineTrack::TRACK_AUDIO) {
					String clip_name = TTR("(no audio)");
					if (clip->get_audio().is_valid()) {
						const String path = clip->get_audio()->get_path();
						clip_name = (!path.is_empty() && !path.contains("::")) ? path.get_file().get_basename() : TTR("Audio");
					}
					draw_string(font, Vector2(r.position.x + 4 * EDSCALE, r.position.y + r.size.y * 0.7), clip_name, HORIZONTAL_ALIGNMENT_LEFT, r.size.x - 6 * EDSCALE, font_size, text_color);
				} else if (track->get_track_type() == TimelineTrack::TRACK_SIGNAL) {
					// Markers: the label sits to the right of the clip's start.
					const String method_name = clip->get_method() == StringName() ? String(TTR("(no method)")) : String(clip->get_method());
					draw_string(font, Vector2(r.position.x + r.size.x + 4 * EDSCALE, r.position.y + r.size.y * 0.7), method_name, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, text_color);
				}
			}
		}
		draw_line(Vector2(gutter, 0), Vector2(gutter, get_size().y), line_color);

		// Playhead.
		if (editor->get_timeline()) {
			const float px = _time_to_x(editor->get_timeline()->get_time());
			draw_line(Vector2(px, 0), Vector2(px, get_size().y), Color(1, 0.3, 0.3), 2 * EDSCALE);
		}
	}

	TimelineCanvas(TimelineEditor *p_editor) {
		editor = p_editor;
		set_clip_contents(true);
		connect(SceneStringName(gui_input), callable_mp(this, &TimelineCanvas::gui_event));
		menu = memnew(PopupMenu);
		menu->connect(SceneStringName(id_pressed), callable_mp(this, &TimelineCanvas::_menu_pressed));
		add_child(menu);
	}
};

// TimelineEditor

Ref<TimelineAsset> TimelineEditor::get_asset() const {
	return timeline ? timeline->get_asset() : Ref<TimelineAsset>();
}

void TimelineEditor::_notification(int p_what) {
	if (p_what == NOTIFICATION_PROCESS && timeline) {
		time_label->set_text(vformat("%.2f / %.2f s", timeline->get_time(), timeline->get_duration()));
		play_button->set_text(timeline->is_playing() ? TTR("Pause") : TTR("Play"));
		canvas->queue_redraw();
	}
}

void TimelineEditor::update_toolbar() {
	const bool has_asset = timeline && timeline->get_asset().is_valid();
	new_asset_button->set_visible(timeline && !has_asset);
	add_activation_button->set_disabled(!has_asset);
	add_animation_button->set_disabled(!has_asset);
	add_audio_button->set_disabled(!has_asset);
	add_signal_button->set_disabled(!has_asset);
	play_button->set_disabled(!has_asset);
	canvas->update_size();
}

void TimelineEditor::edit(Timeline *p_timeline) {
	if (timeline != p_timeline) {
		end_preview();
	}
	timeline = p_timeline;
	update_toolbar();
}

void TimelineEditor::_new_asset() {
	if (!timeline) {
		return;
	}
	Ref<TimelineAsset> asset;
	asset.instantiate();
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Create Timeline Asset"), UndoRedo::MERGE_DISABLE, timeline);
	ur->add_do_property(timeline, "asset", asset);
	ur->add_undo_property(timeline, "asset", timeline->get_asset());
	ur->commit_action();
	update_toolbar();
}

void TimelineEditor::_add_track(TimelineTrack::TrackType p_type) {
	Ref<TimelineAsset> asset = get_asset();
	if (asset.is_null()) {
		return;
	}
	Ref<TimelineTrack> track;
	track.instantiate();
	track->set_track_type(p_type);
	// Target the selected scene node, as a path from the parent of the Timeline.
	TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
	if (timeline->get_parent()) {
		for (int i = 0; i < selected.size(); i++) {
			Node *n = Object::cast_to<Node>(selected[i]);
			if (n && n != timeline && timeline->is_inside_tree() && n->is_inside_tree()) {
				track->set_target(timeline->get_parent()->get_path_to(n));
				break;
			}
		}
	}
	TypedArray<TimelineTrack> old_tracks = asset->get_tracks();
	TypedArray<TimelineTrack> new_tracks = old_tracks.duplicate();
	new_tracks.push_back(track);
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Add Timeline Track"), UndoRedo::MERGE_DISABLE, asset.ptr());
	ur->add_do_property(asset.ptr(), "tracks", new_tracks);
	ur->add_undo_property(asset.ptr(), "tracks", old_tracks);
	ur->commit_action();
	canvas->update_size();
}

// Remembers the current values of everything the timeline animates, so that previewing does not change the scene for good.
void TimelineEditor::_begin_preview() {
	if (previewing || !timeline || !timeline->get_parent()) {
		return;
	}
	Ref<TimelineAsset> asset = get_asset();
	if (asset.is_null()) {
		return;
	}
	Ref<Animation> anim = asset->compile();
	saved_values.clear();
	for (int i = 0; i < anim->get_track_count(); i++) {
		if (anim->track_get_type(i) != Animation::TYPE_VALUE) {
			continue;
		}
		const NodePath path = anim->track_get_path(i);
		Node *node = timeline->get_parent()->get_node_or_null(NodePath(path.get_concatenated_names()));
		if (!node || path.get_subname_count() == 0) {
			continue;
		}
		SavedValue saved;
		saved.object = node->get_instance_id();
		saved.subnames = path.get_as_property_path().get_subnames();
		saved.value = node->get_indexed(saved.subnames);
		saved_values.push_back(saved);
	}
	previewing = true;
}

void TimelineEditor::end_preview() {
	if (timeline) {
		timeline->stop();
	}
	if (previewing) {
		for (const SavedValue &saved : saved_values) {
			Object *obj = ObjectDB::get_instance(saved.object);
			if (obj) {
				obj->set_indexed(saved.subnames, saved.value);
			}
		}
	}
	saved_values.clear();
	previewing = false;
	canvas->queue_redraw();
}

void TimelineEditor::seek(double p_time) {
	if (!timeline) {
		return;
	}
	_begin_preview();
	timeline->seek(p_time);
	canvas->queue_redraw();
}

void TimelineEditor::_play_pressed() {
	if (!timeline) {
		return;
	}
	if (timeline->is_playing()) {
		timeline->pause();
	} else {
		_begin_preview();
		timeline->play(false);
	}
}

void TimelineEditor::_stop_pressed() {
	end_preview();
}

TimelineEditor::TimelineEditor() {
	set_name(TTRC("Timeline"));
	set_icon_name("Animation");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	HBoxContainer *toolbar = memnew(HBoxContainer);
	vb->add_child(toolbar);

	new_asset_button = memnew(Button);
	new_asset_button->set_text(TTR("New Timeline Asset"));
	new_asset_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_new_asset));
	toolbar->add_child(new_asset_button);

	play_button = memnew(Button);
	play_button->set_text(TTR("Play"));
	play_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_play_pressed));
	toolbar->add_child(play_button);

	Button *stop = memnew(Button);
	stop->set_text(TTR("Stop"));
	stop->set_tooltip_text(TTR("Stop and restore the scene to its state before the preview."));
	stop->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_stop_pressed));
	toolbar->add_child(stop);

	time_label = memnew(Label);
	toolbar->add_child(time_label);

	add_activation_button = memnew(Button);
	add_activation_button->set_text(TTR("Add Activation Track"));
	add_activation_button->set_tooltip_text(TTR("Adds a track that shows the selected node while a clip is active."));
	add_activation_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_add_track).bind(TimelineTrack::TRACK_ACTIVATION));
	toolbar->add_child(add_activation_button);

	add_animation_button = memnew(Button);
	add_animation_button->set_text(TTR("Add Animation Track"));
	add_animation_button->set_tooltip_text(TTR("Adds a track that plays animations on the selected node."));
	add_animation_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_add_track).bind(TimelineTrack::TRACK_ANIMATION));
	toolbar->add_child(add_animation_button);

	add_audio_button = memnew(Button);
	add_audio_button->set_text(TTR("Add Audio Track"));
	add_audio_button->set_tooltip_text(TTR("Adds a track that plays audio on the selected AudioStreamPlayer node."));
	add_audio_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_add_track).bind(TimelineTrack::TRACK_AUDIO));
	toolbar->add_child(add_audio_button);

	add_signal_button = memnew(Button);
	add_signal_button->set_text(TTR("Add Signal Track"));
	add_signal_button->set_tooltip_text(TTR("Adds a track whose clips call a method on the selected node at their start."));
	add_signal_button->connect(SceneStringName(pressed), callable_mp(this, &TimelineEditor::_add_track).bind(TimelineTrack::TRACK_SIGNAL));
	toolbar->add_child(add_signal_button);

	Label *hint = memnew(Label);
	hint->set_text(TTR("Click an empty track row to add a clip, drag clips to move, drag their right edge to resize, right-click to delete."));
	hint->set_theme_type_variation("HeaderSmall");
	vb->add_child(hint);

	scroll = memnew(ScrollContainer);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	vb->add_child(scroll);
	canvas = memnew(TimelineCanvas(this));
	scroll->add_child(canvas);
}

// TimelineEditorPlugin

void TimelineEditorPlugin::edit(Object *p_object) {
	editor->edit(Object::cast_to<Timeline>(p_object));
}

bool TimelineEditorPlugin::handles(Object *p_object) const {
	return p_object->is_class("Timeline");
}

void TimelineEditorPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		editor->make_visible();
	} else {
		editor->end_preview();
		editor->close();
	}
	editor->set_process(p_visible);
}

void TimelineEditorPlugin::save_external_data() {
	// Do not save preview values into scenes.
	editor->end_preview();
}

void TimelineEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(TimelineCanvas);
	GDREGISTER_ABSTRACT_CLASS(TimelineEditor);
}

TimelineEditorPlugin::TimelineEditorPlugin() {
	editor = memnew(TimelineEditor);
	editor->set_custom_minimum_size(Size2(0, 250) * EDSCALE);
	EditorDockManager::get_singleton()->add_dock(editor);
	editor->close();
}

#endif // TOOLS_ENABLED
