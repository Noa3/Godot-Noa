/**************************************************************************/
/*  timeline_editor.h                                                     */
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

#ifdef TOOLS_ENABLED

#include "../timeline.h"

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class Label;
class PopupMenu;
class ScrollContainer;
class TimelineCanvas;

// Bottom panel for editing a Timeline: tracks and clips are drawn on a time ruler,
// clips can be added, moved, resized and deleted, and the playhead can be scrubbed.
class TimelineEditor : public EditorDock {
	GDCLASS(TimelineEditor, EditorDock);

	friend class TimelineCanvas;

	Timeline *timeline = nullptr;
	TimelineCanvas *canvas = nullptr;
	ScrollContainer *scroll = nullptr;
	Label *time_label = nullptr;
	Button *new_asset_button = nullptr;
	Button *play_button = nullptr;
	Button *add_activation_button = nullptr;
	Button *add_animation_button = nullptr;
	Button *add_audio_button = nullptr;
	Button *add_signal_button = nullptr;

	// Values of the animated properties before a preview, restored when it ends.
	struct SavedValue {
		ObjectID object;
		Vector<StringName> subnames;
		Variant value;
	};
	Vector<SavedValue> saved_values;
	bool previewing = false;

	void _new_asset();
	void _add_track(TimelineTrack::TrackType p_type);
	void _play_pressed();
	void _stop_pressed();
	void _begin_preview();

protected:
	void _notification(int p_what);

public:
	void edit(Timeline *p_timeline);
	Timeline *get_timeline() const { return timeline; }
	Ref<TimelineAsset> get_asset() const;
	void seek(double p_time);
	void end_preview();
	void update_toolbar();
	TimelineEditor();
};

class TimelineEditorPlugin : public EditorPlugin {
	GDCLASS(TimelineEditorPlugin, EditorPlugin);

	TimelineEditor *editor = nullptr;

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "Timeline"; }
	virtual void edit(Object *p_object) override;
	virtual bool handles(Object *p_object) const override;
	virtual void make_visible(bool p_visible) override;
	virtual void save_external_data() override;
	TimelineEditorPlugin();
};

#endif // TOOLS_ENABLED
