/**************************************************************************/
/*  texture_upscale_queue.cpp                                             */
/**************************************************************************/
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

#include "texture_upscale_queue.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/compressed_texture.h"

namespace {

struct ParamInfo {
	BaseMaterial3D::TextureParam param;
	TextureUpscaler::Kind kind;
};

// The maps that gain from more pixels when the camera is close. Height, flow and the like are left alone.
const ParamInfo PARAMS[] = {
	{ BaseMaterial3D::TEXTURE_ALBEDO, TextureUpscaler::KIND_COLOR },
	{ BaseMaterial3D::TEXTURE_EMISSION, TextureUpscaler::KIND_COLOR },
	{ BaseMaterial3D::TEXTURE_NORMAL, TextureUpscaler::KIND_NORMAL },
	{ BaseMaterial3D::TEXTURE_METALLIC, TextureUpscaler::KIND_DATA },
	{ BaseMaterial3D::TEXTURE_ROUGHNESS, TextureUpscaler::KIND_DATA },
	{ BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, TextureUpscaler::KIND_DATA },
};

} // namespace

String TextureUpscaleQueue::_result_key(const String &p_path, TextureUpscaler::Kind p_kind, int p_scale) {
	return vformat("%s|%d|%d", p_path, (int)p_kind, p_scale);
}

// Only textures that come from a file can be loaded again by the upscaler.
bool TextureUpscaleQueue::_is_eligible(const Ref<Texture2D> &p_texture) {
	if (p_texture.is_null()) {
		return false;
	}
	const String path = p_texture->get_path();
	if (!(path.begins_with("res://") || path.begins_with("user://")) || path.contains("::")) {
		return false;
	}
	if (!(p_texture->is_class("ImageTexture") || p_texture->is_class("CompressedTexture2D"))) {
		return false;
	}
	const Size2 size = p_texture->get_size();
	return size.x >= 4 && size.y >= 4;
}

// Textures of a game exported at a lower resolution report their original size but hold fewer pixels (see
// docs/godot-noa/TEXTURE_SCALE.md). The pixels that are really stored decide how sharp the texture is, and they are in
// the header of the imported file: after the 36 byte header come the data format (4 bytes) and the width and height
// (two 16-bit numbers).
Size2 TextureUpscaleQueue::_get_stored_size(const Ref<Texture2D> &p_texture) {
	const Size2 reported = p_texture->get_size();
	const CompressedTexture2D *compressed = Object::cast_to<CompressedTexture2D>(p_texture.ptr());
	if (!compressed) {
		return reported;
	}
	Ref<FileAccess> file = FileAccess::open(compressed->get_load_path(), FileAccess::READ);
	if (file.is_null() || file->get_length() < 44) {
		return reported;
	}
	uint8_t magic[4];
	file->get_buffer(magic, 4);
	if (magic[0] != 'G' || magic[1] != 'S' || magic[2] != 'T' || magic[3] != '2') {
		return reported;
	}
	file->seek(40);
	const uint32_t width = file->get_16();
	const uint32_t height = file->get_16();
	if (width >= 4 && height >= 4 && width <= reported.x && height <= reported.y) {
		return Size2(width, height);
	}
	return reported;
}

// The planes of Camera3D::get_frustum() face outwards.
bool TextureUpscaleQueue::_aabb_in_frustum(const AABB &p_aabb, const Vector<Plane> &p_frustum) {
	for (const Plane &plane : p_frustum) {
		if (plane.distance_to(p_aabb.get_support(-plane.normal)) > 0.0f) {
			return false;
		}
	}
	return true;
}

bool TextureUpscaleQueue::_get_camera_info(CameraInfo &r_info) const {
	Viewport *viewport = get_viewport();
	if (!viewport) {
		return false;
	}
	Camera3D *camera = viewport->get_camera_3d();
	if (!camera) {
		return false;
	}
	const Size2 view = viewport->get_visible_rect().size;
	if (view.x < 1 || view.y < 1) {
		return false;
	}
	r_info.position = camera->get_global_transform().origin;
	r_info.frustum = camera->get_frustum();
	if (camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
		r_info.orthogonal = true;
		const float size = MAX(camera->get_size(), 0.0001f);
		// The size is the height with KEEP_HEIGHT and the width with KEEP_WIDTH.
		r_info.pixels_per_unit_ortho = (camera->get_keep_aspect_mode() == Camera3D::KEEP_HEIGHT ? view.y : view.x) / size;
	} else {
		float tan_half = Math::tan(Math::deg_to_rad(camera->get_fov()) * 0.5f);
		if (camera->get_keep_aspect_mode() == Camera3D::KEEP_WIDTH) {
			tan_half /= view.x / view.y; // The field of view is the horizontal one; make it the vertical one.
		}
		r_info.pixels_per_unit_at_one = view.y / (2.0f * MAX(tan_half, 0.0001f));
	}
	return true;
}

