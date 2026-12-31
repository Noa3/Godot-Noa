/**************************************************************************/
/*  light_storage_virtual_shadow.cpp                                      */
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

#include "servers/rendering/renderer_rd/storage_rd/light_storage.h"

// Godot-Noa: the graphics side of the sun's virtual shadow map (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md). The pool of
// pages is one depth texture, the pages sit in a grid in it. The shader finds a page with the storage buffer: a header
// (how view space maps to light space, the levels) followed by the page table.

using namespace RendererRD;

namespace {

// The start of the buffer, read by the shader as vec4s (scene_forward_virtual_shadow_inc.glsl).
struct VirtualShadowHeader {
	float view_to_light[3][4]; // Rows of the affine map from view space to light space.
	float params0[4]; // level count, level scale, bias, normal bias.
	float params1[4]; // 1 / texture width, 1 / texture height, pages per row, index of the directional light that uses the map plus one (0: none).
	float levels[VirtualShadowFrame::MAX_LEVELS][4]; // z of the near plane, depth range, page size, texel size.
};

} // namespace

void LightStorage::_virtual_shadow_free() {
	RD *rd = RD::get_singleton();
	if (virtual_shadow.framebuffer.is_valid()) {
		rd->free_rid(virtual_shadow.framebuffer);
	}
	if (virtual_shadow.texture.is_valid()) {
		rd->free_rid(virtual_shadow.texture);
		_shadow_map_bytes_add(-int64_t(virtual_shadow.texture_bytes));
	}
	if (virtual_shadow.buffer.is_valid()) {
		rd->free_rid(virtual_shadow.buffer);
	}
	virtual_shadow.framebuffer = RID();
	virtual_shadow.texture = RID();
	virtual_shadow.buffer = RID();
	virtual_shadow.texture_bytes = 0;
	virtual_shadow.buffer_bytes = 0;
	virtual_shadow.pool_pages = 0;
	virtual_shadow.table_version = UINT64_MAX;
	virtual_shadow.configuration = 0;
}

void LightStorage::light_instance_set_virtual_shadow(RID p_light_instance, const VirtualShadowFrame *p_frame) {
	if (p_frame == nullptr || !p_frame->active) {
		if (virtual_shadow.owner == p_light_instance) {
			virtual_shadow.active = false;
		}
		return;
	}

	RD *rd = RD::get_singleton();
	const bool changed_owner = virtual_shadow.owner != p_light_instance;
	virtual_shadow.owner = p_light_instance;

	const uint32_t texture_width = p_frame->pool_grid_width * uint32_t(VirtualShadowPages::PAGE_TEXELS);
	const uint32_t texture_height = ((p_frame->pool_pages + p_frame->pool_grid_width - 1) / p_frame->pool_grid_width) * uint32_t(VirtualShadowPages::PAGE_TEXELS);
	const uint64_t buffer_bytes = sizeof(VirtualShadowHeader) + uint64_t(p_frame->table_words) * sizeof(uint32_t);

	if (virtual_shadow.texture.is_null() || virtual_shadow.configuration != p_frame->configuration || virtual_shadow.use_16_bits != p_frame->depth_16_bits || virtual_shadow.pool_pages != p_frame->pool_pages || virtual_shadow.buffer_bytes != buffer_bytes) {
		_virtual_shadow_free();

		RD::TextureFormat tf;
		tf.format = get_shadow_atlas_depth_format(p_frame->depth_16_bits);
		tf.width = texture_width;
		tf.height = texture_height;
		tf.usage_bits = get_shadow_atlas_depth_usage_bits();
		virtual_shadow.texture = rd->texture_create(tf, RD::TextureView());
		virtual_shadow.texture_bytes = _depth_bytes(tf.width, tf.height, 1, tf.format);
		_shadow_map_bytes_add(int64_t(virtual_shadow.texture_bytes));
		Vector<RID> fb_tex;
		fb_tex.push_back(virtual_shadow.texture);
		virtual_shadow.framebuffer = rd->framebuffer_create(fb_tex);
		// The pool starts empty: far (reversed depth, 0 is the far plane) everywhere. Pages that are not valid are never read.
		rd->draw_list_begin(virtual_shadow.framebuffer, RD::DRAW_CLEAR_DEPTH, Vector<Color>(), 0.0f);
		rd->draw_list_end();

		virtual_shadow.buffer = rd->storage_buffer_create(uint32_t(buffer_bytes));
		virtual_shadow.buffer_bytes = buffer_bytes;
		virtual_shadow.pool_pages = p_frame->pool_pages;
		virtual_shadow.grid_width = p_frame->pool_grid_width;
		virtual_shadow.use_16_bits = p_frame->depth_16_bits;
		virtual_shadow.configuration = p_frame->configuration;
		virtual_shadow.table_version = UINT64_MAX;
		virtual_shadow.texture_size = Vector2i(int32_t(texture_width), int32_t(texture_height));
	}
	virtual_shadow.level_count = p_frame->level_count;
	virtual_shadow.level_scale = p_frame->level_scale;
	virtual_shadow.light_basis = p_frame->light_basis;
	for (uint32_t l = 0; l < p_frame->level_count; l++) {
		virtual_shadow.levels[l][0] = p_frame->levels[l].z_top;
		virtual_shadow.levels[l][1] = p_frame->levels[l].zfar;
		virtual_shadow.levels[l][2] = p_frame->levels[l].page_size;
		virtual_shadow.levels[l][3] = p_frame->levels[l].texel_size;
	}
	if (virtual_shadow.table_version != p_frame->table_version || changed_owner) {
		rd->buffer_update(virtual_shadow.buffer, sizeof(VirtualShadowHeader), p_frame->table_words * sizeof(uint32_t), p_frame->table);
		virtual_shadow.table_version = p_frame->table_version;
	}
	// No light uses the map until update_light_buffers() finds the light that owns it.
	const float no_light = 0.0f;
	rd->buffer_update(virtual_shadow.buffer, offsetof(VirtualShadowHeader, params1) + 3 * sizeof(float), sizeof(float), &no_light);
	virtual_shadow.active = true;
}

