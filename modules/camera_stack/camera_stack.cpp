/**************************************************************************/
/*  camera_stack.cpp                                                      */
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

#include "camera_stack.h"

#include "core/config/engine.h"
#include "core/io/image.h"
#include "core/object/callable_mp.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "scene/2d/camera_2d.h"
#include "scene/2d/node_2d.h"
#include "scene/2d/polygon_2d.h"
#include "scene/2d/sprite_2d.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/gui/control.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/gui/texture_rect.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/camera_attributes.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

namespace {
// How often (in frames) the environment an overlay inherits from the base view is rebuilt, so edits show up.
constexpr uint64_t ENV_REFRESH_FRAMES = 30;
} // namespace

CameraStack::CameraStack() {
}

CameraStack::~CameraStack() {
}

Viewport *CameraStack::_get_base_viewport() const {
	return is_inside_tree() ? get_viewport() : nullptr;
}

Node *CameraStack::_get_base_camera() const {
	Node *cam = nullptr;
	if (!base_camera.is_empty()) {
		cam = get_node_or_null(base_camera);
	} else {
		cam = get_parent();
	}
#ifndef _3D_DISABLED
	if (Object::cast_to<Camera3D>(cam)) {
		return cam;
	}
#endif // _3D_DISABLED
	if (Object::cast_to<Camera2D>(cam)) {
		return cam;
	}
	return nullptr;
}

bool CameraStack::_base_is_3d() const {
#ifdef _3D_DISABLED
	return false;
#else
	Node *cam = _get_base_camera();
	if (Object::cast_to<Camera3D>(cam)) {
		return true;
	}
	if (Object::cast_to<Camera2D>(cam)) {
		return false;
	}
	Viewport *vp = _get_base_viewport();
	return vp && vp->get_camera_3d() != nullptr && vp->get_camera_2d() == nullptr;
#endif // _3D_DISABLED
}

bool CameraStack::_base_camera_is_current() const {
	Node *cam = _get_base_camera();
#ifndef _3D_DISABLED
	if (Camera3D *c3 = Object::cast_to<Camera3D>(cam)) {
		return c3->is_current();
	}
#endif // _3D_DISABLED
	if (Camera2D *c2 = Object::cast_to<Camera2D>(cam)) {
		return c2->is_current();
	}
	return true;
}

int CameraStack::_effective_layer() const {
	if (!auto_layer) {
		return layer;
	}
	return _base_is_3d() ? AUTO_LAYER_3D : AUTO_LAYER_2D;
}

void CameraStack::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!overlays.is_empty()) {
				_queue_rebuild();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_free_all();
			_restore_base_mask();
			_update_connection();
		} break;
	}
}

void CameraStack::_queue_rebuild() {
	if (rebuild_queued || !is_inside_tree()) {
		return;
	}
	rebuild_queued = true;
	callable_mp(this, &CameraStack::_rebuild).call_deferred();
}

void CameraStack::_rebuild() {
	rebuild_queued = false;
	_free_all();
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		_update_connection();
		return;
	}
	slots.resize(overlays.size());
	_update_connection();
	_sync();
}

void CameraStack::_update_connection() {
	bool want = is_inside_tree() && (!overlays.is_empty() || base_canvas_cull_mask != 0xFFFFFFFF) && !Engine::get_singleton()->is_editor_hint();
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs) {
		return;
	}
	Callable cb = callable_mp(this, &CameraStack::_sync);
	if (want && !synced) {
		rs->connect("frame_pre_draw", cb);
		synced = true;
	} else if (!want && synced) {
		rs->disconnect("frame_pre_draw", cb);
		synced = false;
	}
}

void CameraStack::_free_slot(int p_index) {
	ERR_FAIL_INDEX(p_index, slots.size());
	Slot &slot = slots.write[p_index];
	for (const ObjectID &id : slot.layers) {
		CanvasLayer *cl = Object::cast_to<CanvasLayer>(ObjectDB::get_instance(id));
		if (cl) {
			cl->set_custom_viewport(nullptr);
		}
	}
	slot.layers.clear();
	if (slot.rect) {
		if (slot.rect->get_parent()) {
			slot.rect->get_parent()->remove_child(slot.rect);
		}
		memdelete(slot.rect);
		slot.rect = nullptr;
	}
	if (slot.viewport) {
		if (slot.viewport->get_parent()) {
			slot.viewport->get_parent()->remove_child(slot.viewport);
		}
		memdelete(slot.viewport); // Takes the mirror camera with it.
		slot.viewport = nullptr;
		slot.proxy = nullptr;
	}
	slot.source = ObjectID();
	slot.suspended = false;
	slot.shares_world_2d = false;
	slot.derived_environment.unref();
	slot.derived_from = ObjectID();
}

void CameraStack::_free_all() {
	for (int i = 0; i < slots.size(); i++) {
		_free_slot(i);
	}
	slots.clear();
	if (composite) {
		if (composite->get_parent()) {
			composite->get_parent()->remove_child(composite);
		}
		memdelete(composite);
		composite = nullptr;
	}
}