TextureUpscaleQueue::Slot *TextureUpscaleQueue::_find_or_create_slot(BaseMaterial3D *p_material, BaseMaterial3D::TextureParam p_param, TextureUpscaler::Kind p_kind) {
	Ref<Texture2D> texture = p_material->get_texture(p_param);
	if (texture.is_null()) {
		return nullptr;
	}
	LocalVector<Slot> &list = slots[p_material->get_instance_id()];
	for (uint32_t i = 0; i < list.size(); i++) {
		Slot &slot = list[i];
		if (slot.param != p_param) {
			continue;
		}
		if (texture == slot.original || texture == slot.applied) {
			return &slot;
		}
		// Someone else changed the texture: forget what we knew about it.
		if (slot.applied.is_valid()) {
			slot.applied.unref();
		}
		list.remove_at(i);
		break;
	}
	if (!_is_eligible(texture) || failed_paths.has(texture->get_path())) {
		return nullptr;
	}
	Slot slot;
	slot.material = p_material->get_instance_id();
	slot.param = p_param;
	slot.original = texture;
	slot.path = texture->get_path();
	slot.kind = p_kind;
	slot.size = _get_stored_size(texture);
	slot.last_needed = clock;
	list.push_back(slot);
	return &list[list.size() - 1];
}

void TextureUpscaleQueue::_visit_instance(MeshInstance3D *p_instance, const CameraInfo &p_camera) {
	if (p_instance->get_mesh().is_null() || !p_instance->is_visible_in_tree()) {
		return;
	}
	const AABB box = p_instance->get_global_transform().xform(p_instance->get_aabb());
	if (!_aabb_in_frustum(box, p_camera.frustum)) {
		return;
	}
	// Screen pixels per world unit at the nearest point of the box.
	float pixels_per_unit = p_camera.pixels_per_unit_ortho;
	if (!p_camera.orthogonal) {
		const Vector3 nearest = p_camera.position.clamp(box.position, box.position + box.size);
		const float distance = MAX(0.05f, p_camera.position.distance_to(nearest));
		pixels_per_unit = p_camera.pixels_per_unit_at_one / distance;
	}
	const float extent = MAX(0.0001f, box.get_longest_axis_size());

	const int surfaces = p_instance->get_mesh()->get_surface_count();
	for (int s = 0; s < surfaces; s++) {
		BaseMaterial3D *material = Object::cast_to<BaseMaterial3D>(p_instance->get_active_material(s).ptr());
		if (!material) {
			continue;
		}
		const Vector3 uv_scale = material->get_uv1_scale();
		const bool triplanar = material->get_flag(BaseMaterial3D::FLAG_UV1_USE_TRIPLANAR) || material->get_flag(BaseMaterial3D::FLAG_UV1_USE_WORLD_TRIPLANAR);
		const float tiling = MAX(Math::abs(uv_scale.x), Math::abs(uv_scale.y));
		for (const ParamInfo &info : PARAMS) {
			Slot *slot = _find_or_create_slot(material, info.param, info.kind);
			if (!slot) {
				continue;
			}
			const float texels = MAX(slot->size.x, slot->size.y);
			// Texels per world unit: a triplanar texture repeats every unit, other textures cover the mesh once.
			const float density = triplanar ? texels * MAX(tiling, Math::abs(uv_scale.z)) : texels * tiling / extent;
			slot->magnification = MAX(slot->magnification, pixels_per_unit / MAX(density, 0.0001f));
		}
	}
}

