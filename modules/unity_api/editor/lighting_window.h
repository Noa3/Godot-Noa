/**************************************************************************/
/*  lighting_window.h                                                     */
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

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/3d/lightmap_bake_estimate.h"

class Button;
class CheckBox;
class GridContainer;
class Label;
class LightmapGI;
class OptionButton;
class ProgressBar;
class RichTextLabel;
class SpinBox;

// Lighting window (Unity: Window > Rendering > Lighting). The bake settings of the LightmapGI node of the
// edited scene in one place, with presets, what takes part in the bake, and what the settings cost in
// time and memory. Every change is an undo step of the LightmapGI node, so the Inspector stays in sync.
class LightingWindow : public EditorDock {
	GDCLASS(LightingWindow, EditorDock);

	OptionButton *node_picker = nullptr;
	Button *create_button = nullptr;
	OptionButton *preset = nullptr;
	GridContainer *grid = nullptr;
	OptionButton *quality = nullptr;
	SpinBox *bounces = nullptr;
	SpinBox *indirect = nullptr;
	SpinBox *resolution = nullptr;
	CheckBox *directional = nullptr;
	CheckBox *supersampling = nullptr;
	SpinBox *supersampling_factor = nullptr;
	SpinBox *max_size = nullptr;
	CheckBox *use_denoiser = nullptr;
	OptionButton *denoiser_method = nullptr;
	SpinBox *denoiser_range = nullptr;
	OptionButton *probes = nullptr;
	CheckBox *interior = nullptr;
	RichTextLabel *scene_info = nullptr;
	RichTextLabel *cost_info = nullptr;
	Button *bake_button = nullptr;
	ProgressBar *bake_progress = nullptr;
	Label *bake_step = nullptr;
	void _update_bake_progress();
	Button *select_button = nullptr;

	double estimated_msec = 0.0;
	bool updating = false;
	bool refresh_queued = false;
	ObjectID current;

	LightmapGI *_get_current() const;
	void _find_nodes(Node *p_node, Vector<LightmapGI *> &r_nodes) const;
	void _queue_refresh();
	void _refresh();
	bool _is_oidn_available() const;
	void _set_property(const StringName &p_property, const Variant &p_value);
	void _value_changed(const Variant &p_value, const StringName &p_property);
	void _apply_preset(int p_index);
	void _denoiser_method_selected(int p_index);
	void _node_picked(int p_index);
	void _create_node();
	void _select_node();
	void _bake();

	static String _format_duration(double p_msec);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// The two information texts as plain text (for tests and tools).
	String get_info_text() const;
	// Estimated bake time with the current settings in milliseconds, 0 while unknown.
	double get_estimated_msec() const;
	bool is_baking() const;
	void cancel_bake();

	LightingWindow();
};

class LightingPlugin : public EditorPlugin {
	GDCLASS(LightingPlugin, EditorPlugin);

	LightingWindow *window = nullptr;
	void _open();

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "GodotNoaLighting"; }
	LightingPlugin();
	~LightingPlugin();
};

#endif // TOOLS_ENABLED
