/**************************************************************************/
/*  culling_view.h                                                        */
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

#include "core/object/object.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "scene/resources/mesh.h"
#include "servers/rendering/renderer_culling_debug.h"

class StandardMaterial3D;
class Viewport;

// The culling view of the Frame Debugger (docs/godot-noa/CULLING_VIEW.md): why was an object not drawn?
//
// The renderer (CullingDebug) records, for every object it leaves out, the reason. This class switches that on, draws the boxes of
// the hidden objects in the reason's colour and the frozen culling frustum into the game, and sends counts and the occlusion buffer
// to the editor. Only exists in the editor and in debug builds, and does nothing until it is switched on.
class CullingView : public Object {
	GDCLASS(CullingView, Object);

public:
	// Same numbers as CullingDebug::Reason.
	enum Reason {
		REASON_LAYER = CullingDebug::REASON_LAYER,
		REASON_ROOM = CullingDebug::REASON_ROOM,
		REASON_FRUSTUM = CullingDebug::REASON_FRUSTUM,
		REASON_FAR_PLANE = CullingDebug::REASON_FAR_PLANE,
		REASON_VISIBILITY_RANGE = CullingDebug::REASON_VISIBILITY_RANGE,
		REASON_SMALL = CullingDebug::REASON_SMALL,
		REASON_OCCLUSION = CullingDebug::REASON_OCCLUSION,
		REASON_MAX = CullingDebug::REASON_MAX,
	};

private:
	static inline CullingView *singleton = nullptr;

	bool enabled = false;
	bool draw_boxes = true;
	bool frozen = false;
	uint32_t box_reason_mask = 0;
	int depth_mip = -1;
	ObjectID viewport_id; // 0 = the main window.
	bool report_to_editor = false;

	CullingDebug::Snapshot snapshot;
	uint64_t known_serial = 0;
	uint64_t last_report_msec = 0;
	bool process_connected = false;

	// The things drawn into the game. Created when the view is switched on, freed when it is switched off.
	RID scenario;
	RID boxes_multimesh;
	RID boxes_instance;
	RID frustum_instance;
	Ref<ArrayMesh> box_mesh;
	Ref<ArrayMesh> frustum_mesh;
	Ref<StandardMaterial3D> material;
	Vector<float> box_buffer;
	bool frustum_drawn = false;

	Viewport *_get_viewport() const;
	void _apply();
	void _process();
	void _create_overlay(const RID &p_scenario);
	void _free_overlay();
	void _update_boxes();
	void _update_frustum();
	Dictionary _stats_dictionary() const;
	void _report_to_editor();

protected:
	static void _bind_methods();

public:
	static CullingView *get_singleton() { return singleton; }

	static void initialize();
	static void deinitialize();

	static Color get_reason_color(int p_reason);
	static uint32_t get_default_box_mask();

	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_draw_boxes(bool p_draw);
	bool is_drawing_boxes() const { return draw_boxes; }
	void set_box_reasons(uint32_t p_mask);
	uint32_t get_box_reasons() const { return box_reason_mask; }
	void set_frozen(bool p_frozen);
	bool is_frozen() const { return frozen; }
	void set_depth_mip(int p_mip);
	int get_depth_mip() const { return depth_mip; }
	void set_viewport(Viewport *p_viewport);
	Dictionary get_stats() const;
	Ref<Image> get_depth_image() const { return snapshot.depth_image; }

	// From the editor: {enabled, boxes, box_mask, freeze, depth_mip}. The view then reports to the editor four times a second.
	void apply_editor_config(const Dictionary &p_config);

	CullingView();
	~CullingView();
};

VARIANT_ENUM_CAST(CullingView::Reason);