void TextureUpscaleQueue::_collect(const CameraInfo &p_camera) {
	Node *root = scan_root.is_empty() ? get_parent() : get_node_or_null(scan_root);
	if (!root && is_inside_tree()) {
		root = get_tree()->get_root();
	}
	if (!root) {
		return;
	}
	LocalVector<Node *> stack;
	stack.push_back(root);
	while (!stack.is_empty()) {
		Node *node = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		if (node == this) {
			continue;
		}
		if (MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(node)) {
			_visit_instance(instance, p_camera);
		}
		for (int i = 0; i < node->get_child_count(false); i++) {
			stack.push_back(node->get_child(i, false));
		}
	}
}

// The scale a slot needs now, from how much its texture is blown up on screen.
int TextureUpscaleQueue::_scale_for(const Slot &p_slot) const {
	int allowed = max_scale;
	const int largest = (int)MAX(p_slot.size.x, p_slot.size.y);
	while (allowed > 1 && largest * allowed > upscaler->get_max_size()) {
		allowed /= 2;
	}
	if (allowed >= 4 && p_slot.magnification >= upscale_threshold * 2.0f) {
		return 4;
	}
	if (allowed >= 2 && p_slot.magnification >= upscale_threshold) {
		return 2;
	}
	return 1;
}

// How blown up a texture of this scale must still be to keep it (a little less than it took to get it).
float TextureUpscaleQueue::_hold_threshold(int p_scale) const {
	return upscale_threshold * (p_scale / 2) * 0.75f;
}

void TextureUpscaleQueue::_apply(Slot &r_slot, BaseMaterial3D *p_material, int p_scale, const Ref<Texture2D> &p_texture) {
	r_slot.current_scale = p_scale;
	r_slot.applied = p_texture;
	p_material->set_texture(r_slot.param, p_texture);
	emit_signal("texture_upscaled", r_slot.path, p_scale);
}

void TextureUpscaleQueue::_restore(Slot &r_slot, BaseMaterial3D *p_material) {
	if (r_slot.applied.is_valid() && p_material->get_texture(r_slot.param) == r_slot.applied) {
		p_material->set_texture(r_slot.param, r_slot.original);
	}
	r_slot.applied.unref();
	r_slot.current_scale = 1;
	emit_signal("texture_released", r_slot.path);
}

void TextureUpscaleQueue::_update_targets() {
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		BaseMaterial3D *material = ObjectDB::get_instance<BaseMaterial3D>(entry.key);
		for (Slot &slot : entry.value) {
			if (!material) {
				break;
			}
			const int needed = _scale_for(slot);
			if (needed >= slot.current_scale) {
				slot.target_scale = needed;
				if (needed > 1) {
					slot.last_needed = clock;
					if (slot.current_scale > 1) {
						last_use_msec = OS::get_singleton()->get_ticks_msec();
					}
				}
			} else if (slot.magnification >= _hold_threshold(slot.current_scale)) {
				slot.target_scale = slot.current_scale;
				slot.last_needed = clock;
				last_use_msec = OS::get_singleton()->get_ticks_msec();
			} else if (clock - slot.last_needed >= release_delay) {
				slot.target_scale = needed;
			} else {
				slot.target_scale = slot.current_scale;
			}

			if (slot.target_scale == slot.current_scale) {
				continue;
			}
			if (slot.target_scale == 1) {
				_restore(slot, material);
				continue;
			}
			const Result *result = results.getptr(_result_key(slot.path, slot.kind, slot.target_scale));
			if (result) {
				_apply(slot, material, slot.target_scale, result->texture);
			}
		}
	}
}

void TextureUpscaleQueue::_count_users() {
	for (KeyValue<String, Result> &entry : results) {
		entry.value.users = 0;
		entry.value.magnification = 0.0f;
	}
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		for (const Slot &slot : entry.value) {
			if (slot.current_scale > 1) {
				Result *result = results.getptr(_result_key(slot.path, slot.kind, slot.current_scale));
				if (result) {
					result->users++;
					result->magnification = MAX(result->magnification, slot.magnification);
				}
			}
		}
	}
	// A result nobody uses is given back. The disk cache makes the next one quick.
	LocalVector<String> unused;
	for (const KeyValue<String, Result> &entry : results) {
		if (entry.value.users == 0) {
			unused.push_back(entry.key);
		}
	}
	for (const String &key : unused) {
		results.erase(key);
	}
}

int64_t TextureUpscaleQueue::_estimate_bytes(const Size2 &p_size, int p_scale) const {
	// Pessimistic for block compression (one byte a pixel), plus a third for the mipmaps.
	const double per_pixel = upscaler->get_compress() ? 1.0 : 4.0;
	return (int64_t)((double)p_size.x * p_scale * p_size.y * p_scale * per_pixel * 4.0 / 3.0);
}