bool CameraStack::_try_build_slot(int p_index) {
	Ref<CameraOverlay> ov = overlays[p_index];
	if (ov.is_null() || !ov->is_enabled()) {
		return false;
	}
	Viewport *base = _get_base_viewport();
	if (!base) {
		return false;
	}
	Node *src = get_node_or_null(ov->get_camera());
	if (!src || !src->is_inside_tree()) {
		return false;
	}
#ifndef _3D_DISABLED
	Camera3D *src3 = Object::cast_to<Camera3D>(src);
	const bool src_is_3d = src3 != nullptr;
	const bool src3_visible = src3 && src3->is_visible_in_tree();
#else
	const bool src_is_3d = false; // No 3D in this build: every overlay is a Camera2D.
	const bool src3_visible = false;
#endif // _3D_DISABLED
	Camera2D *src2 = Object::cast_to<Camera2D>(src);
	if (!src_is_3d && !src2) {
		return false;
	}
	// A hidden camera or a base camera that is not current draws nothing, but the canvases that belong to the overlay must not fall
	// back to the base view: such an overlay is kept, suspended, only if canvases are handed to it.
	const bool visible = src3_visible || (src2 && src2->is_visible_in_tree());
	if ((!visible || !_base_camera_is_current()) && ov->get_canvas_layer_paths().is_empty()) {
		return false;
	}

	Slot &slot = slots.write[p_index];
	slot.is_3d = src_is_3d;
	slot.source = src->get_instance_id();

	if (!composite) {
		composite = memnew(CanvasLayer);
		composite->set_name("CameraStackLayer");
		add_child(composite, false, INTERNAL_MODE_BACK);
	}

	SubViewport *vp = memnew(SubViewport);
	vp->set_name("Overlay" + itos(p_index));
	vp->set_transparent_background(true);
	vp->set_disable_input(true);
	vp->set_update_mode(SubViewport::UPDATE_ALWAYS);
	vp->set_size(Size2i(base->get_visible_rect().size.maxf(1)));
	if (slot.is_3d) {
#ifndef _3D_DISABLED
		vp->set_positional_shadow_atlas_size(ov->is_rendering_shadows() ? base->get_positional_shadow_atlas_size() : 0);
#endif // _3D_DISABLED
	} else {
#ifndef _3D_DISABLED
		vp->set_disable_3d(true);
#endif // _3D_DISABLED
		vp->set_world_2d(base->find_world_2d());
	}
	slot.shares_world_2d = !slot.is_3d || ov->is_drawing_canvas_items();
	if (slot.is_3d && ov->is_drawing_canvas_items()) {
		vp->set_world_2d(base->find_world_2d());
	}
	add_child(vp, false, INTERNAL_MODE_BACK);
	slot.viewport = vp;

#ifndef _3D_DISABLED
	if (slot.is_3d) {
		Camera3D *proxy = memnew(Camera3D);
		proxy->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
		vp->add_child(proxy);
		proxy->make_current();
		slot.proxy = proxy;
	} else
#endif // _3D_DISABLED
	{
		Camera2D *proxy = memnew(Camera2D);
		proxy->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
		vp->add_child(proxy);
		proxy->make_current();
		slot.proxy = proxy;
	}

	TextureRect *rect = memnew(TextureRect);
	rect->set_name("Overlay" + itos(p_index));
	rect->set_texture(vp->get_texture());
	rect->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	rect->set_stretch_mode(TextureRect::STRETCH_SCALE);
	rect->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	rect->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	composite->add_child(rect);
	slot.rect = rect;

	for (const NodePath &path : ov->get_canvas_layer_paths()) {
		CanvasLayer *cl = Object::cast_to<CanvasLayer>(get_node_or_null(path));
		if (cl) {
			cl->set_custom_viewport(vp);
			slot.layers.push_back(cl->get_instance_id());
		}
	}

	// Keep the composite children in overlay order.
	int pos = 0;
	for (int i = 0; i < slots.size(); i++) {
		if (slots[i].rect) {
			composite->move_child(slots[i].rect, pos++);
		}
	}
	return true;
}

Ref<Environment> CameraStack::_derive_environment(const Ref<Environment> &p_base, bool p_base_lighting) const {
	// The overlay keeps the lighting, fog and tone mapping of the base view, but draws no background of its own and
	// none of the screen effects: those belong to the base view and are not applied to the overlay.
	if (p_base.is_null()) {
		return Ref<Environment>();
	}
	Ref<Environment> env = p_base->duplicate();
	Environment::AmbientSource ambient = p_base->get_ambient_source();
	Environment::ReflectionSource reflection = p_base->get_reflection_source();
	switch (p_base->get_background()) {
		case Environment::BG_SKY: {
			if (ambient == Environment::AMBIENT_SOURCE_BG) {
				env->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
			}
			if (reflection == Environment::REFLECTION_SOURCE_BG) {
				env->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);
			}
		} break;
		case Environment::BG_COLOR:
		case Environment::BG_CLEAR_COLOR: {
			if (ambient == Environment::AMBIENT_SOURCE_BG) {
				Color c = p_base->get_background() == Environment::BG_COLOR ? p_base->get_bg_color() : RenderingServer::get_singleton()->get_default_clear_color();
				env->set_ambient_source(Environment::AMBIENT_SOURCE_COLOR);
				env->set_ambient_light_color(c);
			}
			if (reflection == Environment::REFLECTION_SOURCE_BG) {
				env->set_reflection_source(Environment::REFLECTION_SOURCE_DISABLED);
			}
		} break;
		default: {
			if (ambient == Environment::AMBIENT_SOURCE_BG) {
				env->set_ambient_source(Environment::AMBIENT_SOURCE_DISABLED);
			}
			if (reflection == Environment::REFLECTION_SOURCE_BG) {
				env->set_reflection_source(Environment::REFLECTION_SOURCE_DISABLED);
			}
		} break;
	}
	// The clear colour of a transparent viewport is fully transparent, so the overlay draws nothing of its own behind its objects.
	// Not Environment::BG_CANVAS: the viewport only clears its target before the 3D pass for the environment of its scenario, not for
	// the environment of a camera, so a camera environment with BG_CANVAS copies whatever the target held (stale or uninitialised
	// memory on real GPUs).
	env->set_background(Environment::BG_CLEAR_COLOR);
	if (!p_base_lighting) {
		// Only the overlay's own lights: no sky for ambient light or reflections, so the sky is not set up for this view at all.
		env->set_ambient_source(Environment::AMBIENT_SOURCE_DISABLED);
		env->set_reflection_source(Environment::REFLECTION_SOURCE_DISABLED);
	}
	env->set_glow_enabled(false);
	env->set_adjustment_enabled(false);
	env->set_ssr_enabled(false);
	env->set_ssao_enabled(false);
	env->set_ssil_enabled(false);
	env->set_sdfgi_enabled(false);
	env->set_volumetric_fog_enabled(false);
	return env;
}

