/**************************************************************************/
/*  surface_state_map.cpp                                                 */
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

#include "surface_state_map.h"

#include "surface_state_shaders.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/node_3d.h"
#include "servers/rendering/rendering_server.h"

using RD = RenderingDevice;

namespace {

_FORCE_INLINE_ int wrap_int(int p_v, int p_size) {
	return ((p_v % p_size) + p_size) % p_size;
}

_FORCE_INLINE_ float smooth(float p_from, float p_to, float p_x) {
	float t = CLAMP((p_x - p_from) / (p_to - p_from), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

_FORCE_INLINE_ float fract_f(float p_x) {
	return p_x - Math::floor(p_x);
}

// The same arithmetic as the stamp shader, for the CPU backend.
_FORCE_INLINE_ uint32_t hash_cell(int32_t p_x, int32_t p_y) {
	uint32_t h = uint32_t(p_x) * 374761393u + uint32_t(p_y) * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

float value_noise(float p_x, float p_y) {
	float ix = Math::floor(p_x);
	float iy = Math::floor(p_y);
	float fx = p_x - ix;
	float fy = p_y - iy;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	int32_t cx = int32_t(ix);
	int32_t cy = int32_t(iy);
	float a = float(hash_cell(cx, cy) & 0xffffu) / 65535.0f;
	float b = float(hash_cell(cx + 1, cy) & 0xffffu) / 65535.0f;
	float d = float(hash_cell(cx, cy + 1) & 0xffffu) / 65535.0f;
	float e = float(hash_cell(cx + 1, cy + 1) & 0xffffu) / 65535.0f;
	return Math::lerp(Math::lerp(a, b, fx), Math::lerp(d, e, fx), fy);
}

const float BOOT_X[8] = { -1.0f, -0.78f, -0.52f, -0.34f, -0.12f, 0.25f, 0.65f, 1.0f };
const float BOOT_W[8] = { 0.52f, 0.72f, 0.68f, 0.52f, 0.66f, 0.97f, 0.90f, 0.35f };

float boot_half_width(float p_x) {
	float xc = CLAMP(p_x, -1.0f, 1.0f);
	float w = BOOT_W[7];
	for (int i = 0; i < 7; i++) {
		if (xc <= BOOT_X[i + 1]) {
			float t = (xc - BOOT_X[i]) / (BOOT_X[i + 1] - BOOT_X[i]);
			t = t * t * (3.0f - 2.0f * t);
			w = Math::lerp(BOOT_W[i], BOOT_W[i + 1], t);
			break;
		}
	}
	float cap = CLAMP((Math::abs(xc) - 0.86f) / 0.14f, 0.0f, 1.0f);
	return w * Math::sqrt(MAX(1.0f - cap * cap, 0.0f));
}

float shape_rr(float p_ex, float p_ey, int p_pattern, float &r_depth_f) {
	r_depth_f = 1.0f;
	if (p_pattern == 1) {
		return MAX(Math::abs(p_ex), Math::abs(p_ey));
	} else if (p_pattern == 2) {
		float hw = MAX(boot_half_width(p_ex), 1e-3f);
		float arch = smooth(-0.50f, -0.44f, p_ex) * (1.0f - smooth(-0.08f, -0.02f, p_ex));
		r_depth_f = Math::lerp(1.0f, 0.3f, arch) * (1.0f + 0.25f * (1.0f - smooth(-0.58f, -0.50f, p_ex)));
		return MAX(Math::abs(p_ey) / hw, Math::abs(p_ex));
	}
	return Math::sqrt(p_ex * p_ex + p_ey * p_ey);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// Globals and the material include

void SurfaceStateMap::register_globals() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs) {
		return;
	}
	static const char *samplers[] = { "surface_state_a0", "surface_state_b0", "surface_state_a1", "surface_state_b1" };
	for (const char *name : samplers) {
		rs->global_shader_parameter_add(name, RSE::GLOBAL_VAR_TYPE_SAMPLER2D, RID());
	}
	static const char *vectors[] = { "surface_state_coarse", "surface_state_fine" };
	for (const char *name : vectors) {
		rs->global_shader_parameter_add(name, RSE::GLOBAL_VAR_TYPE_VEC4, Vector4());
	}
}

String SurfaceStateMap::get_shader_include_code() {
	return String::utf8(SURFACE_STATE_INCLUDE);
}

Error SurfaceStateMap::save_shader_include(const String &p_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (f.is_null()) {
		return err;
	}
	f->store_string(get_shader_include_code());
	return OK;
}

// ---------------------------------------------------------------------------------------------------------------
// Levels

Node3D *SurfaceStateMap::_get_target() const {
	if (!is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Node3D>(get_node_or_null(target));
}

void SurfaceStateMap::_build_levels() {
	_free_levels();
	RenderingServer *rs = RenderingServer::get_singleton();
	RenderingDevice *rd = rs ? rs->get_rendering_device() : nullptr;
	bool gpu = prefer_gpu && rd != nullptr;
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		l = Level();
		if (i == 0) {
			l.size = coarse_size;
			l.cell = coarse_cell;
			l.in_use = true;
		} else {
			l.size = fine_size;
			l.cell = fine_cell;
			l.in_use = fine_size > 0 && fine_cell > 0.0f;
		}
		if (!gpu && l.in_use) {
			// No compute shaders: smaller windows that the CPU can keep up with.
			if (i == 0) {
				l.cell = coarse_cell * coarse_size / 256.0f;
			}
			l.size = MIN(l.size, 256);
		}
	}
	if (gpu) {
		gpu_state = GPU_PENDING;
		rs->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_init));
	} else {
		gpu_state = GPU_NONE;
		_cpu_init();
	}
	active = true;
}

void SurfaceStateMap::_free_levels() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (gpu_state == GPU_READY || gpu_state == GPU_PENDING) {
		if (rs) {
			rs->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_free));
		}
	}
	for (int i = 0; i < LEVELS; i++) {
		levels[i].tex_a[0].unref();
		levels[i].tex_a[1].unref();
		levels[i].tex_b.unref();
		levels[i].cpu_tex_a.unref();
		levels[i].cpu_tex_b.unref();
		levels[i].cpu_a.clear();
		levels[i].cpu_b.clear();
		levels[i].in_use = false;
		levels[i].placed = false;
	}
	ops.clear();
	{
		MutexLock lock(render_mutex);
		render_ops.clear();
	}
	gpu_state = GPU_NONE;
	if (active && rs) {
		rs->global_shader_parameter_set("surface_state_coarse", Vector4());
		rs->global_shader_parameter_set("surface_state_fine", Vector4());
		static const char *samplers[] = { "surface_state_a0", "surface_state_b0", "surface_state_a1", "surface_state_b1" };
		for (const char *name : samplers) {
			rs->global_shader_parameter_set(name, RID());
		}
	}
	active = false;
}