RID LightStorage::virtual_shadow_get_texture() const {
	if (virtual_shadow.active && virtual_shadow.texture.is_valid()) {
		return virtual_shadow.texture;
	}
	return TextureStorage::get_singleton()->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_DEPTH);
}

RID LightStorage::virtual_shadow_get_buffer() {
	if (virtual_shadow.active && virtual_shadow.buffer.is_valid()) {
		return virtual_shadow.buffer;
	}
	if (virtual_shadow.default_buffer.is_null()) {
		// Nothing reads it, but the binding needs something of the size of the header.
		Vector<uint8_t> zeros;
		zeros.resize(sizeof(VirtualShadowHeader) + 64);
		zeros.fill(0);
		virtual_shadow.default_buffer = RD::get_singleton()->storage_buffer_create(zeros.size(), zeros);
	}
	return virtual_shadow.default_buffer;
}

bool LightStorage::virtual_shadow_setup_light(RID p_light_instance, uint32_t p_directional_index, const Transform3D &p_camera_transform, float p_bias, float p_normal_bias) {
	if (!virtual_shadow.active || virtual_shadow.owner != p_light_instance || virtual_shadow.buffer.is_null()) {
		return false;
	}

	VirtualShadowHeader header = {};
	// Light space = basis^T * world, and world = camera * view.
	const Basis &lb = virtual_shadow.light_basis;
	const Basis rotation = lb.transposed() * p_camera_transform.basis;
	const Vector3 offset = lb.xform_inv(p_camera_transform.origin);
	for (int row = 0; row < 3; row++) {
		header.view_to_light[row][0] = rotation.rows[row].x;
		header.view_to_light[row][1] = rotation.rows[row].y;
		header.view_to_light[row][2] = rotation.rows[row].z;
		header.view_to_light[row][3] = offset[row];
	}
	header.params0[0] = float(virtual_shadow.level_count);
	header.params0[1] = virtual_shadow.level_scale;
	header.params0[2] = p_bias;
	header.params0[3] = p_normal_bias;
	header.params1[0] = 1.0f / float(virtual_shadow.texture_size.x);
	header.params1[1] = 1.0f / float(virtual_shadow.texture_size.y);
	header.params1[2] = float(virtual_shadow.grid_width);
	header.params1[3] = float(p_directional_index + 1);
	for (uint32_t l = 0; l < virtual_shadow.level_count; l++) {
		for (int c = 0; c < 4; c++) {
			header.levels[l][c] = virtual_shadow.levels[l][c];
		}
	}
	RD::get_singleton()->buffer_update(virtual_shadow.buffer, 0, sizeof(VirtualShadowHeader), &header);
	return true;
}