void CameraStack::_sync_slot(int p_index, Viewport *p_base, const Vector2i &p_pixels, const Size2i &p_content) {
	Slot &slot = slots.write[p_index];
	Ref<CameraOverlay> ov = overlays[p_index];
	Node *src = Object::cast_to<Node>(ObjectDB::get_instance(slot.source));
	bool alive = ov.is_valid() && ov->is_enabled() && src && src->is_inside_tree();
#ifndef _3D_DISABLED
	Camera3D *src3 = Object::cast_to<Camera3D>(src);
	const bool src3_visible = src3 && src3->is_visible_in_tree();
	const bool src_is_3d = src3 != nullptr;
#else
	const bool src3_visible = false;
	const bool src_is_3d = false;
#endif // _3D_DISABLED
	Camera2D *src2 = Object::cast_to<Camera2D>(src);
	bool visible = (slot.is_3d && src3_visible) || (!slot.is_3d && src2 && src2->is_visible_in_tree());
	if (alive) {
		alive = (slot.is_3d && src_is_3d) || (!slot.is_3d && src2);
	}
	const bool has_canvases = !ov->get_canvas_layer_paths().is_empty();
	const bool suspend = !visible || !_base_camera_is_current();
	if (alive && suspend && !has_canvases) {
		alive = false;
	}
	if (alive && ov->get_camera() != NodePath() && get_node_or_null(ov->get_camera()) != src) {
		alive = false; // The overlay now points at another camera: build it again.
	}
	if (alive) {
		// Things that need a new viewport when they change.
#ifndef _3D_DISABLED
		if (slot.is_3d) {
			int want = ov->is_rendering_shadows() ? p_base->get_positional_shadow_atlas_size() : 0;
			alive = slot.viewport->get_positional_shadow_atlas_size() == want;
			if (alive && slot.shares_world_2d != ov->is_drawing_canvas_items()) {
				alive = false;
			}
		}
#endif // _3D_DISABLED
		Vector<ObjectID> want_layers;
		for (const NodePath &path : ov->get_canvas_layer_paths()) {
			CanvasLayer *cl = Object::cast_to<CanvasLayer>(get_node_or_null(path));
			if (cl) {
				want_layers.push_back(cl->get_instance_id());
			}
		}
		if (want_layers != slot.layers) {
			alive = false;
		}
	}
	if (!alive) {
		_free_slot(p_index);
		return;
	}

	SubViewport *vp = slot.viewport;
	if (suspend != slot.suspended) {
		slot.suspended = suspend;
		vp->set_update_mode(suspend ? SubViewport::UPDATE_DISABLED : SubViewport::UPDATE_ALWAYS);
		slot.rect->set_visible(!suspend);
	}
	if (suspend) {
		return;
	}
	if (vp->get_size() != p_pixels) {
		vp->set_size(p_pixels);
	}
	if (p_pixels == Vector2i(p_content)) {
		vp->set_size_2d_override(Size2i());
		vp->set_size_2d_override_stretch(false);
	} else {
		vp->set_size_2d_override(Size2i(p_content));
		vp->set_size_2d_override_stretch(true);
	}
	slot.rect->set_position(Vector2());
	slot.rect->set_size(p_content);
	if (slot.rect->get_material() != ov->get_material()) {
		slot.rect->set_material(ov->get_material());
	}

	// The overlay renders with the quality settings of the base view.
	vp->set_default_canvas_item_texture_filter(p_base->get_default_canvas_item_texture_filter());
#ifndef _3D_DISABLED
	if (slot.is_3d) {
		vp->set_msaa_3d(ov->get_msaa_3d() < 0 ? p_base->get_msaa_3d() : (Viewport::MSAA)ov->get_msaa_3d());
		vp->set_screen_space_aa(p_base->get_screen_space_aa());
		// Temporal anti-aliasing and the upscalers (FSR, FSR 2/3, DLSS, MetalFX, plugins) write an opaque picture: the overlay would cover the
		// whole base view. The overlay never uses them; with an upscaler on the base it renders at full resolution (bilinear and
		// nearest scaling keep the alpha channel and are inherited).
		vp->set_use_taa(false);
		const Viewport::Scaling3DMode base_mode = p_base->get_scaling_3d_mode();
		if (base_mode == Viewport::SCALING_3D_MODE_BILINEAR || base_mode == Viewport::SCALING_3D_MODE_NEAREST) {
			vp->set_scaling_3d_mode(base_mode);
			vp->set_scaling_3d_scale(p_base->get_scaling_3d_scale());
		} else {
			vp->set_scaling_3d_mode(Viewport::SCALING_3D_MODE_BILINEAR);
			vp->set_scaling_3d_scale(1.0);
		}
		vp->set_use_debanding(p_base->is_using_debanding());
		vp->set_use_occlusion_culling(p_base->is_using_occlusion_culling());
		vp->set_mesh_lod_threshold(p_base->get_mesh_lod_threshold());

		Camera3D *proxy = Object::cast_to<Camera3D>(slot.proxy);
		proxy->set_global_transform(src3->get_global_transform());
		if (proxy->get_projection() != src3->get_projection()) {
			proxy->set_projection(src3->get_projection());
		}
		if (src3->get_projection() == Camera3D::PROJECTION_PERSPECTIVE) {
			if (proxy->get_fov() != src3->get_fov() || proxy->get_near() != src3->get_near() || proxy->get_far() != src3->get_far()) {
				proxy->set_perspective(src3->get_fov(), src3->get_near(), src3->get_far());
			}
		} else if (src3->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
			if (proxy->get_size() != src3->get_size() || proxy->get_near() != src3->get_near() || proxy->get_far() != src3->get_far()) {
				proxy->set_orthogonal(src3->get_size(), src3->get_near(), src3->get_far());
			}
		} else {
			proxy->set_frustum(src3->get_size(), src3->get_frustum_offset(), src3->get_near(), src3->get_far());
		}
		proxy->set_cull_mask(src3->get_cull_mask());
		proxy->set_h_offset(src3->get_h_offset());
		proxy->set_v_offset(src3->get_v_offset());
		proxy->set_keep_aspect_mode(src3->get_keep_aspect_mode());
		proxy->set_compositor(src3->get_compositor());

		if (slot.shares_world_2d) {
			// The 2D items of the base world as an orthogonal camera at this position and size sees them (no rotation, no perspective).
			vp->set_canvas_cull_mask(ov->get_canvas_cull_mask());
			Transform2D canvas_xform;
			if (src3->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
				const real_t ppu = ov->get_canvas_pixels_per_unit();
				const Vector2 content = Vector2(p_content);
				const real_t span = MAX(src3->get_size() * ppu, (real_t)0.0001);
				const real_t scale = (src3->get_keep_aspect_mode() == Camera3D::KEEP_WIDTH ? content.x : content.y) / span;
				const Vector3 pos = src3->get_global_position();
				const Vector2 center = Vector2(pos.x, -pos.y) * ppu;
				canvas_xform = Transform2D(Vector2(scale, 0), Vector2(0, scale), content * 0.5 - center * scale);
			}
			vp->set_canvas_transform(canvas_xform);
		}

		Ref<Environment> env = src3->get_environment();
		Ref<CameraAttributes> attr = src3->get_attributes();
		if (env.is_null() || attr.is_null()) {
			Node *base_cam = _get_base_camera();
			Camera3D *base3 = Object::cast_to<Camera3D>(base_cam);
			Ref<Environment> base_env = base3 ? base3->get_environment() : Ref<Environment>();
			Ref<CameraAttributes> base_attr = base3 ? base3->get_attributes() : Ref<CameraAttributes>();
			Ref<World3D> world = p_base->find_world_3d();
			if (world.is_valid()) {
				if (base_env.is_null()) {
					base_env = world->get_environment();
				}
				if (base_env.is_null()) {
					base_env = world->get_fallback_environment();
				}
				if (base_attr.is_null()) {
					base_attr = world->get_camera_attributes();
				}
			}
			if (env.is_null()) {
				ObjectID from = base_env.is_valid() ? base_env->get_instance_id() : ObjectID();
				if (slot.derived_from != from || slot.derived_base_lighting != ov->is_using_base_lighting() || (slot.derived_environment.is_valid() && Engine::get_singleton()->get_frames_drawn() % ENV_REFRESH_FRAMES == 0)) {
					slot.derived_environment = _derive_environment(base_env, ov->is_using_base_lighting());
					slot.derived_base_lighting = ov->is_using_base_lighting();
					slot.derived_from = from;
				}
				env = slot.derived_environment;
			}
			if (attr.is_null() && base_attr.is_valid()) {
				// Same exposure as the base view, without depth of field and without its own auto exposure.
				attr = base_attr;
			}
		}
		if (proxy->get_environment() != env) {
			proxy->set_environment(env);
		}
		if (proxy->get_attributes() != attr) {
			proxy->set_attributes(attr);
		}
	} else
#endif // _3D_DISABLED
	{
		vp->set_msaa_2d(p_base->get_msaa_2d());
		vp->set_use_hdr_2d(p_base->is_using_hdr_2d());
		vp->set_snap_2d_transforms_to_pixel(p_base->is_snap_2d_transforms_to_pixel_enabled());
		vp->set_snap_2d_vertices_to_pixel(p_base->is_snap_2d_vertices_to_pixel_enabled());
		vp->set_canvas_cull_mask(ov->get_canvas_cull_mask());

		Camera2D *proxy = Object::cast_to<Camera2D>(slot.proxy);
		proxy->set_anchor_mode(src2->get_anchor_mode());
		proxy->set_ignore_rotation(src2->is_ignoring_rotation());
		proxy->set_offset(src2->get_offset());
		proxy->set_zoom(src2->get_zoom());
		proxy->set_global_position(src2->get_global_position());
		proxy->set_global_rotation(src2->get_global_rotation());
	}
}