void SurfaceStateMap::_gpu_init() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	bool ok = rd != nullptr;
	if (ok) {
		String error;
		auto make = [&](const char *p_body, const char *p_name, RID &r_shader, RID &r_pipeline) {
			String code = String::utf8(SURFACE_STATE_COMMON_GLSL) + String::utf8(p_body);
			Vector<uint8_t> spirv = rd->shader_compile_spirv_from_source(RD::SHADER_STAGE_COMPUTE, code, RD::SHADER_LANGUAGE_GLSL, &error, false);
			if (spirv.is_empty()) {
				ERR_PRINT(vformat("SurfaceStateMap: compute shader '%s' did not compile: %s", p_name, error));
				return false;
			}
			RD::ShaderStageSPIRVData stage;
			stage.shader_stage = RD::SHADER_STAGE_COMPUTE;
			stage.spirv = spirv;
			Vector<RD::ShaderStageSPIRVData> stages;
			stages.push_back(stage);
			r_shader = rd->shader_create_from_spirv(stages, p_name);
			if (r_shader.is_null()) {
				return false;
			}
			r_pipeline = rd->compute_pipeline_create(r_shader);
			return r_pipeline.is_valid();
		};
		ok = make(SURFACE_STATE_EVENT_GLSL, "SurfaceStateEvent", shader_event, pipeline_event) && make(SURFACE_STATE_STEP_GLSL, "SurfaceStateStep", shader_step, pipeline_step);
	}
	if (ok) {
		for (int i = 0; i < LEVELS && ok; i++) {
			Level &l = levels[i];
			if (!l.in_use) {
				continue;
			}
			RD::TextureFormat tf;
			tf.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
			tf.width = l.size;
			tf.height = l.size;
			tf.texture_type = RD::TEXTURE_TYPE_2D;
			tf.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RD::TEXTURE_USAGE_CAN_COPY_TO_BIT;
			l.rd_a[0] = rd->texture_create(tf, RD::TextureView());
			l.rd_a[1] = rd->texture_create(tf, RD::TextureView());
			l.rd_b = rd->texture_create(tf, RD::TextureView());
			if (l.rd_a[0].is_null() || l.rd_a[1].is_null() || l.rd_b.is_null()) {
				ok = false;
				break;
			}
			rd->texture_clear(l.rd_a[0], Color(0, 0, 0, 0), 0, 1, 0, 1);
			rd->texture_clear(l.rd_a[1], Color(0, 0, 0, 0), 0, 1, 0, 1);
			rd->texture_clear(l.rd_b, Color(0, 0, 1, 0), 0, 1, 0, 1);
			auto image_uniform = [](int p_binding, RID p_tex) {
				RD::Uniform u;
				u.uniform_type = RD::UNIFORM_TYPE_IMAGE;
				u.binding = p_binding;
				u.append_id(p_tex);
				return u;
			};
			for (int c = 0; c < 2; c++) {
				Vector<RD::Uniform> ev;
				ev.push_back(image_uniform(0, l.rd_a[c]));
				ev.push_back(image_uniform(1, l.rd_b));
				l.set_event[c] = rd->uniform_set_create(ev, shader_event, 0);
				Vector<RD::Uniform> st;
				st.push_back(image_uniform(0, l.rd_a[c]));
				st.push_back(image_uniform(1, l.rd_a[1 - c]));
				st.push_back(image_uniform(2, l.rd_b));
				l.set_step[c] = rd->uniform_set_create(st, shader_step, 0);
				if (l.set_event[c].is_null() || l.set_step[c].is_null()) {
					ok = false;
				}
			}
			l.cur = 0;
		}
	}
	callable_mp(this, &SurfaceStateMap::_gpu_init_done).call_deferred(ok);
}

void SurfaceStateMap::_gpu_init_done(bool p_ok) {
	if (gpu_state != GPU_PENDING) {
		return;
	}
	if (!p_ok) {
		WARN_PRINT("SurfaceStateMap: the compute shaders are not available, using the CPU backend.");
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_free));
		for (int i = 0; i < LEVELS; i++) {
			Level &l = levels[i];
			if (i == 0 && l.in_use) {
				l.cell = coarse_cell * coarse_size / 256.0f;
			}
			l.size = MIN(l.size, 256);
			l.placed = false;
		}
		gpu_state = GPU_NONE;
		_cpu_init();
		return;
	}
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use) {
			continue;
		}
		for (int c = 0; c < 2; c++) {
			l.tex_a[c].instantiate();
			l.tex_a[c]->set_texture_rd_rid(l.rd_a[c]);
		}
		l.tex_b.instantiate();
		l.tex_b->set_texture_rd_rid(l.rd_b);
		l.published = -1;
	}
	gpu_state = GPU_READY;
}

void SurfaceStateMap::_gpu_free() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	if (!rd) {
		return;
	}
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		// Uniform sets first: a set dies with any texture it uses.
		for (int c = 0; c < 2; c++) {
			if (l.set_event[c].is_valid() && rd->uniform_set_is_valid(l.set_event[c])) {
				rd->free_rid(l.set_event[c]);
			}
			l.set_event[c] = RID();
			if (l.set_step[c].is_valid() && rd->uniform_set_is_valid(l.set_step[c])) {
				rd->free_rid(l.set_step[c]);
			}
			l.set_step[c] = RID();
		}
		for (int c = 0; c < 2; c++) {
			if (l.rd_a[c].is_valid()) {
				rd->free_rid(l.rd_a[c]);
				l.rd_a[c] = RID();
			}
		}
		if (l.rd_b.is_valid()) {
			rd->free_rid(l.rd_b);
			l.rd_b = RID();
		}
	}
	if (pipeline_event.is_valid()) {
		rd->free_rid(pipeline_event);
		pipeline_event = RID();
	}
	if (pipeline_step.is_valid()) {
		rd->free_rid(pipeline_step);
		pipeline_step = RID();
	}
	if (shader_event.is_valid()) {
		rd->free_rid(shader_event);
		shader_event = RID();
	}
	if (shader_step.is_valid()) {
		rd->free_rid(shader_step);
		shader_step = RID();
	}
}