// Memory accounting. Three cases: the node's own budget_mb; else a shared budget (godot_noa/memory/budget/vram_mb), of
// which the queue may use what the other consumers leave of the half that consumers are always guaranteed; else the
// streaming setting (512 MB if there is none).
int64_t TextureUpscaleQueue::_get_budget_bytes() const {
	if (memory_budget_mb > 0) {
		return (int64_t)memory_budget_mb * 1024 * 1024;
	}
	const int64_t shared = (int64_t)MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM);
	if (shared > 0) {
		const int64_t used_by_all = (int64_t)MemoryBudget::get_used_bytes(MemoryBudget::POOL_VRAM);
		const int64_t others = MAX((int64_t)0, used_by_all - _get_used_bytes());
		return MAX((int64_t)0, shared / 2 - others);
	}
	int mb = 512;
	if (ProjectSettings::get_singleton()->has_setting("rendering/textures/streaming/memory_budget_mb")) {
		mb = GLOBAL_GET("rendering/textures/streaming/memory_budget_mb");
	}
	return (int64_t)MAX(mb, 0) * 1024 * 1024;
}

int64_t TextureUpscaleQueue::_get_used_bytes() const {
	int64_t total = 0;
	for (const KeyValue<String, Result> &entry : results) {
		total += entry.value.bytes;
	}
	return total;
}

// Puts the original back in every slot that uses the result and frees the result.
void TextureUpscaleQueue::_evict(const String &p_key) {
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		BaseMaterial3D *material = ObjectDB::get_instance<BaseMaterial3D>(entry.key);
		for (Slot &slot : entry.value) {
			if (material && slot.current_scale > 1 && _result_key(slot.path, slot.kind, slot.current_scale) == p_key) {
				_restore(slot, material);
				slot.blocked_until = clock + 10.0;
			}
		}
	}
	results.erase(p_key);
}

// The registry asks for memory back. The enlarged textures are a visible quality, so only at the QUALITY level (which
// the project allows with godot_noa/memory/budget/allow_quality_loss). The ones blown up the least go first.
MemoryBudget::Reclaim TextureUpscaleQueue::_reclaim(uint64_t p_wanted, MemoryBudget::Level p_level) {
	MemoryBudget::Reclaim reclaimed;
	if (p_level != MemoryBudget::LEVEL_QUALITY) {
		return reclaimed;
	}
	while (reclaimed.freed < p_wanted && !results.is_empty()) {
		String victim;
		float lowest = Math::INF;
		for (const KeyValue<String, Result> &entry : results) {
			if (entry.value.magnification < lowest) {
				lowest = entry.value.magnification;
				victim = entry.key;
			}
		}
		reclaimed.freed += (uint64_t)MAX((int64_t)0, results[victim].bytes);
		_evict(victim);
	}
	return reclaimed;
}

// Frees results of lower demand than p_magnification until p_bytes more fit into the budget.
bool TextureUpscaleQueue::_make_room(int64_t p_bytes, float p_magnification) {
	const int64_t budget = _get_budget_bytes();
	if (p_bytes > budget) {
		return false;
	}
	while (_get_used_bytes() + p_bytes > budget) {
		String victim;
		float lowest = p_magnification * 0.75f;
		for (const KeyValue<String, Result> &entry : results) {
			if (entry.value.magnification < lowest) {
				lowest = entry.value.magnification;
				victim = entry.key;
			}
		}
		if (victim.is_empty()) {
			return false;
		}
		_evict(victim);
	}
	return true;
}