void CameraStack::_sync() {
	Viewport *base = _get_base_viewport();
	if (!base || slots.size() != overlays.size()) {
		return;
	}
	Vector2 content = base->get_visible_rect().size.maxf(1);
	Vector2 stretch = base->get_stretch_transform().get_scale().abs();
	Vector2i pixels = Vector2i(Math::round(content.x * stretch.x), Math::round(content.y * stretch.y)).max(Vector2i(1, 1));

	// An overlay camera must not take over the base view.
	Node *base_cam = _get_base_camera();
	for (int i = 0; i < slots.size(); i++) {
		Ref<CameraOverlay> ov = overlays[i];
		if (ov.is_null()) {
			continue;
		}
		Node *src = get_node_or_null(ov->get_camera());
		if (src && src != base_cam) {
#ifndef _3D_DISABLED
			if (Camera3D *c3 = Object::cast_to<Camera3D>(src)) {
				if (c3->is_current()) {
					c3->clear_current(false);
					if (Camera3D *b3 = Object::cast_to<Camera3D>(base_cam)) {
						if (!b3->is_current()) {
							b3->make_current();
						}
					}
				}
			} else
#endif // _3D_DISABLED
			if (Camera2D *c2 = Object::cast_to<Camera2D>(src)) {
				if (c2->is_current()) {
					c2->clear_current();
					if (Camera2D *b2 = Object::cast_to<Camera2D>(base_cam)) {
						if (!b2->is_current()) {
							b2->make_current();
						}
					}
				}
			}
		}
	}

	bool any = false;
	for (int i = 0; i < slots.size(); i++) {
		if (!slots[i].viewport) {
			_try_build_slot(i);
		}
		if (slots[i].viewport) {
			_sync_slot(i, base, pixels, Size2i(content));
		}
		if (slots[i].viewport) {
			any = true;
		}
	}
	if (composite) {
		int l = _effective_layer();
		if (composite->get_layer() != l) {
			composite->set_layer(l);
		}
		if (!any) {
			// Nothing is drawn: no viewport, no layer.
			if (composite->get_parent()) {
				composite->get_parent()->remove_child(composite);
			}
			memdelete(composite);
			composite = nullptr;
		}
	}
	// The layers that only an overlay draws stay out of the base view even while the overlay is off.
	_apply_base_mask();
}

void CameraStack::_apply_base_mask() {
	if (base_canvas_cull_mask == 0xFFFFFFFF && !mask_applied) {
		return;
	}
	Viewport *vp = _get_base_viewport();
	if (!vp) {
		return;
	}
	if (!mask_applied) {
		saved_canvas_cull_mask = vp->get_canvas_cull_mask();
		mask_viewport = vp->get_instance_id();
		mask_applied = true;
	}
	vp->set_canvas_cull_mask(base_canvas_cull_mask);
}

void CameraStack::_restore_base_mask() {
	if (!mask_applied) {
		return;
	}
	Viewport *vp = Object::cast_to<Viewport>(ObjectDB::get_instance(mask_viewport));
	if (vp) {
		vp->set_canvas_cull_mask(saved_canvas_cull_mask);
	}
	mask_applied = false;
}

void CameraStack::_overlay_changed() {
	// Properties of an overlay are read again on every frame; nothing to rebuild.
}

void CameraStack::set_overlays(const TypedArray<CameraOverlay> &p_overlays) {
	overlays.clear();
	for (int i = 0; i < p_overlays.size(); i++) {
		overlays.push_back(Ref<CameraOverlay>(p_overlays[i]));
	}
	if (is_inside_tree()) {
		_queue_rebuild();
	}
}

TypedArray<CameraOverlay> CameraStack::get_overlays() const {
	TypedArray<CameraOverlay> ret;
	for (const Ref<CameraOverlay> &ov : overlays) {
		ret.push_back(ov);
	}
	return ret;
}

void CameraStack::set_base_camera(const NodePath &p_camera) {
	base_camera = p_camera;
	update_configuration_warnings();
}

void CameraStack::set_base_canvas_cull_mask(uint32_t p_mask) {
	base_canvas_cull_mask = p_mask;
	if (base_canvas_cull_mask == 0xFFFFFFFF) {
		_restore_base_mask();
	}
	if (is_inside_tree()) {
		_update_connection();
	}
}

void CameraStack::set_auto_layer(bool p_auto) {
	auto_layer = p_auto;
}

void CameraStack::set_layer(int p_layer) {
	layer = p_layer;
}

Ref<CameraOverlay> CameraStack::add_overlay(const NodePath &p_camera, int p_index) {
	Ref<CameraOverlay> ov;
	ov.instantiate();
	ov->set_camera(p_camera);
	if (p_index < 0 || p_index > overlays.size()) {
		overlays.push_back(ov);
	} else {
		overlays.insert(p_index, ov);
	}
	if (is_inside_tree()) {
		_queue_rebuild();
	}
	return ov;
}

void CameraStack::remove_overlay(int p_index) {
	ERR_FAIL_INDEX(p_index, overlays.size());
	overlays.remove_at(p_index);
	if (is_inside_tree()) {
		_queue_rebuild();
	}
}

void CameraStack::clear_overlays() {
	overlays.clear();
	if (is_inside_tree()) {
		_queue_rebuild();
	}
}

Ref<CameraOverlay> CameraStack::get_overlay(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, overlays.size(), Ref<CameraOverlay>());
	return overlays[p_index];
}

int CameraStack::find_overlay(const NodePath &p_camera) const {
	for (int i = 0; i < overlays.size(); i++) {
		if (overlays[i].is_valid() && overlays[i]->get_camera() == p_camera) {
			return i;
		}
	}
	return -1;
}

SubViewport *CameraStack::get_overlay_viewport(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, overlays.size(), nullptr);
	return p_index < slots.size() && !slots[p_index].suspended ? slots[p_index].viewport : nullptr;
}