void SurfaceStateMap::_cpu_init() {
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use) {
			continue;
		}
		int n = l.size * l.size;
		l.cpu_a.resize(n * 4);
		l.cpu_b.resize(n * 4);
		float *a = l.cpu_a.ptrw();
		float *b = l.cpu_b.ptrw();
		for (int k = 0; k < n; k++) {
			a[k * 4 + 0] = 0;
			a[k * 4 + 1] = 0;
			a[k * 4 + 2] = 0;
			a[k * 4 + 3] = 0;
			b[k * 4 + 0] = 0;
			b[k * 4 + 1] = 0;
			b[k * 4 + 2] = 1;
			b[k * 4 + 3] = 0;
		}
		l.image_a = Image::create_empty(l.size, l.size, false, Image::FORMAT_RGBAF);
		l.image_b = Image::create_empty(l.size, l.size, false, Image::FORMAT_RGBAF);
		l.cpu_tex_a = ImageTexture::create_from_image(l.image_a);
		l.cpu_tex_b = ImageTexture::create_from_image(l.image_b);
		l.cpu_dirty = true;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Operations

void SurfaceStateMap::_queue(const Op &p_op) {
	ops.push_back(p_op);
}

void SurfaceStateMap::_flush() {
	if (ops.is_empty()) {
		return;
	}
	if (gpu_state == GPU_PENDING) {
		return; // Kept until the device is ready.
	}
	if (gpu_state == GPU_READY) {
		{
			MutexLock lock(render_mutex);
			for (const Op &op : ops) {
				render_ops.push_back(op);
			}
		}
		ops.clear();
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_execute));
		return;
	}
	for (const Op &op : ops) {
		_cpu_execute(op);
	}
	ops.clear();
	_cpu_upload();
}

void SurfaceStateMap::_gpu_execute() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	LocalVector<Op> work;
	{
		MutexLock lock(render_mutex);
		work = render_ops;
		render_ops.clear();
	}
	if (!rd || work.is_empty() || pipeline_event.is_null()) {
		return;
	}
	struct EventPush {
		int32_t rect_min[2];
		int32_t rect_size[2];
		int32_t size;
		int32_t mode;
		float cell;
		float pad;
		float p[16];
	};
	struct StepPush {
		int32_t size;
		float v[11];
	};
	static_assert(sizeof(EventPush) == 96, "push constant layout");
	for (const Op &op : work) {
		Level &l = levels[op.level];
		if (!l.in_use || l.set_event[0].is_null()) {
			continue;
		}
		// One list per operation: the step reads and the events write the same textures.
		RD::ComputeListID list = rd->compute_list_begin();
		if (op.mode == OP_STEP) {
			StepPush pc = {};
			pc.size = l.size;
			for (int i = 0; i < 9; i++) {
				pc.v[i] = op.p[i];
			}
			rd->compute_list_bind_compute_pipeline(list, pipeline_step);
			rd->compute_list_bind_uniform_set(list, l.set_step[l.cur], 0);
			rd->compute_list_set_push_constant(list, &pc, sizeof(StepPush));
			uint32_t groups = (l.size + 7) / 8;
			rd->compute_list_dispatch(list, groups, groups, 1);
			l.cur = 1 - l.cur;
		} else {
			EventPush pc = {};
			pc.rect_min[0] = op.rect_min.x;
			pc.rect_min[1] = op.rect_min.y;
			pc.rect_size[0] = op.rect_size.x;
			pc.rect_size[1] = op.rect_size.y;
			pc.size = l.size;
			pc.mode = op.mode;
			pc.cell = l.cell;
			pc.pad = op.p[16];
			for (int i = 0; i < 16; i++) {
				pc.p[i] = op.p[i];
			}
			rd->compute_list_bind_compute_pipeline(list, pipeline_event);
			rd->compute_list_bind_uniform_set(list, l.set_event[l.cur], 0);
			rd->compute_list_set_push_constant(list, &pc, sizeof(EventPush));
			rd->compute_list_dispatch(list, (op.rect_size.x + 7) / 8, (op.rect_size.y + 7) / 8, 1);
		}
		rd->compute_list_end();
	}
}