void TextureUpscaleQueue::_start_next_job() {
	if (job.active || upscaler->is_running() || !is_inside_tree()) {
		return;
	}
	// The slot that is blown up the most and has no texture of the wanted scale yet.
	Slot *best = nullptr;
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		if (!ObjectDB::get_instance(entry.key)) {
			continue;
		}
		for (Slot &slot : entry.value) {
			if (slot.target_scale <= 1 || slot.target_scale == slot.current_scale || slot.blocked_until > clock) {
				continue;
			}
			if (failed_paths.has(slot.path) || results.has(_result_key(slot.path, slot.kind, slot.target_scale))) {
				continue;
			}
			if (!best || slot.magnification > best->magnification) {
				best = &slot;
			}
		}
	}
	if (!best) {
		return;
	}
	if (!_make_room(_estimate_bytes(best->size, best->target_scale), best->magnification)) {
		best->blocked_until = clock + 5.0;
		return;
	}
	job.active = true;
	job.path = best->path;
	job.kind = best->kind;
	job.scale = best->target_scale;
	job.magnification = best->magnification;
	upscaler->set_kind(job.kind);
	upscaler->set_scale(job.scale);
	upscaler->set_restore_original_size(false);
	PackedStringArray list;
	list.push_back(job.path);
	upscaler->start(list);
}

void TextureUpscaleQueue::_on_upscaler_finished() {
	if (!job.active) {
		return;
	}
	job.active = false;
	Ref<Texture2D> texture = upscaler->get_result(job.path);
	if (texture.is_null()) {
		failed_paths.insert(job.path);
		emit_signal("upscale_failed", job.path, upscaler->get_error(job.path));
		return;
	}
	Result result;
	result.texture = texture;
	result.bytes = upscaler->get_result_bytes(job.path);
	result.magnification = job.magnification;
	if (!_make_room(result.bytes, job.magnification)) {
		return; // Over budget after all: the slots try again later.
	}
	const String key = _result_key(job.path, job.kind, job.scale);
	results[key] = result;
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		BaseMaterial3D *material = ObjectDB::get_instance<BaseMaterial3D>(entry.key);
		for (Slot &slot : entry.value) {
			if (material && slot.path == job.path && slot.kind == job.kind && slot.target_scale == job.scale && slot.current_scale != job.scale) {
				_apply(slot, material, job.scale, texture);
			}
		}
	}
	_count_users();
	rescan_requested = true;
}

void TextureUpscaleQueue::_scan() {
	// Forget materials that are gone.
	LocalVector<ObjectID> dead;
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		if (!ObjectDB::get_instance(entry.key)) {
			dead.push_back(entry.key);
		} else {
			for (Slot &slot : entry.value) {
				slot.magnification = 0.0f;
			}
		}
	}
	for (const ObjectID &id : dead) {
		slots.erase(id);
	}

	CameraInfo camera;
	if (_get_camera_info(camera)) {
		_collect(camera);
	}
	_update_targets();
	_count_users();
	_start_next_job();
}

void TextureUpscaleQueue::rescan() {
	rescan_requested = true;
}

void TextureUpscaleQueue::release_all() {
	for (KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		BaseMaterial3D *material = ObjectDB::get_instance<BaseMaterial3D>(entry.key);
		for (Slot &slot : entry.value) {
			if (material && slot.current_scale > 1) {
				_restore(slot, material);
			}
		}
	}
	slots.clear();
	results.clear();
}

int TextureUpscaleQueue::get_upscaled_count() const {
	int count = 0;
	for (const KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		for (const Slot &slot : entry.value) {
			count += slot.current_scale > 1 ? 1 : 0;
		}
	}
	return count;
}

int TextureUpscaleQueue::get_pending_count() const {
	int count = job.active ? 1 : 0;
	for (const KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		for (const Slot &slot : entry.value) {
			if (slot.target_scale > 1 && slot.target_scale != slot.current_scale && !failed_paths.has(slot.path) && !results.has(_result_key(slot.path, slot.kind, slot.target_scale))) {
				count++;
			}
		}
	}
	return count;
}

int TextureUpscaleQueue::get_scale_for_path(const String &p_path) const {
	int best = 1;
	for (const KeyValue<ObjectID, LocalVector<Slot>> &entry : slots) {
		for (const Slot &slot : entry.value) {
			if (slot.path == p_path) {
				best = MAX(best, slot.current_scale);
			}
		}
	}
	return best;
}

void TextureUpscaleQueue::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_process_internal(!Engine::get_singleton()->is_editor_hint());
		} break;
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint() && !budget_registered) {
				MemoryBudget::register_consumer(budget_consumer);
				budget_registered = true;
			}
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			clock += get_process_delta_time();
			if (rescan_requested || clock >= next_scan) {
				rescan_requested = false;
				next_scan = clock + scan_interval;
				_scan();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (budget_registered) {
				MemoryBudget::unregister_consumer(budget_consumer);
				budget_registered = false;
			}
			release_all();
			if (upscaler->is_running()) {
				upscaler->cancel();
			}
			job.active = false;
		} break;
	}
}

