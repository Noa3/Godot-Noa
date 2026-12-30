/**************************************************************************/
/*  camera_stack.h                                                        */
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

#include "camera_overlay.h"

#include "core/object/object_id.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"
#include "scene/main/node.h"
#include "scene/resources/environment.h"

class CanvasLayer;
class SubViewport;
class TextureRect;
class Viewport;

// Unity's camera stacking: the view of the node's viewport (the base view) with the output of overlay cameras drawn on
// top of it, in list order. Each active overlay is an internal SubViewport that shares the world of the base view and
// is shown on a CanvasLayer. Nothing is created while the overlay list is empty.
class CameraStack : public Node {
	GDCLASS(CameraStack, Node);

public:
	static constexpr int AUTO_LAYER_2D = 1;
	static constexpr int AUTO_LAYER_3D = -1;

private:
	struct Slot {
		SubViewport *viewport = nullptr;
		Node *proxy = nullptr; // The camera inside the overlay viewport that mirrors the source camera.
		TextureRect *rect = nullptr;
		ObjectID source;
		bool is_3d = false;
		Ref<Environment> derived_environment;
		ObjectID derived_from;
		bool derived_base_lighting = true;
		bool shares_world_2d = false;
		bool suspended = false; // Kept (with the canvases handed to it) but not drawn: the base camera is not current, or the camera is hidden.
		Vector<ObjectID> layers; // CanvasLayers handed to the overlay viewport.
	};

	Vector<Ref<CameraOverlay>> overlays;
	Vector<Slot> slots;
	NodePath base_camera;
	uint32_t base_canvas_cull_mask = 0xFFFFFFFF;
	bool auto_layer = true;
	int layer = AUTO_LAYER_2D;

	CanvasLayer *composite = nullptr;
	bool synced = false; // Connected to the render loop.
	bool rebuild_queued = false;
	bool mask_applied = false;
	uint32_t saved_canvas_cull_mask = 0xFFFFFFFF;
	ObjectID mask_viewport;

	Viewport *_get_base_viewport() const;
	Node *_get_base_camera() const;
	int _effective_layer() const;
	bool _base_is_3d() const;
	bool _base_camera_is_current() const;

	void _queue_rebuild();
	void _rebuild();
	void _free_slot(int p_index);
	void _free_all();
	bool _try_build_slot(int p_index);
	void _sync();
	void _sync_slot(int p_index, Viewport *p_base, const Vector2i &p_pixels, const Size2i &p_content);
	void _update_connection();
	void _apply_base_mask();
	void _restore_base_mask();
	void _overlay_changed();
	Ref<Environment> _derive_environment(const Ref<Environment> &p_base, bool p_base_lighting) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_overlays(const TypedArray<CameraOverlay> &p_overlays);
	TypedArray<CameraOverlay> get_overlays() const;

	void set_base_camera(const NodePath &p_camera);
	NodePath get_base_camera() const { return base_camera; }

	void set_base_canvas_cull_mask(uint32_t p_mask);
	uint32_t get_base_canvas_cull_mask() const { return base_canvas_cull_mask; }

	void apply_culling_masks(int64_t p_base_mask, const PackedInt64Array &p_overlay_masks);
	Dictionary get_debug_info() const;
	Array get_subtree_report(Node *p_root, int p_overlay_index, int p_max_nodes = 200) const;
	Dictionary get_overlay_image_stats(int p_index, const String &p_save_path = String()) const;

	void set_auto_layer(bool p_auto);
	bool is_auto_layer() const { return auto_layer; }

	void set_layer(int p_layer);
	int get_layer() const { return layer; }

	Ref<CameraOverlay> add_overlay(const NodePath &p_camera, int p_index = -1);
	void remove_overlay(int p_index);
	void clear_overlays();
	int get_overlay_count() const { return overlays.size(); }
	Ref<CameraOverlay> get_overlay(int p_index) const;
	int find_overlay(const NodePath &p_camera) const;

	// The viewport an overlay is drawn in; null while the overlay is not active (disabled, camera missing or hidden).
	SubViewport *get_overlay_viewport(int p_index) const;
	bool is_overlay_active(int p_index) const;
	// The camera inside the overlay viewport.
	Node *get_overlay_camera(int p_index) const;

	PackedStringArray get_configuration_warnings() const override;

	CameraStack();
	~CameraStack();
};