void SurfaceStateMap::_cpu_execute(const Op &p_op) {
	Level &l = levels[p_op.level];
	if (!l.in_use || l.cpu_a.is_empty()) {
		return;
	}
	int size = l.size;
	float *a = l.cpu_a.ptrw();
	float *b = l.cpu_b.ptrw();
	if (p_op.mode == OP_STEP) {
		Vector<float> old = l.cpu_a;
		const float *ai = old.ptr();
		float dt = p_op.p[0], rain_i = p_op.p[1], rdr = p_op.p[2], dry = p_op.p[3], evap = p_op.p[4], flow_k = p_op.p[5], rec = p_op.p[6], reg = p_op.p[7], infil = p_op.p[8];
		static const int offs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (int y = 0; y < size; y++) {
			for (int x = 0; x < size; x++) {
				int i = (y * size + x) * 4;
				float ar = ai[i], ag = ai[i + 1], ab = ai[i + 2], aa = ai[i + 3];
				float total = ar + ab;
				float out_w = 0, in_w = 0;
				for (int k = 0; k < 4; k++) {
					int j = (wrap_int(y + offs[k][1], size) * size + wrap_int(x + offs[k][0], size)) * 4;
					float total_n = ai[j] + ai[j + 2];
					out_w += CLAMP(flow_k * (total - total_n), 0.0f, ab * 0.25f);
					in_w += CLAMP(flow_k * (total_n - total), 0.0f, ai[j + 2] * 0.25f);
				}
				float water = MAX(ab - out_w + in_w, 0.0f);
				float surf = MIN(ag, 1.0f);
				float sat = MAX(ag - 1.0f, 0.0f);
				surf += rain_i * dt * 0.5f * (1.0f - surf);
				if (surf > 0.85f) {
					water += rain_i * dt * rdr;
				}
				float take = MIN(water, infil * dt * (1.0f - sat) * (1.0f - 0.7f * b[i]));
				water -= take;
				sat = MIN(sat + take / 0.02f, 1.0f);
				water = MAX(water - evap * dt, 0.0f);
				if (water > 1e-4f) {
					surf = 1.0f;
				} else if (sat > 0.0f) {
					sat = MAX(sat - dry * dt * 0.2f, 0.0f);
					surf = 1.0f;
				} else {
					surf = MAX(surf - dry * dt * (1.0f - 0.5f * b[i]), 0.0f);
				}
				float m = surf + sat;
				float disp = ar;
				disp += (0.0f - disp) * MIN(rec * dt * (1.0f - b[i]), 1.0f);
				float mud = b[i + 1];
				if (m < 0.3f) {
					mud = MAX(mud - dry * dt * 0.5f, 0.0f);
				}
				b[i + 1] = mud;
				b[i + 2] = MIN(b[i + 2] + reg * dt, 1.0f);
				a[i] = disp;
				a[i + 1] = m;
				a[i + 2] = water;
				a[i + 3] = aa;
			}
		}
		l.cpu_dirty = true;
		return;
	}
	for (int gy = 0; gy < p_op.rect_size.y; gy++) {
		for (int gx = 0; gx < p_op.rect_size.x; gx++) {
			int cx = p_op.rect_min.x + gx;
			int cy = p_op.rect_min.y + gy;
			int i = (wrap_int(cy, size) * size + wrap_int(cx, size)) * 4;
			float wpx = (cx + 0.5f) * l.cell;
			float wpz = (cy + 0.5f) * l.cell;
			if (p_op.mode == OP_CLEAR) {
				a[i] = a[i + 1] = a[i + 2] = a[i + 3] = 0.0f;
				b[i] = b[i + 1] = 0.0f;
				b[i + 2] = 1.0f;
				b[i + 3] = 0.0f;
			} else if (p_op.mode == OP_WET) {
				float r = Math::sqrt((wpx - p_op.p[0]) * (wpx - p_op.p[0]) + (wpz - p_op.p[1]) * (wpz - p_op.p[1])) / MAX(p_op.p[2], 1e-4f);
				float w = 1.0f - smooth(0.6f, 1.0f, r);
				a[i + 1] = MAX(a[i + 1], CLAMP(p_op.p[3], 0.0f, 1.0f) * w);
			} else {
				float yaw = p_op.p[2];
				float dx = wpx - p_op.p[0], dz = wpz - p_op.p[1];
				float cs = Math::cos(yaw), sn = Math::sin(yaw);
				float lx = dx * cs + dz * sn;
				float lz = -dx * sn + dz * cs;
				float ex = lx / MAX(p_op.p[4], 1e-4f);
				float ey = lz / MAX(p_op.p[5], 1e-4f);
				int pattern = int(p_op.p[3] + 0.5f);
				float soft = CLAMP(p_op.p[15], 0.02f, 1.0f);
				float rough = p_op.p[16];
				float depth_f;
				float rr = shape_rr(ex, ey, pattern, depth_f);
				float crumble_len = MAX(0.35f * MIN(p_op.p[4], p_op.p[5]), 1.5f * l.cell);
				rr += (value_noise(wpx / crumble_len, wpz / crumble_len) - 0.5f) * 0.16f * rough;
				float w = 1.0f - smooth(1.0f - soft, 1.0f, rr);
				float depth = p_op.p[6] * depth_f * (1.0f + (value_noise(wpx / 0.35f + 17.0f, wpz / 0.35f + 3.0f) - 0.5f) * 0.5f * rough);
				float period = MAX(p_op.p[12], 1e-4f);
				float bar = 0.0f;
				if (p_op.p[13] > 0.0f) {
					float along = lx + p_op.p[14];
					if (pattern == 1) {
						along += Math::abs(lz) * 0.6f;
					}
					bar = fract_f(along / period) >= 0.5f ? 1.0f : 0.0f;
				}
				float resolvable = smooth(1.0f, 2.0f, period / l.cell);
				float inner = pattern == 1 ? Math::abs(ey) : rr;
				float tread = p_op.p[13] * bar * resolvable * smooth(0.0f, 0.5f, w) * (1.0f - smooth(0.7f, 0.84f, inner));
				float target_h = -depth * w * (1.0f - tread);
				float lip_var = 0.35f + 1.3f * value_noise(wpx / (3.0f * crumble_len) + 5.0f, wpz / (3.0f * crumble_len) + 41.0f);
				float lip = smooth(1.0f, 1.12f, rr) * (1.0f - smooth(1.12f, 1.4f, rr)) * p_op.p[11] * depth * Math::lerp(1.0f, lip_var, rough);
				if (w > 0.001f) {
					a[i] = MIN(a[i], target_h);
					float moist_old = a[i + 1];
					a[i + 1] = MAX(a[i + 1], CLAMP(p_op.p[10], 0.0f, 1.0f) * w);
					b[i] = MAX(b[i], p_op.p[7] * w);
					b[i + 1] = MAX(b[i + 1], p_op.p[8] * w * CLAMP(moist_old * 1.5f, 0.0f, 1.0f));
				} else if (lip > 1e-6f && a[i] > -0.25f * depth) {
					a[i] = MAX(a[i], lip);
				}
				float wl = 1.0f - smooth(0.55f, 1.5f, rr);
				float lie = CLAMP(p_op.p[9], 0.0f, 1.0f) * wl;
				if (lie > 0.01f) {
					if (1.0f - lie <= b[i + 2]) {
						b[i + 3] = yaw;
					}
					b[i + 2] = MIN(b[i + 2], 1.0f - lie);
				}
			}
		}
	}
	l.cpu_dirty = true;
}

void SurfaceStateMap::_cpu_upload() {
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use || !l.cpu_dirty || l.image_a.is_null()) {
			continue;
		}
		Vector<uint8_t> da;
		da.resize(l.cpu_a.size() * sizeof(float));
		memcpy(da.ptrw(), l.cpu_a.ptr(), da.size());
		Vector<uint8_t> db;
		db.resize(l.cpu_b.size() * sizeof(float));
		memcpy(db.ptrw(), l.cpu_b.ptr(), db.size());
		l.image_a->set_data(l.size, l.size, false, Image::FORMAT_RGBAF, da);
		l.image_b->set_data(l.size, l.size, false, Image::FORMAT_RGBAF, db);
		l.cpu_tex_a->update(l.image_a);
		l.cpu_tex_b->update(l.image_b);
		l.cpu_dirty = false;
	}
}

void SurfaceStateMap::_publish() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs || !active) {
		return;
	}
	static const char *a_names[LEVELS] = { "surface_state_a0", "surface_state_a1" };
	static const char *b_names[LEVELS] = { "surface_state_b0", "surface_state_b1" };
	static const char *v_names[LEVELS] = { "surface_state_coarse", "surface_state_fine" };
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use || !l.placed) {
			rs->global_shader_parameter_set(v_names[i], Vector4());
			continue;
		}
		if (gpu_state == GPU_READY) {
			if (l.published != l.cur && l.tex_a[l.cur].is_valid()) {
				rs->global_shader_parameter_set(a_names[i], l.tex_a[l.cur]);
				rs->global_shader_parameter_set(b_names[i], l.tex_b);
				l.published = l.cur;
			}
		} else if (gpu_state == GPU_NONE && l.cpu_tex_a.is_valid() && l.published != 0) {
			rs->global_shader_parameter_set(a_names[i], l.cpu_tex_a);
			rs->global_shader_parameter_set(b_names[i], l.cpu_tex_b);
			l.published = 0;
		} else if (gpu_state == GPU_PENDING) {
			rs->global_shader_parameter_set(v_names[i], Vector4());
			continue;
		}
		rs->global_shader_parameter_set(v_names[i], Vector4(l.centre_cell.x * l.cell, l.centre_cell.y * l.cell, l.size * l.cell, 1.0f));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Window