bool CameraStack::is_overlay_active(int p_index) const {
	return get_overlay_viewport(p_index) != nullptr;
}

Node *CameraStack::get_overlay_camera(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, overlays.size(), nullptr);
	return p_index < slots.size() && !slots[p_index].suspended ? slots[p_index].proxy : nullptr;
}

void CameraStack::apply_culling_masks(int64_t p_base_mask, const PackedInt64Array &p_overlay_masks) {
	const uint32_t base_mask = uint32_t(p_base_mask & 0xFFFFFFFF);
	uint32_t claimed = 0;
	for (int i = 0; i < overlays.size() && i < p_overlay_masks.size(); i++) {
		Ref<CameraOverlay> ov = overlays[i];
		if (ov.is_null() || p_overlay_masks[i] < 0) {
			continue;
		}
		const uint32_t mask = uint32_t(p_overlay_masks[i] & 0xFFFFFFFF);
		Node *cam = get_node_or_null(ov->get_camera());
#ifndef _3D_DISABLED
		if (Object::cast_to<Camera3D>(cam)) {
			const uint32_t only = mask & ~base_mask;
			ov->set_draw_canvas_items(only != 0);
			if (only != 0) {
				ov->set_canvas_cull_mask(only);
				claimed |= only;
			}
		} else
#endif // _3D_DISABLED
		if (Object::cast_to<Camera2D>(cam)) {
			ov->set_canvas_cull_mask(mask);
		}
	}
	Node *base = _get_base_camera();
#ifndef _3D_DISABLED
	if (Object::cast_to<Camera3D>(base)) {
		set_base_canvas_cull_mask(~claimed);
	} else
#endif // _3D_DISABLED
	if (Object::cast_to<Camera2D>(base)) {
		set_base_canvas_cull_mask(base_mask);
	}
}

static String _debug_rect(const Rect2 &p_rect) {
	return vformat("(%d, %d, %d x %d)", (int)Math::round(p_rect.position.x), (int)Math::round(p_rect.position.y), (int)Math::round(p_rect.size.x), (int)Math::round(p_rect.size.y));
}

static void _debug_collect_items(Node *p_node, Viewport *p_stop_at, uint32_t p_mask, const Transform2D &p_canvas, Array &r_items, int &r_count, Rect2 &r_union, bool &r_has_union) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (Object::cast_to<Viewport>(child) && child != p_stop_at) {
			continue; // Other viewports (the overlays among them) draw their own items.
		}
		CanvasItem *ci = Object::cast_to<CanvasItem>(child);
		if (ci && (ci->get_visibility_layer() & p_mask) && ci->is_visible_in_tree()) {
			Rect2 local;
			bool has_rect = false;
			if (Control *ct = Object::cast_to<Control>(ci)) {
				local = Rect2(Vector2(), ct->get_size());
				has_rect = ct->get_size() != Vector2();
			} else if (Sprite2D *sp = Object::cast_to<Sprite2D>(ci)) {
				local = sp->get_rect();
				has_rect = sp->get_texture().is_valid();
			}
			if (!has_rect && Object::cast_to<Node2D>(ci)) {
				local = Rect2(Vector2(), Vector2()); // Other 2D nodes: their origin.
				has_rect = true;
			}
			if (has_rect) {
				// Items in a CanvasLayer already carry that layer's transform in get_global_transform_with_canvas().
				const Transform2D to_overlay = (ci->get_canvas_layer_node() ? Transform2D() : p_canvas) * ci->get_global_transform_with_canvas();
				const Rect2 r = to_overlay.xform(local);
				r_count++;
				if (r_items.size() < 12) {
					Dictionary d;
					d["path"] = String(ci->get_path());
					d["class"] = ci->get_class();
					d["layer_mask"] = ci->get_visibility_layer();
					d["rect"] = _debug_rect(r);
					r_items.push_back(d);
				}
				r_union = r_has_union ? r_union.merge(r) : r;
				r_has_union = true;
			}
		}
		_debug_collect_items(child, p_stop_at, p_mask, p_canvas, r_items, r_count, r_union, r_has_union);
	}
}

#ifndef _3D_DISABLED
static void _collect_3d(Node *p_node, Camera3D *p_cam, uint32_t p_mask, Array &r_samples, Dictionary &r_classes, int &r_total, int &r_on_mask, int &r_in_frustum, int &r_lights, int &r_lights_on_mask);
#endif // _3D_DISABLED

