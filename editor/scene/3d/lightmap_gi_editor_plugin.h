/**************************************************************************/
/*  lightmap_gi_editor_plugin.h                                           */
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

#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/safe_refcount.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/3d/lightmap_bake_estimate.h"
#include "scene/3d/lightmap_gi.h"

struct EditorProgress;
class EditorFileDialog;

class LightmapGIEditorPlugin : public EditorPlugin {
	GDCLASS(LightmapGIEditorPlugin, EditorPlugin);

	LightmapGI *lightmap = nullptr;

	Button *bake = nullptr;

	EditorFileDialog *file_dialog = nullptr;
	static EditorProgress *tmp_progress;
	static bool bake_func_step(float p_progress, const String &p_description, void *, bool p_refresh);
	static void bake_func_end(uint64_t p_time_started);

	static LightmapGIEditorPlugin *singleton;

	void _bake_select_file(const String &p_file);
	void _bake();
	static String _get_calibration_path();

	// Bake on a worker thread: the editor stays usable, the bake can be cancelled at any time. Only the lightmapper
	// itself runs on the thread; reading the scene and writing the result happens on the main thread between frames.
	struct BackgroundBake {
		Thread thread;
		bool running = false;
		SafeFlag cancel;
		SafeFlag finished;
		Mutex mutex;
		float progress = 0.0;
		String step_text;
		uint64_t time_started = 0;
		ObjectID lightmap_id;
		LightmapGI::BakeError result = LightmapGI::BAKE_ERROR_OK;
		String path;
		Node *root = nullptr;
	} background;
	static void _background_thread(void *p_self);
	static bool _background_step(float p_progress, const String &p_description, void *p_self, bool p_refresh);
	void _start_background_bake(LightmapGI *p_lightmap, Node *p_root, const String &p_file);
	void _finish_background_bake();
	void _handle_bake_result(LightmapGI *p_lightmap, LightmapGI::BakeError p_error);
	void _update_bake_button();

protected:
	void _notification(int p_what);

	static void _bind_methods();

public:
	virtual String get_plugin_name() const override { return "LightmapGI"; }
	virtual void edit(Object *p_object) override;
	virtual bool handles(Object *p_object) const override;
	virtual void make_visible(bool p_visible) override;

	// What this machine learned from earlier bakes (stored in the editor config folder, shared by all projects).
	static LightmapBakeEstimate::Calibration get_calibration();
	// Bakes p_lightmap as if the Bake Lightmaps button had been pressed for it (progress dialog, errors, file dialog).
	static void bake_lightmap(LightmapGI *p_lightmap);
	// The background bake (see Editor Settings, Filesystem > Tools > Lightmap GI > Bake In Background).
	static bool is_baking();
	// progress 0..1 and the name of the step that is running.
	static void get_bake_progress(float &r_progress, String &r_step);
	static void cancel_bake();

	LightmapGIEditorPlugin();
	~LightmapGIEditorPlugin();
};