bool SurfaceStateMap::_level_rect(int p_level, const Vector2 &p_centre, float p_extent, Vector2i &r_min, Vector2i &r_size) const {
	const Level &l = levels[p_level];
	if (!l.in_use || !l.placed) {
		return false;
	}
	int half = l.size / 2;
	Vector2i win_min = l.centre_cell - Vector2i(half, half);
	Vector2i win_max = win_min + Vector2i(l.size, l.size);
	Vector2i cmin(int(Math::floor((p_centre.x - p_extent) / l.cell)), int(Math::floor((p_centre.y - p_extent) / l.cell)));
	Vector2i cmax(int(Math::ceil((p_centre.x + p_extent) / l.cell)), int(Math::ceil((p_centre.y + p_extent) / l.cell)));
	cmin = cmin.max(win_min);
	cmax = cmax.min(win_max);
	if (cmax.x <= cmin.x || cmax.y <= cmin.y) {
		return false;
	}
	r_min = cmin;
	r_size = cmax - cmin;
	return true;
}

void SurfaceStateMap::_clear_cells(int p_level, const Vector2i &p_min, const Vector2i &p_size) {
	if (p_size.x <= 0 || p_size.y <= 0) {
		return;
	}
	Op op;
	op.level = p_level;
	op.mode = OP_CLEAR;
	op.rect_min = p_min;
	op.rect_size = p_size;
	_queue(op);
}

void SurfaceStateMap::_place_level(int p_level, const Vector2i &p_centre) {
	Level &l = levels[p_level];
	int half = l.size / 2;
	if (!l.placed) {
		l.centre_cell = p_centre;
		l.placed = true;
		_clear_cells(p_level, p_centre - Vector2i(half, half), Vector2i(l.size, l.size));
		return;
	}
	Vector2i d = p_centre - l.centre_cell;
	if (d == Vector2i()) {
		return;
	}
	Vector2i old_c = l.centre_cell;
	l.centre_cell = p_centre;
	if (Math::abs(d.x) >= l.size || Math::abs(d.y) >= l.size) {
		_clear_cells(p_level, p_centre - Vector2i(half, half), Vector2i(l.size, l.size));
		return;
	}
	// Cells that enter the window on the far side hold what was on the opposite side: clear them.
	if (d.x > 0) {
		_clear_cells(p_level, Vector2i(old_c.x + half, p_centre.y - half), Vector2i(d.x, l.size));
	} else if (d.x < 0) {
		_clear_cells(p_level, Vector2i(p_centre.x - half, p_centre.y - half), Vector2i(-d.x, l.size));
	}
	if (d.y > 0) {
		_clear_cells(p_level, Vector2i(p_centre.x - half, old_c.y + half), Vector2i(l.size, d.y));
	} else if (d.y < 0) {
		_clear_cells(p_level, Vector2i(p_centre.x - half, p_centre.y - half), Vector2i(l.size, -d.y));
	}
}

void SurfaceStateMap::_update_target() {
	Node3D *t = _get_target();
	if (!t) {
		return;
	}
	Vector3 pos = t->get_global_position();
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use) {
			continue;
		}
		Vector2i want(int(Math::round(pos.x / l.cell / SNAP_CELLS)) * SNAP_CELLS, int(Math::round(pos.z / l.cell / SNAP_CELLS)) * SNAP_CELLS);
		_place_level(i, want);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Events

void SurfaceStateMap::_record(const Dictionary &p_event) {
	if (record_events && !replaying) {
		Dictionary e = p_event.duplicate();
		e["seq"] = event_seq++;
		recorded.push_back(e);
	}
}

void SurfaceStateMap::stamp(const Vector3 &p_position, float p_yaw, float p_half_length, float p_half_width, float p_depth, Pattern p_pattern, const Dictionary &p_options) {
	float compaction = p_options.get("compaction", 0.6f);
	float mud = p_options.get("mud", 0.0f);
	float flatten = p_options.get("flatten", 0.0f);
	float moisture = p_options.get("moisture", 0.0f);
	float lip = p_options.get("lip", 0.25f);
	float softness = p_options.get("softness", 0.12f);
	float tread_period = p_options.get("tread_period", 0.02f);
	float tread_depth = p_options.get("tread_depth", 0.0f);
	float tread_phase = p_options.get("tread_phase", 0.0f);
	// Ragged edges, uneven rim and depth: on for boots, off for plain shapes unless asked for.
	float roughness = CLAMP(float(p_options.get("roughness", p_pattern == PATTERN_BOOT ? 0.5f : 0.0f)), 0.0f, 1.0f);
	float extent = 1.6f * Math::sqrt(p_half_length * p_half_length + p_half_width * p_half_width);
	for (int i = 0; i < LEVELS; i++) {
		Vector2i rmin, rsize;
		if (!_level_rect(i, Vector2(p_position.x, p_position.z), extent, rmin, rsize)) {
			continue;
		}
		Op op;
		op.level = i;
		op.mode = OP_STAMP;
		op.rect_min = rmin;
		op.rect_size = rsize;
		float v[17] = { p_position.x, p_position.z, p_yaw, float(p_pattern), p_half_length, p_half_width, p_depth, compaction, mud, flatten, moisture, lip, tread_period, tread_depth, tread_phase, softness, roughness };
		for (int k = 0; k < 17; k++) {
			op.p[k] = v[k];
		}
		_queue(op);
	}
	since_event_reset();
	Dictionary e;
	e["type"] = "stamp";
	e["x"] = p_position.x;
	e["z"] = p_position.z;
	e["yaw"] = p_yaw;
	e["half_length"] = p_half_length;
	e["half_width"] = p_half_width;
	e["depth"] = p_depth;
	e["pattern"] = int(p_pattern);
	e["options"] = p_options;
	_record(e);
}