Dictionary CameraStack::get_debug_info() const {
	Dictionary info;
	Viewport *base = _get_base_viewport();
	Node *base_cam = _get_base_camera();
	info["inside_tree"] = is_inside_tree();
	info["base_camera"] = base_cam ? String(base_cam->get_path()) : String("(none)");
	info["base_camera_class"] = base_cam ? base_cam->get_class() : String();
	info["base_camera_property_empty"] = base_camera.is_empty();
	info["base_camera_current"] = _base_camera_is_current();
	info["base_canvas_cull_mask"] = base_canvas_cull_mask;
	info["base_viewport_canvas_cull_mask"] = base ? base->get_canvas_cull_mask() : 0;
	info["layer"] = composite ? composite->get_layer() : _effective_layer();
	info["overlay_count"] = overlays.size();
	Array list;
	for (int i = 0; i < overlays.size(); i++) {
		Dictionary d;
		Ref<CameraOverlay> ov = overlays[i];
		d["index"] = i;
		if (ov.is_null()) {
			list.push_back(d);
			continue;
		}
		Node *src = get_node_or_null(ov->get_camera());
		d["camera_path"] = String(ov->get_camera());
		d["enabled"] = ov->is_enabled();
		d["source_found"] = src != nullptr;
		d["draw_canvas_items"] = ov->is_drawing_canvas_items();
		d["canvas_cull_mask"] = ov->get_canvas_cull_mask();
		d["canvas_pixels_per_unit"] = ov->get_canvas_pixels_per_unit();
		if (src) {
			d["source_class"] = src->get_class();
			d["source_path"] = String(src->get_path());
			bool source_visible = Object::cast_to<Camera2D>(src) && Object::cast_to<Camera2D>(src)->is_visible_in_tree();
#ifndef _3D_DISABLED
			source_visible = source_visible || (Object::cast_to<Camera3D>(src) && Object::cast_to<Camera3D>(src)->is_visible_in_tree());
#endif // _3D_DISABLED
			d["source_visible_in_tree"] = source_visible;
#ifndef _3D_DISABLED
			if (Camera3D *c3 = Object::cast_to<Camera3D>(src)) {
				d["source_global_position"] = String(Variant(c3->get_global_position()));
				d["source_projection"] = c3->get_projection() == Camera3D::PROJECTION_ORTHOGONAL ? "orthogonal" : (c3->get_projection() == Camera3D::PROJECTION_PERSPECTIVE ? "perspective" : "frustum");
				d["source_size"] = c3->get_size();
				d["source_near"] = c3->get_near();
				d["source_far"] = c3->get_far();
				d["source_cull_mask"] = c3->get_cull_mask();
				d["source_current"] = c3->is_current();
			}
#endif // _3D_DISABLED
		}
		const bool has_slot = i < slots.size() && slots[i].viewport;
		d["has_viewport"] = has_slot;
		d["layers_configured"] = ov->get_canvas_layer_paths().size();
		if (has_slot) {
			const Slot &slot = slots[i];
			SubViewport *vp = slot.viewport;
			d["active"] = !slot.suspended;
			d["suspended"] = slot.suspended;
			d["suspended_reason"] = slot.suspended ? (_base_camera_is_current() ? String("camera hidden") : String("base camera not current")) : String();
			d["shares_world_2d"] = slot.shares_world_2d;
			d["viewport_size"] = String(Variant(Vector2i(vp->get_size())));
			d["viewport_canvas_cull_mask"] = vp->get_canvas_cull_mask();
			d["viewport_canvas_transform"] = String(Variant(vp->get_canvas_transform()));
			d["texture_rect_visible"] = slot.rect && slot.rect->is_visible();
#ifndef _3D_DISABLED
			if (Camera3D *p3 = Object::cast_to<Camera3D>(slot.proxy)) {
				d["mirror_origin"] = String(Variant(p3->get_global_position()));
				d["mirror_projection"] = p3->get_projection() == Camera3D::PROJECTION_ORTHOGONAL ? "orthogonal" : "perspective";
				d["mirror_size"] = p3->get_size();
				d["mirror_cull_mask"] = p3->get_cull_mask();
			} else
#endif // _3D_DISABLED
			if (Camera2D *p2 = Object::cast_to<Camera2D>(slot.proxy)) {
				d["mirror_position"] = String(Variant(p2->get_global_position()));
				d["mirror_zoom"] = String(Variant(p2->get_zoom()));
			}
#ifndef _3D_DISABLED
			if (slot.is_3d && base) {
				// Does the overlay see the 3D world of the base view, with the same layers, and what is in front of its camera?
				d["world_3d_shared"] = vp->find_world_3d() == base->find_world_3d();
				d["own_world_3d"] = vp->is_using_own_world_3d();
				d["disable_3d"] = vp->is_3d_disabled();
				Camera3D *cam3 = Object::cast_to<Camera3D>(slot.proxy);
				const uint32_t cull = cam3 ? cam3->get_cull_mask() : 0;
				d["mirror_cull_mask_bits"] = cull;
				Array samples;
				Dictionary classes;
				int total = 0, on_mask = 0, in_frustum = 0, lights = 0, lights_on_mask = 0;
				_collect_3d(base, cam3, cull, samples, classes, total, on_mask, in_frustum, lights, lights_on_mask);
				d["visual_instances_total"] = total;
				d["visual_instances_by_class"] = classes;
				d["visual_instances_on_cull_mask"] = on_mask;
				d["visual_instances_in_frustum"] = in_frustum;
				d["visual_instances_sample"] = samples;
				d["lights_visible"] = lights;
				d["lights_on_cull_mask"] = lights_on_mask;
				Ref<World3D> w3 = vp->find_world_3d();
				d["environment_set"] = w3.is_valid() && w3->get_environment().is_valid();
			}
#endif // _3D_DISABLED
			Array layers;
			for (const ObjectID &id : slot.layers) {
				CanvasLayer *cl = Object::cast_to<CanvasLayer>(ObjectDB::get_instance(id));
				if (!cl) {
					continue;
				}
				Dictionary l;
				l["path"] = String(cl->get_path());
				l["layer"] = cl->get_layer();
				l["visible"] = cl->is_visible();
				l["offset"] = String(Variant(cl->get_offset()));
				l["scale"] = String(Variant(cl->get_scale()));
				l["custom_viewport_is_overlay"] = cl->get_custom_viewport() == vp;
				layers.push_back(l);
			}
			d["layers_handed_over"] = layers;
			// Visible 2D items this overlay would draw from the shared world, and the items in its canvases, in overlay coordinates.
			if (base && (slot.shares_world_2d)) {
				Array items;
				int count = 0;
				Rect2 uni;
				bool has_uni = false;
				_debug_collect_items(base, nullptr, vp->get_canvas_cull_mask(), vp->get_canvas_transform(), items, count, uni, has_uni);
				d["world_items_matching"] = count;
				d["world_items"] = items;
				d["world_items_union_rect"] = has_uni ? _debug_rect(uni) : String("(none)");
				d["view_rect"] = _debug_rect(Rect2(Vector2(), Vector2(vp->get_size_2d_override() != Size2i() ? vp->get_size_2d_override() : vp->get_size())));
			}
			Array items;
			int count = 0;
			Rect2 uni;
			bool has_uni = false;
			for (const ObjectID &id : slot.layers) {
				if (CanvasLayer *cl = Object::cast_to<CanvasLayer>(ObjectDB::get_instance(id))) {
					_debug_collect_items(cl, nullptr, 0xFFFFFFFF, Transform2D(), items, count, uni, has_uni);
				}
			}
			d["canvas_items"] = count;
			d["canvas_items_sample"] = items;
			d["canvas_items_union_rect"] = has_uni ? _debug_rect(uni) : String("(none)");
		}
		list.push_back(d);
	}
	info["overlays"] = list;
	return info;
}

#ifndef _3D_DISABLED
// Where a 3D node is seen from the overlay's camera: layers against the camera's cull mask, the bounding box in camera space
// (x right, y up, depth in front of the camera) and whether any of it is inside the view volume.
static Dictionary _describe_visual(VisualInstance3D *p_vi, Camera3D *p_cam, uint32_t p_cull_mask) {
	Dictionary d;
	d["layers"] = p_vi->get_layer_mask();
	d["layer_in_cull_mask"] = (p_vi->get_layer_mask() & p_cull_mask) != 0;
	d["visible_in_tree"] = p_vi->is_visible_in_tree();
	if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(p_vi)) {
		d["mesh"] = mi->get_mesh().is_valid();
		d["surfaces"] = mi->get_mesh().is_valid() ? mi->get_mesh()->get_surface_count() : 0;
		d["skeleton"] = mi->get_skeleton_path() != NodePath() ? String(mi->get_skeleton_path()) : String();
	}
	const AABB local = p_vi->get_aabb();
	d["aabb_local"] = String(Variant(local));
	d["global_position"] = String(Variant(p_vi->get_global_position()));
	if (p_cam && p_cam->is_inside_tree()) {
		const Transform3D to_cam = p_cam->get_global_transform().affine_inverse() * p_vi->get_global_transform();
		const AABB in_cam = to_cam.xform(local);
		d["aabb_camera_space"] = String(Variant(in_cam)); // z is negative in front of the camera.
		d["depth_from"] = -(in_cam.position.z + in_cam.size.z);
		d["depth_to"] = -in_cam.position.z;
		bool inside = true;
		const Vector<Plane> planes = p_cam->get_frustum();
		const AABB global = p_vi->get_global_transform().xform(local);
		for (const Plane &plane : planes) {
			// The planes of Camera3D::get_frustum() face outward: a box is outside when all its corners are in front of one plane.
			bool all_in_front = true;
			for (int i = 0; i < 8; i++) {
				if (plane.distance_to(global.get_endpoint(i)) <= 0) {
					all_in_front = false;
					break;
				}
			}
			if (all_in_front) {
				inside = false;
				break;
			}
		}
		d["in_frustum"] = inside;
	}
	return d;
}

