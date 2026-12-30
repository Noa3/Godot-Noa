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
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/2d/camera_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/gui/texture_rect.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/camera_attributes.h"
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
	if (Object::cast_to<Camera3D>(cam) || Object::cast_to<Camera2D>(cam)) {
		return cam;
	}
	return nullptr;
}

bool CameraStack::_base_is_3d() const {
	Node *cam = _get_base_camera();
	if (Object::cast_to<Camera3D>(cam)) {
		return true;
	}
	if (Object::cast_to<Camera2D>(cam)) {
		return false;
	}
	Viewport *vp = _get_base_viewport();
	return vp && vp->get_camera_3d() != nullptr && vp->get_camera_2d() == nullptr;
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
	Camera3D *src3 = Object::cast_to<Camera3D>(src);
	Camera2D *src2 = Object::cast_to<Camera2D>(src);
	if (!src3 && !src2) {
		return false;
	}
	if (src3 && !src3->is_visible_in_tree()) {
		return false;
	}
	if (src2 && !src2->is_visible_in_tree()) {
		return false;
	}

	Slot &slot = slots.write[p_index];
	slot.is_3d = src3 != nullptr;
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
		vp->set_positional_shadow_atlas_size(ov->is_rendering_shadows() ? base->get_positional_shadow_atlas_size() : 0);
	} else {
		vp->set_disable_3d(true);
		vp->set_world_2d(base->find_world_2d());
	}
	add_child(vp, false, INTERNAL_MODE_BACK);
	slot.viewport = vp;

	if (slot.is_3d) {
		Camera3D *proxy = memnew(Camera3D);
		proxy->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
		vp->add_child(proxy);
		proxy->make_current();
		slot.proxy = proxy;
	} else {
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
	Camera3D *src3 = Object::cast_to<Camera3D>(src);
	Camera2D *src2 = Object::cast_to<Camera2D>(src);
	if (alive) {
		alive = (slot.is_3d && src3 && src3->is_visible_in_tree()) || (!slot.is_3d && src2 && src2->is_visible_in_tree());
	}
	if (alive && ov->get_camera() != NodePath() && get_node_or_null(ov->get_camera()) != src) {
		alive = false; // The overlay now points at another camera: build it again.
	}
	if (alive) {
		// Things that need a new viewport when they change.
		if (slot.is_3d) {
			int want = ov->is_rendering_shadows() ? p_base->get_positional_shadow_atlas_size() : 0;
			alive = slot.viewport->get_positional_shadow_atlas_size() == want;
		}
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
	} else {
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
	for (int i = 0; i < slots.size(); i++) {
		Ref<CameraOverlay> ov = overlays[i];
		if (ov.is_null()) {
			continue;
		}
		Node *src = get_node_or_null(ov->get_camera());
		if (src && src != base_cam) {
			if (Camera3D *c3 = Object::cast_to<Camera3D>(src)) {
				if (c3->is_current()) {
					c3->clear_current(false);
					if (Camera3D *b3 = Object::cast_to<Camera3D>(base_cam)) {
						if (!b3->is_current()) {
							b3->make_current();
						}
					}
				}
			} else if (Camera2D *c2 = Object::cast_to<Camera2D>(src)) {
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
	return p_index < slots.size() ? slots[p_index].viewport : nullptr;
}

bool CameraStack::is_overlay_active(int p_index) const {
	return get_overlay_viewport(p_index) != nullptr;
}

Node *CameraStack::get_overlay_camera(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, overlays.size(), nullptr);
	return p_index < slots.size() ? slots[p_index].proxy : nullptr;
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

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "base_camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera2D,Camera3D"), "set_base_camera", "get_base_camera");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "overlays", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:CameraOverlay", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE)), "set_overlays", "get_overlays");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "base_canvas_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_base_canvas_cull_mask", "get_base_canvas_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_layer"), "set_auto_layer", "is_auto_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer", PROPERTY_HINT_RANGE, "-128,128,1"), "set_layer", "get_layer");
}