void SurfaceStateMap::stamp_line(const Vector3 &p_from, const Vector3 &p_to, float p_width, float p_depth, const Dictionary &p_options) {
	Vector2 d(p_to.x - p_from.x, p_to.z - p_from.z);
	float len = d.length();
	if (len < 1e-5f) {
		return;
	}
	float yaw = Math::atan2(d.y, d.x);
	float piece = MAX(p_width * 0.5f, 0.02f);
	int count = MAX(1, int(Math::ceil(len / piece)));
	float phase0 = p_options.get("tread_phase", 0.0f);
	Dictionary options = p_options.duplicate();
	if (!options.has("roughness")) {
		options["roughness"] = 0.5f;
	}
	// The track fades in and out instead of starting with a cut edge. Short pieces (one frame of a moving wheel) get a
	// short fade, so a track made of many small lines is not beaded; "fade": 0 turns it off.
	float fade = p_options.get("fade", MIN(0.3f, 0.4f * len));
	for (int i = 0; i < count; i++) {
		float s = (i + 0.5f) * len / count;
		float depth = p_depth;
		if (fade > 1e-5f) {
			depth *= MIN(smooth(0.0f, fade, s), smooth(0.0f, fade, len - s));
		}
		Vector3 pos = p_from + (p_to - p_from) * (s / len);
		options["tread_phase"] = phase0 + s;
		bool was = replaying;
		replaying = true; // The line is one event, not one per piece.
		stamp(pos, yaw, len / count * 0.75f, p_width * 0.5f, depth, PATTERN_RECT, options);
		replaying = was;
	}
	Dictionary e;
	e["type"] = "line";
	e["x0"] = p_from.x;
	e["z0"] = p_from.z;
	e["x1"] = p_to.x;
	e["z1"] = p_to.z;
	e["width"] = p_width;
	e["depth"] = p_depth;
	e["options"] = p_options;
	_record(e);
}

void SurfaceStateMap::wet(const Vector3 &p_position, float p_radius, float p_amount) {
	for (int i = 0; i < LEVELS; i++) {
		Vector2i rmin, rsize;
		if (!_level_rect(i, Vector2(p_position.x, p_position.z), p_radius, rmin, rsize)) {
			continue;
		}
		Op op;
		op.level = i;
		op.mode = OP_WET;
		op.rect_min = rmin;
		op.rect_size = rsize;
		op.p[0] = p_position.x;
		op.p[1] = p_position.z;
		op.p[2] = p_radius;
		op.p[3] = p_amount;
		_queue(op);
	}
	since_event_reset();
	Dictionary e;
	e["type"] = "wet";
	e["x"] = p_position.x;
	e["z"] = p_position.z;
	e["radius"] = p_radius;
	e["amount"] = p_amount;
	_record(e);
}

void SurfaceStateMap::_step(float p_dt) {
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!l.in_use || !l.placed) {
			continue;
		}
		Op op;
		op.level = i;
		op.mode = OP_STEP;
		op.p[0] = p_dt;
		op.p[1] = rain;
		op.p[2] = rain_depth_rate;
		op.p[3] = dry_rate;
		op.p[4] = evaporation;
		op.p[5] = flow;
		op.p[6] = recover;
		op.p[7] = regrow;
		op.p[8] = infiltration;
		_queue(op);
	}
}

void SurfaceStateMap::advance(float p_dt) {
	if (step_rate <= 0.0f || p_dt <= 0.0f) {
		return;
	}
	Dictionary e;
	e["type"] = "advance";
	e["dt"] = p_dt;
	_record(e);
	// Quiet ground (no rain, no event for a minute) is stepped 8 times less often, with 8 times the time per step.
	idle_time += p_dt;
	if (rain > 0.0f) {
		idle_time = 0.0f;
	}
	float interval = (1.0f / step_rate) * (idle_time > 60.0f ? 8.0f : 1.0f);
	step_accumulator += p_dt;
	int guard = 0;
	while (step_accumulator >= interval && guard++ < 8) {
		_step(interval);
		step_accumulator -= interval;
	}
	if (step_accumulator > interval * 8.0f) {
		step_accumulator = 0.0f;
	}
}

void SurfaceStateMap::flush() {
	_flush();
}

void SurfaceStateMap::apply_event(const Dictionary &p_event) {
	String type = p_event.get("type", "");
	bool was = replaying;
	replaying = true;
	if (type == "stamp") {
		stamp(Vector3(p_event.get("x", 0.0f), 0.0f, p_event.get("z", 0.0f)), p_event.get("yaw", 0.0f), p_event.get("half_length", 0.1f), p_event.get("half_width", 0.05f), p_event.get("depth", 0.01f), Pattern(int(p_event.get("pattern", 0))), p_event.get("options", Dictionary()));
	} else if (type == "line") {
		stamp_line(Vector3(p_event.get("x0", 0.0f), 0.0f, p_event.get("z0", 0.0f)), Vector3(p_event.get("x1", 0.0f), 0.0f, p_event.get("z1", 0.0f)), p_event.get("width", 0.2f), p_event.get("depth", 0.01f), p_event.get("options", Dictionary()));
	} else if (type == "wet") {
		wet(Vector3(p_event.get("x", 0.0f), 0.0f, p_event.get("z", 0.0f)), p_event.get("radius", 1.0f), p_event.get("amount", 1.0f));
	} else if (type == "advance") {
		advance(p_event.get("dt", 0.0f));
	} else if (type == "rain") {
		set_rain(p_event.get("value", 0.0f));
	} else {
		WARN_PRINT(vformat("SurfaceStateMap: unknown event type '%s'.", type));
	}
	replaying = was;
}

Array SurfaceStateMap::get_recorded_events() const {
	return recorded;
}

void SurfaceStateMap::clear_recorded_events() {
	recorded.clear();
}

// ---------------------------------------------------------------------------------------------------------------
// Reading back

Ref<Image> SurfaceStateMap::_read_back(int p_level, int p_layer) {
	ERR_FAIL_INDEX_V(p_level, LEVELS, Ref<Image>());
	Level &l = levels[p_level];
	ERR_FAIL_COND_V(!l.in_use, Ref<Image>());
	_flush();
	if (gpu_state == GPU_READY) {
		Ref<Texture2DRD> tex = p_layer == 0 ? l.tex_a[l.cur] : l.tex_b;
		ERR_FAIL_COND_V(tex.is_null(), Ref<Image>());
		Ref<Image> img = RenderingServer::get_singleton()->texture_2d_get(tex->get_rid());
		if (img.is_valid()) {
			img->convert(Image::FORMAT_RGBAF);
		}
		return img;
	}
	ERR_FAIL_COND_V(gpu_state != GPU_NONE || l.cpu_a.is_empty(), Ref<Image>());
	Vector<uint8_t> data;
	const Vector<float> &src = p_layer == 0 ? l.cpu_a : l.cpu_b;
	data.resize(src.size() * sizeof(float));
	memcpy(data.ptrw(), src.ptr(), data.size());
	return Image::create_from_data(l.size, l.size, false, Image::FORMAT_RGBAF, data);
}

Ref<Image> SurfaceStateMap::get_state_image(int p_level, int p_layer) {
	return _read_back(p_level, p_layer);
}