static void _collect_3d(Node *p_node, Camera3D *p_cam, uint32_t p_mask, Array &r_samples, Dictionary &r_classes, int &r_total, int &r_on_mask, int &r_in_frustum, int &r_lights, int &r_lights_on_mask) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (Object::cast_to<Viewport>(child)) {
			continue;
		}
		if (Light3D *light = Object::cast_to<Light3D>(child)) {
			if (light->is_visible_in_tree()) {
				r_lights++;
				if (light->get_cull_mask() & p_mask) {
					r_lights_on_mask++;
				}
			}
		}
		if (VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(child)) {
			if (!Object::cast_to<Light3D>(child)) {
				r_total++;
				const String cls = vi->get_class();
				r_classes[cls] = int(r_classes.get(cls, 0)) + 1;
				if (vi->is_visible_in_tree() && (vi->get_layer_mask() & p_mask)) {
					r_on_mask++;
					Dictionary d = _describe_visual(vi, p_cam, p_mask);
					if (bool(d.get("in_frustum", false))) {
						r_in_frustum++;
					}
					if (r_samples.size() < 12) {
						d["path"] = String(vi->get_path());
						d["class"] = cls;
						r_samples.push_back(d);
					}
				}
			}
		}
		_collect_3d(child, p_cam, p_mask, r_samples, r_classes, r_total, r_on_mask, r_in_frustum, r_lights, r_lights_on_mask);
	}
}
#endif // _3D_DISABLED

static void _report_nodes(Node *p_node, Viewport *p_overlay, Camera3D *p_cam, uint32_t p_cull_3d, uint32_t p_mask, const Transform2D &p_canvas, Array &r_out, int p_max) {
	if (r_out.size() >= p_max) {
		return;
	}
	Dictionary d;
	d["path"] = String(p_node->get_path());
	d["class"] = p_node->get_class();
	CanvasItem *ci = Object::cast_to<CanvasItem>(p_node);
#ifndef _3D_DISABLED
	if (VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(p_node)) {
		if (!Object::cast_to<Light3D>(p_node)) {
			d.merge(_describe_visual(vi, p_cam, p_cull_3d));
		}
	}
#endif // _3D_DISABLED
	bool has_canvas_child = false;
	for (int i = 0; i < p_node->get_child_count() && !has_canvas_child; i++) {
		has_canvas_child = Object::cast_to<CanvasItem>(p_node->get_child(i)) != nullptr;
	}
#ifndef _3D_DISABLED
	if (Object::cast_to<Node3D>(p_node) && has_canvas_child) {
		d["note"] = "Node3D: a CanvasItem below it has no canvas parent (it lands on the root canvas of its viewport, not on a CanvasLayer above the Node3D)";
	}
#endif // _3D_DISABLED
	if (CanvasLayer *cl = Object::cast_to<CanvasLayer>(p_node)) {
		d["canvas_layer"] = cl->get_layer();
		d["visible"] = cl->is_visible();
		d["custom_viewport_is_overlay"] = cl->get_custom_viewport() == p_overlay;
		d["custom_viewport"] = cl->get_custom_viewport() ? String(cl->get_custom_viewport()->get_path()) : String("(none)");
	}
	if (ci) {
		d["visible_in_tree"] = ci->is_visible_in_tree();
		d["visible"] = ci->is_visible();
		d["visibility_layer"] = ci->get_visibility_layer();
		// Alpha that reaches the screen: own modulate and self modulate, and the modulate of every parent canvas item.
		float alpha = ci->get_self_modulate().a * ci->get_modulate().a;
		bool parent_is_canvas_item = false;
		String culled_by;
		if (!(ci->get_visibility_layer() & p_mask)) {
			culled_by = String(ci->get_path());
		}
		for (Node *p = ci->get_parent(); p; p = p->get_parent()) {
			CanvasItem *pc = Object::cast_to<CanvasItem>(p);
			if (!pc) {
				break;
			}
			if (p == ci->get_parent()) {
				parent_is_canvas_item = true;
			}
			alpha *= pc->get_modulate().a;
			if (culled_by.is_empty() && !(pc->get_visibility_layer() & p_mask)) {
				culled_by = String(pc->get_path()) + " (parent)";
			}
		}
		d["effective_alpha"] = alpha;
		d["parent_is_canvas_item"] = parent_is_canvas_item;
		d["culled_by_overlay_mask"] = culled_by.is_empty() ? String("(no)") : culled_by;
		CanvasLayer *layer = ci->get_canvas_layer_node();
		d["canvas_layer_node"] = layer ? String(layer->get_path()) : String("(root canvas)");
		d["attached_to_overlay_viewport"] = layer ? layer->get_custom_viewport() == p_overlay : false;
		Rect2 local;
		bool has_rect = false;
		bool has_texture = false;
		if (Control *ct = Object::cast_to<Control>(ci)) {
			local = Rect2(Vector2(), ct->get_size());
			has_rect = true;
			if (TextureRect *tr = Object::cast_to<TextureRect>(ct)) {
				has_texture = tr->get_texture().is_valid();
			} else if (NinePatchRect *np = Object::cast_to<NinePatchRect>(ct)) {
				has_texture = np->get_texture().is_valid();
			}
		} else if (Sprite2D *sp = Object::cast_to<Sprite2D>(ci)) {
			local = sp->get_rect();
			has_rect = true;
			has_texture = sp->get_texture().is_valid();
		} else if (Polygon2D *pg = Object::cast_to<Polygon2D>(ci)) {
			const Vector<Vector2> pts = pg->get_polygon();
			if (!pts.is_empty()) {
				local = Rect2(pts[0], Vector2());
				for (const Vector2 &pt : pts) {
					local.expand_to(pt);
				}
				has_rect = true;
			}
			has_texture = pg->get_texture().is_valid();
		}
		d["has_texture"] = has_texture;
		if (has_rect) {
			const Transform2D xf = (layer ? Transform2D() : p_canvas) * ci->get_global_transform_with_canvas();
			d["rect_in_overlay"] = _debug_rect(xf.xform(local));
		}
	}
	r_out.push_back(d);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_report_nodes(p_node->get_child(i), p_overlay, p_cam, p_cull_3d, p_mask, p_canvas, r_out, p_max);
	}
}