void TextureUpscaleQueue::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_upscaler"), &TextureUpscaleQueue::get_upscaler);
	ClassDB::bind_method(D_METHOD("set_scan_root", "path"), &TextureUpscaleQueue::set_scan_root);
	ClassDB::bind_method(D_METHOD("get_scan_root"), &TextureUpscaleQueue::get_scan_root);
	ClassDB::bind_method(D_METHOD("set_scan_interval", "seconds"), &TextureUpscaleQueue::set_scan_interval);
	ClassDB::bind_method(D_METHOD("get_scan_interval"), &TextureUpscaleQueue::get_scan_interval);
	ClassDB::bind_method(D_METHOD("set_memory_budget_mb", "megabytes"), &TextureUpscaleQueue::set_memory_budget_mb);
	ClassDB::bind_method(D_METHOD("get_memory_budget_mb"), &TextureUpscaleQueue::get_memory_budget_mb);
	ClassDB::bind_method(D_METHOD("set_max_scale", "scale"), &TextureUpscaleQueue::set_max_scale);
	ClassDB::bind_method(D_METHOD("get_max_scale"), &TextureUpscaleQueue::get_max_scale);
	ClassDB::bind_method(D_METHOD("set_upscale_threshold", "threshold"), &TextureUpscaleQueue::set_upscale_threshold);
	ClassDB::bind_method(D_METHOD("get_upscale_threshold"), &TextureUpscaleQueue::get_upscale_threshold);
	ClassDB::bind_method(D_METHOD("set_release_delay", "seconds"), &TextureUpscaleQueue::set_release_delay);
	ClassDB::bind_method(D_METHOD("get_release_delay"), &TextureUpscaleQueue::get_release_delay);

	ClassDB::bind_method(D_METHOD("rescan"), &TextureUpscaleQueue::rescan);
	ClassDB::bind_method(D_METHOD("release_all"), &TextureUpscaleQueue::release_all);
	ClassDB::bind_method(D_METHOD("get_used_bytes"), &TextureUpscaleQueue::get_used_bytes);
	ClassDB::bind_method(D_METHOD("get_budget_bytes"), &TextureUpscaleQueue::get_budget_bytes);
	ClassDB::bind_method(D_METHOD("get_upscaled_count"), &TextureUpscaleQueue::get_upscaled_count);
	ClassDB::bind_method(D_METHOD("get_pending_count"), &TextureUpscaleQueue::get_pending_count);
	ClassDB::bind_method(D_METHOD("get_scale_for_path", "path"), &TextureUpscaleQueue::get_scale_for_path);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "scan_root"), "set_scan_root", "get_scan_root");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scan_interval", PROPERTY_HINT_RANGE, "0.05,5,0.05,suffix:s"), "set_scan_interval", "get_scan_interval");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "memory_budget_mb", PROPERTY_HINT_RANGE, "0,65535,1,suffix:MB"), "set_memory_budget_mb", "get_memory_budget_mb");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_scale", PROPERTY_HINT_ENUM, "2x:2,4x:4"), "set_max_scale", "get_max_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "upscale_threshold", PROPERTY_HINT_RANGE, "0.5,8,0.05"), "set_upscale_threshold", "get_upscale_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "release_delay", PROPERTY_HINT_RANGE, "0,60,0.5,or_greater,suffix:s"), "set_release_delay", "get_release_delay");

	ADD_SIGNAL(MethodInfo("texture_upscaled", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::INT, "scale")));
	ADD_SIGNAL(MethodInfo("texture_released", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("upscale_failed", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::STRING, "error")));
}

TextureUpscaleQueue::TextureUpscaleQueue() {
	budget_consumer = memnew(BudgetConsumer(this));
	upscaler = memnew(TextureUpscaler);
	add_child(upscaler, false, INTERNAL_MODE_FRONT);
	upscaler->set_gpu_background(true); // Frames of the game come first.
	upscaler->connect("finished", callable_mp(this, &TextureUpscaleQueue::_on_upscaler_finished));
}

TextureUpscaleQueue::~TextureUpscaleQueue() {
	if (budget_registered) {
		MemoryBudget::unregister_consumer(budget_consumer);
	}
	memdelete(budget_consumer);
}