int SurfaceStateMap::get_level_size(int p_level) const {
	ERR_FAIL_INDEX_V(p_level, LEVELS, 0);
	return levels[p_level].in_use ? levels[p_level].size : 0;
}

float SurfaceStateMap::get_level_cell(int p_level) const {
	ERR_FAIL_INDEX_V(p_level, LEVELS, 0.0f);
	return levels[p_level].cell;
}

Vector2 SurfaceStateMap::get_level_centre(int p_level) const {
	ERR_FAIL_INDEX_V(p_level, LEVELS, Vector2());
	const Level &l = levels[p_level];
	return Vector2(l.centre_cell.x * l.cell, l.centre_cell.y * l.cell);
}

String SurfaceStateMap::get_backend() const {
	switch (gpu_state) {
		case GPU_READY:
			return "gpu";
		case GPU_PENDING:
			return "pending";
		default:
			return active ? "cpu" : "none";
	}
}

bool SurfaceStateMap::is_ready() const {
	return active && gpu_state != GPU_PENDING && levels[0].placed;
}

// ---------------------------------------------------------------------------------------------------------------
// Node

void SurfaceStateMap::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint() && enabled) {
				// Other systems (SurfaceWeather) look for the map by this group; it is not saved into scenes.
				add_to_group("surface_state_map", false);
				_build_levels();
				set_process_internal(true);
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_process_internal(false);
			_free_levels();
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!active) {
				break;
			}
			if (gpu_state == GPU_FAILED) {
				break;
			}
			_update_target();
			if (auto_advance) {
				advance(get_process_delta_time());
			}
			_flush();
			_publish();
		} break;
	}
}

void SurfaceStateMap::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	enabled = p_enabled;
	if (is_inside_tree()) {
		if (enabled) {
			_build_levels();
			set_process_internal(true);
		} else {
			set_process_internal(false);
			_free_levels();
		}
	}
}

bool SurfaceStateMap::is_enabled() const {
	return enabled;
}

#define SURFACE_STATE_REBUILD_SETTER(m_name, m_type, m_var, m_expr) \
	void SurfaceStateMap::set_##m_name(m_type p_value) { \
		m_var = m_expr; \
		if (active && is_inside_tree()) { \
			_build_levels(); \
		} \
	} \
	m_type SurfaceStateMap::get_##m_name() const { \
		return m_var; \
	}

SURFACE_STATE_REBUILD_SETTER(coarse_size, int, coarse_size, CLAMP(p_value, 64, 4096))
SURFACE_STATE_REBUILD_SETTER(coarse_cell, float, coarse_cell, MAX(p_value, 0.005f))
SURFACE_STATE_REBUILD_SETTER(fine_size, int, fine_size, p_value <= 0 ? 0 : CLAMP(p_value, 64, 4096))
SURFACE_STATE_REBUILD_SETTER(fine_cell, float, fine_cell, MAX(p_value, 0.002f))

void SurfaceStateMap::set_target(const NodePath &p_target) {
	target = p_target;
}

NodePath SurfaceStateMap::get_target() const {
	return target;
}

void SurfaceStateMap::set_prefer_gpu(bool p_prefer) {
	if (prefer_gpu == p_prefer) {
		return;
	}
	prefer_gpu = p_prefer;
	if (active && is_inside_tree()) {
		_build_levels();
	}
}

bool SurfaceStateMap::get_prefer_gpu() const {
	return prefer_gpu;
}

void SurfaceStateMap::set_auto_advance(bool p_auto) {
	auto_advance = p_auto;
}

bool SurfaceStateMap::is_auto_advance() const {
	return auto_advance;
}

void SurfaceStateMap::set_record_events(bool p_record) {
	record_events = p_record;
}

bool SurfaceStateMap::is_recording_events() const {
	return record_events;
}

void SurfaceStateMap::set_step_rate(float p_rate) {
	step_rate = MAX(p_rate, 0.0f);
}

float SurfaceStateMap::get_step_rate() const {
	return step_rate;
}

void SurfaceStateMap::set_rain(float p_rain) {
	rain = CLAMP(p_rain, 0.0f, 1.0f);
	if (rain > 0.0f) {
		idle_time = 0.0f;
	}
	Dictionary e;
	e["type"] = "rain";
	e["value"] = rain;
	_record(e);
}

float SurfaceStateMap::get_rain() const {
	return rain;
}

#define SURFACE_STATE_PLAIN_SETTER(m_name, m_expr) \
	void SurfaceStateMap::set_##m_name(float p_value) { \
		m_name = m_expr; \
	} \
	float SurfaceStateMap::get_##m_name() const { \
		return m_name; \
	}