Array CameraStack::get_subtree_report(Node *p_root, int p_overlay_index, int p_max_nodes) const {
	Array out;
	ERR_FAIL_NULL_V(p_root, out);
	ERR_FAIL_INDEX_V(p_overlay_index, overlays.size(), out);
	if (p_overlay_index >= slots.size() || !slots[p_overlay_index].viewport) {
		return out;
	}
	SubViewport *vp = slots[p_overlay_index].viewport;
#ifndef _3D_DISABLED
	Camera3D *cam3 = Object::cast_to<Camera3D>(slots[p_overlay_index].proxy);
	_report_nodes(p_root, vp, cam3, cam3 ? cam3->get_cull_mask() : 0xFFFFF, vp->get_canvas_cull_mask(), vp->get_canvas_transform(), out, p_max_nodes);
#else
	_report_nodes(p_root, vp, nullptr, 0xFFFFF, vp->get_canvas_cull_mask(), vp->get_canvas_transform(), out, p_max_nodes);
#endif // _3D_DISABLED
	return out;
}

Dictionary CameraStack::get_overlay_image_stats(int p_index, const String &p_save_path) const {
	Dictionary d;
	ERR_FAIL_INDEX_V(p_index, overlays.size(), d);
	if (p_index >= slots.size() || !slots[p_index].viewport) {
		d["error"] = "no viewport";
		return d;
	}
	if (DisplayServer::get_singleton()->get_name() == "headless") {
		d["error"] = "no image (headless run: there is no rendering to read back)";
		return d;
	}
	Ref<Texture2D> tex = slots[p_index].viewport->get_texture();
	Ref<Image> img = tex.is_valid() ? tex->get_image() : Ref<Image>();
	if (img.is_null() || img->is_empty()) {
		d["error"] = "no image (the overlay has not been drawn yet, or no rendering device)";
		return d;
	}
	img->convert(Image::FORMAT_RGBA8);
	const Vector<uint8_t> data = img->get_data();
	const int64_t pixels = int64_t(img->get_width()) * img->get_height();
	int64_t alpha_sum = 0;
	int64_t opaque = 0;
	int64_t touched = 0;
	int min_x = img->get_width(), min_y = img->get_height(), max_x = -1, max_y = -1;
	for (int64_t i = 0; i < pixels; i++) {
		const uint8_t a = data[i * 4 + 3];
		alpha_sum += a;
		if (a > 0) {
			touched++;
			const int x = int(i % img->get_width());
			const int y = int(i / img->get_width());
			min_x = MIN(min_x, x);
			min_y = MIN(min_y, y);
			max_x = MAX(max_x, x);
			max_y = MAX(max_y, y);
		}
		if (a > 127) {
			opaque++;
		}
	}
	d["size"] = String(Variant(Vector2i(img->get_width(), img->get_height())));
	d["average_alpha"] = pixels > 0 ? double(alpha_sum) / double(pixels) / 255.0 : 0.0;
	d["pixels_with_alpha"] = touched;
	d["pixels_opaque"] = opaque;
	d["bounding_box"] = touched > 0 ? vformat("(%d, %d, %d x %d)", min_x, min_y, max_x - min_x + 1, max_y - min_y + 1) : String("(empty)");
	if (!p_save_path.is_empty()) {
		const Error err = img->save_png(p_save_path);
		d["saved"] = err == OK ? ProjectSettings::get_singleton()->globalize_path(p_save_path) : vformat("failed (error %d)", int(err));
	}
	return d;
}

PackedStringArray CameraStack::get_configuration_warnings() const {
	PackedStringArray warnings = Node::get_configuration_warnings();
	if (base_camera.is_empty() && !Object::cast_to<Camera3D>(get_parent()) && !Object::cast_to<Camera2D>(get_parent())) {
		warnings.push_back(RTR("A CameraStack belongs under the base camera (a Camera2D or Camera3D), or needs the Base Camera property."));
	}
	return warnings;
}

void CameraStack::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_overlays", "overlays"), &CameraStack::set_overlays);
	ClassDB::bind_method(D_METHOD("get_overlays"), &CameraStack::get_overlays);
	ClassDB::bind_method(D_METHOD("set_base_camera", "camera"), &CameraStack::set_base_camera);
	ClassDB::bind_method(D_METHOD("get_base_camera"), &CameraStack::get_base_camera);
	ClassDB::bind_method(D_METHOD("set_base_canvas_cull_mask", "mask"), &CameraStack::set_base_canvas_cull_mask);
	ClassDB::bind_method(D_METHOD("get_base_canvas_cull_mask"), &CameraStack::get_base_canvas_cull_mask);
	ClassDB::bind_method(D_METHOD("set_auto_layer", "auto_layer"), &CameraStack::set_auto_layer);
	ClassDB::bind_method(D_METHOD("is_auto_layer"), &CameraStack::is_auto_layer);
	ClassDB::bind_method(D_METHOD("set_layer", "layer"), &CameraStack::set_layer);
	ClassDB::bind_method(D_METHOD("get_layer"), &CameraStack::get_layer);

	ClassDB::bind_method(D_METHOD("add_overlay", "camera", "index"), &CameraStack::add_overlay, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("remove_overlay", "index"), &CameraStack::remove_overlay);
	ClassDB::bind_method(D_METHOD("clear_overlays"), &CameraStack::clear_overlays);
	ClassDB::bind_method(D_METHOD("get_overlay_count"), &CameraStack::get_overlay_count);
	ClassDB::bind_method(D_METHOD("get_overlay", "index"), &CameraStack::get_overlay);
	ClassDB::bind_method(D_METHOD("find_overlay", "camera"), &CameraStack::find_overlay);
	ClassDB::bind_method(D_METHOD("get_overlay_viewport", "index"), &CameraStack::get_overlay_viewport);
	ClassDB::bind_method(D_METHOD("is_overlay_active", "index"), &CameraStack::is_overlay_active);
	ClassDB::bind_method(D_METHOD("get_overlay_camera", "index"), &CameraStack::get_overlay_camera);
	ClassDB::bind_method(D_METHOD("apply_culling_masks", "base_mask", "overlay_masks"), &CameraStack::apply_culling_masks);
	ClassDB::bind_method(D_METHOD("get_debug_info"), &CameraStack::get_debug_info);
	ClassDB::bind_method(D_METHOD("get_subtree_report", "root", "overlay_index", "max_nodes"), &CameraStack::get_subtree_report, DEFVAL(200));
	ClassDB::bind_method(D_METHOD("get_overlay_image_stats", "index", "save_path"), &CameraStack::get_overlay_image_stats, DEFVAL(String()));

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "base_camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera2D,Camera3D"), "set_base_camera", "get_base_camera");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "overlays", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:CameraOverlay", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE)), "set_overlays", "get_overlays");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "base_canvas_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_base_canvas_cull_mask", "get_base_canvas_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_layer"), "set_auto_layer", "is_auto_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer", PROPERTY_HINT_RANGE, "-128,128,1"), "set_layer", "get_layer");
}