SURFACE_STATE_PLAIN_SETTER(rain_depth_rate, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(dry_rate, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(evaporation, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(infiltration, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(flow, CLAMP(p_value, 0.0f, 0.5f))
SURFACE_STATE_PLAIN_SETTER(recover, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(regrow, MAX(p_value, 0.0f))

void SurfaceStateMap::_bind_methods() {
	ClassDB::bind_static_method("SurfaceStateMap", D_METHOD("get_shader_include_code"), &SurfaceStateMap::get_shader_include_code);
	ClassDB::bind_static_method("SurfaceStateMap", D_METHOD("save_shader_include", "path"), &SurfaceStateMap::save_shader_include);

	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &SurfaceStateMap::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &SurfaceStateMap::is_enabled);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &SurfaceStateMap::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &SurfaceStateMap::get_target);
	ClassDB::bind_method(D_METHOD("set_coarse_size", "size"), &SurfaceStateMap::set_coarse_size);
	ClassDB::bind_method(D_METHOD("get_coarse_size"), &SurfaceStateMap::get_coarse_size);
	ClassDB::bind_method(D_METHOD("set_coarse_cell", "cell"), &SurfaceStateMap::set_coarse_cell);
	ClassDB::bind_method(D_METHOD("get_coarse_cell"), &SurfaceStateMap::get_coarse_cell);
	ClassDB::bind_method(D_METHOD("set_fine_size", "size"), &SurfaceStateMap::set_fine_size);
	ClassDB::bind_method(D_METHOD("get_fine_size"), &SurfaceStateMap::get_fine_size);
	ClassDB::bind_method(D_METHOD("set_fine_cell", "cell"), &SurfaceStateMap::set_fine_cell);
	ClassDB::bind_method(D_METHOD("get_fine_cell"), &SurfaceStateMap::get_fine_cell);
	ClassDB::bind_method(D_METHOD("set_prefer_gpu", "prefer"), &SurfaceStateMap::set_prefer_gpu);
	ClassDB::bind_method(D_METHOD("get_prefer_gpu"), &SurfaceStateMap::get_prefer_gpu);
	ClassDB::bind_method(D_METHOD("set_auto_advance", "auto"), &SurfaceStateMap::set_auto_advance);
	ClassDB::bind_method(D_METHOD("is_auto_advance"), &SurfaceStateMap::is_auto_advance);
	ClassDB::bind_method(D_METHOD("set_record_events", "record"), &SurfaceStateMap::set_record_events);
	ClassDB::bind_method(D_METHOD("is_recording_events"), &SurfaceStateMap::is_recording_events);
	ClassDB::bind_method(D_METHOD("set_step_rate", "rate"), &SurfaceStateMap::set_step_rate);
	ClassDB::bind_method(D_METHOD("get_step_rate"), &SurfaceStateMap::get_step_rate);
	ClassDB::bind_method(D_METHOD("set_rain", "rain"), &SurfaceStateMap::set_rain);
	ClassDB::bind_method(D_METHOD("get_rain"), &SurfaceStateMap::get_rain);
	ClassDB::bind_method(D_METHOD("set_rain_depth_rate", "rate"), &SurfaceStateMap::set_rain_depth_rate);
	ClassDB::bind_method(D_METHOD("get_rain_depth_rate"), &SurfaceStateMap::get_rain_depth_rate);
	ClassDB::bind_method(D_METHOD("set_dry_rate", "rate"), &SurfaceStateMap::set_dry_rate);
	ClassDB::bind_method(D_METHOD("get_dry_rate"), &SurfaceStateMap::get_dry_rate);
	ClassDB::bind_method(D_METHOD("set_evaporation", "rate"), &SurfaceStateMap::set_evaporation);
	ClassDB::bind_method(D_METHOD("get_evaporation"), &SurfaceStateMap::get_evaporation);
	ClassDB::bind_method(D_METHOD("set_infiltration", "rate"), &SurfaceStateMap::set_infiltration);
	ClassDB::bind_method(D_METHOD("get_infiltration"), &SurfaceStateMap::get_infiltration);
	ClassDB::bind_method(D_METHOD("set_flow", "flow"), &SurfaceStateMap::set_flow);
	ClassDB::bind_method(D_METHOD("get_flow"), &SurfaceStateMap::get_flow);
	ClassDB::bind_method(D_METHOD("set_recover", "rate"), &SurfaceStateMap::set_recover);
	ClassDB::bind_method(D_METHOD("get_recover"), &SurfaceStateMap::get_recover);
	ClassDB::bind_method(D_METHOD("set_regrow", "rate"), &SurfaceStateMap::set_regrow);
	ClassDB::bind_method(D_METHOD("get_regrow"), &SurfaceStateMap::get_regrow);

	ClassDB::bind_method(D_METHOD("get_backend"), &SurfaceStateMap::get_backend);
	ClassDB::bind_method(D_METHOD("is_ready"), &SurfaceStateMap::is_ready);
	ClassDB::bind_method(D_METHOD("stamp", "position", "yaw", "half_length", "half_width", "depth", "pattern", "options"), &SurfaceStateMap::stamp, DEFVAL(PATTERN_ELLIPSE), DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("stamp_line", "from", "to", "width", "depth", "options"), &SurfaceStateMap::stamp_line, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("wet", "position", "radius", "amount"), &SurfaceStateMap::wet);
	ClassDB::bind_method(D_METHOD("advance", "delta"), &SurfaceStateMap::advance);
	ClassDB::bind_method(D_METHOD("flush"), &SurfaceStateMap::flush);
	ClassDB::bind_method(D_METHOD("apply_event", "event"), &SurfaceStateMap::apply_event);
	ClassDB::bind_method(D_METHOD("get_recorded_events"), &SurfaceStateMap::get_recorded_events);
	ClassDB::bind_method(D_METHOD("clear_recorded_events"), &SurfaceStateMap::clear_recorded_events);
	ClassDB::bind_method(D_METHOD("get_state_image", "level", "layer"), &SurfaceStateMap::get_state_image);
	ClassDB::bind_method(D_METHOD("get_level_size", "level"), &SurfaceStateMap::get_level_size);
	ClassDB::bind_method(D_METHOD("get_level_cell", "level"), &SurfaceStateMap::get_level_cell);
	ClassDB::bind_method(D_METHOD("get_level_centre", "level"), &SurfaceStateMap::get_level_centre);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_target", "get_target");
	ADD_GROUP("Coarse window", "coarse_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "coarse_size", PROPERTY_HINT_RANGE, "64,4096,1"), "set_coarse_size", "get_coarse_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coarse_cell", PROPERTY_HINT_RANGE, "0.005,1,0.001,or_greater,suffix:m"), "set_coarse_cell", "get_coarse_cell");
	ADD_GROUP("Fine window", "fine_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fine_size", PROPERTY_HINT_RANGE, "0,4096,1"), "set_fine_size", "get_fine_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fine_cell", PROPERTY_HINT_RANGE, "0.002,0.2,0.001,or_greater,suffix:m"), "set_fine_cell", "get_fine_cell");
	ADD_GROUP("Time", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_advance"), "set_auto_advance", "is_auto_advance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step_rate", PROPERTY_HINT_RANGE, "0,30,0.5,suffix:Hz"), "set_step_rate", "get_step_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rain", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rain", "get_rain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rain_depth_rate", PROPERTY_HINT_RANGE, "0,0.01,0.0001,suffix:m/s"), "set_rain_depth_rate", "get_rain_depth_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dry_rate", PROPERTY_HINT_RANGE, "0,1,0.001,suffix:/s"), "set_dry_rate", "get_dry_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "evaporation", PROPERTY_HINT_RANGE, "0,0.01,0.0001,suffix:m/s"), "set_evaporation", "get_evaporation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "infiltration", PROPERTY_HINT_RANGE, "0,0.01,0.0001,suffix:m/s"), "set_infiltration", "get_infiltration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "flow", PROPERTY_HINT_RANGE, "0,0.5,0.01"), "set_flow", "get_flow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "recover", PROPERTY_HINT_RANGE, "0,1,0.001,suffix:/s"), "set_recover", "get_recover");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "regrow", PROPERTY_HINT_RANGE, "0,1,0.001,suffix:/s"), "set_regrow", "get_regrow");
	ADD_GROUP("Backend", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "prefer_gpu"), "set_prefer_gpu", "get_prefer_gpu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "record_events"), "set_record_events", "is_recording_events");

	BIND_ENUM_CONSTANT(PATTERN_ELLIPSE);
	BIND_ENUM_CONSTANT(PATTERN_RECT);
	BIND_ENUM_CONSTANT(PATTERN_BOOT);
}

SurfaceStateMap::SurfaceStateMap() {
}

SurfaceStateMap::~SurfaceStateMap() {
}
