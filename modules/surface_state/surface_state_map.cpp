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
#include "core/io/compression.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"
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
			tf.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RD::TEXTURE_USAGE_CAN_COPY_TO_BIT | RD::TEXTURE_USAGE_CAN_UPDATE_BIT;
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
	if (sample_staging.is_valid()) {
		rd->free_rid(sample_staging);
		sample_staging = RID();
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

// Hands queued operations to the GPU (or runs them on the CPU) in order, but at most `p_max_steps` time steps at once.
// A long catch-up (a time skip, a replay, a save that is loaded) would otherwise put thousands of dispatches into one
// frame, which a weak GPU does not survive (driver timeout, device lost). What is left stays queued for the next frame.
void SurfaceStateMap::_flush_slice(int p_max_steps) {
	if (ops.is_empty() || gpu_state == GPU_PENDING) {
		return; // Kept until the device is ready.
	}
	int n = 0;
	int steps = 0;
	while (n < int(ops.size())) {
		if (ops[n].mode == OP_STEP) {
			if (steps >= p_max_steps) {
				break;
			}
			steps++;
		}
		n++;
	}
	if (n == 0) {
		return;
	}
	if (gpu_state == GPU_READY) {
		{
			MutexLock lock(render_mutex);
			for (int i = 0; i < n; i++) {
				render_ops.push_back(ops[i]);
			}
		}
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_execute));
	} else {
		for (int i = 0; i < n; i++) {
			_cpu_execute(ops[i]);
		}
	}
	if (n == int(ops.size())) {
		ops.clear();
	} else {
		LocalVector<Op> rest;
		for (int i = n; i < int(ops.size()); i++) {
			rest.push_back(ops[i]);
		}
		ops = rest;
	}
	if (gpu_state != GPU_READY) {
		_cpu_upload();
	}
}

// The slice per frame. The CPU backend does the work on the main thread, so it gets a smaller one.
void SurfaceStateMap::_flush() {
	_flush_slice(gpu_state == GPU_READY ? MAX(catch_up_steps, 1) : MAX(catch_up_steps / 8, 1));
}

// Everything queued is done before this returns (for reading the state back): in slices, and on the GPU with a wait
// between them so that the device never has more than one slice of work in front of it.
void SurfaceStateMap::_flush_all() {
	while (!ops.is_empty()) {
		int before = ops.size();
		if (gpu_state == GPU_READY) {
			_flush_slice(MAX(catch_up_steps, 1));
			if (!ops.is_empty()) {
				// Reading a small texture back makes the device finish what it was given.
				for (int i = LEVELS - 1; i >= 0; i--) {
					if (levels[i].in_use && levels[i].tex_b.is_valid()) {
						RenderingServer::get_singleton()->texture_2d_get(levels[i].tex_b->get_rid());
						break;
					}
				}
			}
		} else {
			_flush_slice(0x7fffffff);
		}
		if (int(ops.size()) == before) {
			break; // Nothing moved (the device is not ready).
		}
	}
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
		float v[15];
	};
	static_assert(sizeof(StepPush) == 64, "push constant layout");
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
			for (int i = 0; i < 13; i++) {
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
		float snowfall_m = p_op.p[9], melt_k = p_op.p[10], temp = p_op.p[11];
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
				float snow = aa;
				float settle = snowfall_m * dt * (1.0f - smooth(0.0f, 2.0f, temp)) * (1.0f - smooth(0.0f, 0.004f, water)) * (1.0f - 0.3f * b[i]);
				snow = MIN(snow + settle, 1.0f);
				float melted = MIN(snow, melt_k * MAX(temp, 0.0f) * dt * (1.0f - 0.4f * b[i]));
				snow -= melted;
				water += melted * 0.25f;
				float surf = MIN(ag, 1.0f);
				float sat = MAX(ag - 1.0f, 0.0f);
				if (melted > 0.0f) {
					surf = 1.0f;
				}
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
				disp -= disp * CLAMP(30.0f * settle, 0.0f, 1.0f);
				float mud = b[i + 1];
				if (m < 0.3f) {
					mud = MAX(mud - dry * dt * 0.5f, 0.0f);
				}
				b[i + 1] = mud;
				b[i + 2] = MIN(b[i + 2] + reg * dt, 1.0f);
				a[i] = disp;
				a[i + 1] = m;
				a[i + 2] = water;
				a[i + 3] = snow;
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
	if (!record_events || replaying) {
		return;
	}
	String type = p_event.get("type", "");
	// Frames add up: consecutive advances become one event, and a setting that is set twice in a row keeps the last value.
	if (!recorded.is_empty()) {
		Dictionary last = recorded[recorded.size() - 1];
		if (type == "advance" && String(last.get("type", "")) == "advance") {
			last["dt"] = float(last.get("dt", 0.0f)) + float(p_event.get("dt", 0.0f));
			last["t"] = map_time;
			return;
		}
		if ((type == "rain" || type == "snowfall" || type == "temperature") && String(last.get("type", "")) == type) {
			last["value"] = p_event.get("value", 0.0f);
			last["t"] = map_time;
			return;
		}
	}
	Dictionary e = p_event.duplicate();
	e["seq"] = event_seq++;
	e["t"] = map_time;
	recorded.push_back(e);
	// Compacting walks the list, so it waits until the list is a quarter over its limit.
	if (max_events > 0 && recorded.size() > max_events + max_events / 4) {
		_compact_events();
	}
}

// Merges neighbouring events that can be one: advances add up, settings keep the last value.
void SurfaceStateMap::_merge_events(Array &r_events) const {
	Array out;
	for (int i = 0; i < r_events.size(); i++) {
		Dictionary e = r_events[i];
		String type = e.get("type", "");
		if (!out.is_empty()) {
			Dictionary last = out[out.size() - 1];
			String last_type = last.get("type", "");
			if (type == "advance" && last_type == "advance") {
				last["dt"] = float(last.get("dt", 0.0f)) + float(e.get("dt", 0.0f));
				last["t"] = e.get("t", 0.0);
				continue;
			}
			if ((type == "rain" || type == "snowfall" || type == "temperature") && last_type == type) {
				last["value"] = e.get("value", 0.0f);
				last["t"] = e.get("t", 0.0);
				continue;
			}
		}
		out.push_back(e);
	}
	r_events = out;
}

// Keeps the list short. Prints, lines and wet spots older than `event_lifetime` seconds are gone by themselves (the
// ground has filled them, dried, or the plants stood up), so they are dropped; the time that passed and the last
// weather before them stay as one advance and one event per setting. Over `max_events` the oldest stamps go first.
void SurfaceStateMap::_compact_events() {
	Array kept;
	double adv = 0.0;
	double last_dropped_t = 0.0;
	Dictionary settings; // type -> last value among the dropped events.
	Array order;
	for (int i = 0; i < recorded.size(); i++) {
		Dictionary e = recorded[i];
		String type = e.get("type", "");
		bool old = event_lifetime > 0.0f && map_time - double(e.get("t", 0.0)) > event_lifetime;
		if (old && (type == "stamp" || type == "line" || type == "wet")) {
			last_dropped_t = e.get("t", 0.0);
			continue;
		}
		if (old && type == "advance" && kept.is_empty()) {
			adv += double(e.get("dt", 0.0f));
			last_dropped_t = e.get("t", 0.0);
			continue;
		}
		if (old && kept.is_empty() && (type == "rain" || type == "snowfall" || type == "temperature")) {
			if (!settings.has(type)) {
				order.push_back(type);
			}
			settings[type] = e.get("value", 0.0f);
			last_dropped_t = e.get("t", 0.0);
			continue;
		}
		kept.push_back(e);
	}
	Array head;
	for (int i = 0; i < order.size(); i++) {
		Dictionary e;
		e["type"] = order[i];
		e["value"] = settings[order[i]];
		e["t"] = last_dropped_t;
		head.push_back(e);
	}
	if (adv > 0.0) {
		Dictionary e;
		e["type"] = "advance";
		e["dt"] = float(adv);
		e["t"] = last_dropped_t;
		head.push_back(e);
	}
	for (int i = 0; i < kept.size(); i++) {
		head.push_back(kept[i]);
	}
	_merge_events(head);
	// Hard limit: the oldest prints, lines and wet spots first.
	if (max_events > 0 && head.size() > max_events) {
		int excess = head.size() - max_events;
		Array limited;
		for (int i = 0; i < head.size(); i++) {
			Dictionary e = head[i];
			String type = e.get("type", "");
			if (excess > 0 && (type == "stamp" || type == "line" || type == "wet")) {
				excess--;
				continue;
			}
			limited.push_back(e);
		}
		head = limited;
		_merge_events(head);
	}
	for (int i = 0; i < head.size(); i++) {
		Dictionary e = head[i];
		e["seq"] = event_seq++;
	}
	recorded = head;
}

void SurfaceStateMap::compact_recorded_events() {
	_compact_events();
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
		op.p[9] = snowfall * snow_rate;
		op.p[10] = melt_rate;
		op.p[11] = temperature;
		op.p[12] = float(step_counter++ % 4096);
		_queue(op);
	}
}

void SurfaceStateMap::advance(float p_dt) {
	if (step_rate <= 0.0f || p_dt <= 0.0f) {
		return;
	}
	map_time += p_dt;
	Dictionary e;
	e["type"] = "advance";
	e["dt"] = p_dt;
	_record(e);
	// Quiet ground (no rain, no snowfall, no event for a minute) is stepped 8 times less often, with 8 times the time per step.
	idle_time += p_dt;
	if (rain > 0.0f || snowfall > 0.0f) {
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
	_flush_all();
}

int SurfaceStateMap::get_pending_steps() const {
	int n = 0;
	for (const Op &op : ops) {
		if (op.mode == OP_STEP) {
			n++;
		}
	}
	return n;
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
		// A merged advance can be long: time is replayed in steps of half a second, the way a quiet game steps it.
		float left = p_event.get("dt", 0.0f);
		const float total = left;
		while (left > 0.5f) {
			_step(0.5f);
			left -= 0.5f;
		}
		map_time += total - left;
		advance(left);
	} else if (type == "rain") {
		set_rain(p_event.get("value", 0.0f));
	} else if (type == "snowfall") {
		set_snowfall(p_event.get("value", 0.0f));
	} else if (type == "temperature") {
		set_temperature(p_event.get("value", 0.0f));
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
	_flush_all();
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
// Saving and restoring the state
//
// Format (little endian): "SSM1", version u32, header (per level: in_use u8, size u32, cell f32, centre x i32, y i32;
// rain f32, snowfall f32, temperature f32, map_time f64), raw size u64, packed size u64, then the zstd-packed raw
// RGBA16F of A and B of each level in use. Only the window is stored; ground outside it has no memory.

static const uint32_t SNAPSHOT_VERSION = 1;

void SurfaceStateMap::_wait_snapshot() {
	if (snapshot_task != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(snapshot_task);
		snapshot_task = WorkerThreadPool::INVALID_TASK_ID;
	}
}

// Reads the state at a few points without reading whole textures: every point is a single cell, and the cells are
// copied next to each other into a small texture that the device hands back a frame or two later.
bool SurfaceStateMap::request_samples(const PackedVector3Array &p_points) {
	ERR_FAIL_COND_V_MSG(!active || gpu_state == GPU_PENDING, false, "SurfaceStateMap: the map is not ready yet.");
	ERR_FAIL_COND_V_MSG(p_points.size() > MAX_SAMPLES, false, vformat("SurfaceStateMap: at most %d points per request.", MAX_SAMPLES));
	if (samples_pending || p_points.is_empty()) {
		return false;
	}
	_flush();
	Vector<int32_t> cells; // Per point: level (-1 = outside both windows), texel x, texel y.
	cells.resize(p_points.size() * 3);
	int32_t *w = cells.ptrw();
	for (int p = 0; p < p_points.size(); p++) {
		w[p * 3] = -1;
		w[p * 3 + 1] = 0;
		w[p * 3 + 2] = 0;
		// The finest level that covers the point.
		for (int i = LEVELS - 1; i >= 0; i--) {
			const Level &l = levels[i];
			if (!l.in_use || !l.placed) {
				continue;
			}
			int half = l.size / 2;
			Vector2i c(int(Math::floor(p_points[p].x / l.cell)), int(Math::floor(p_points[p].z / l.cell)));
			Vector2i win_min = l.centre_cell - Vector2i(half, half);
			if (c.x >= win_min.x && c.y >= win_min.y && c.x < win_min.x + l.size && c.y < win_min.y + l.size) {
				w[p * 3] = i;
				w[p * 3 + 1] = wrap_int(c.x, l.size);
				w[p * 3 + 2] = wrap_int(c.y, l.size);
				break;
			}
		}
	}
	samples_pending = true;
	sample_points = p_points;
	if (gpu_state == GPU_READY) {
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_sample).bind(cells));
		return true;
	}
	PackedFloat32Array out;
	out.resize(p_points.size() * 5);
	float *o = out.ptrw();
	for (int p = 0; p < p_points.size(); p++) {
		for (int k = 0; k < 5; k++) {
			o[p * 5 + k] = 0.0f;
		}
		int level = cells[p * 3];
		if (level < 0) {
			continue;
		}
		const Level &l = levels[level];
		if (l.cpu_a.is_empty()) {
			continue;
		}
		int i = (cells[p * 3 + 2] * l.size + cells[p * 3 + 1]) * 4;
		o[p * 5] = 1.0f;
		for (int k = 0; k < 4; k++) {
			o[p * 5 + 1 + k] = l.cpu_a[i + k];
		}
	}
	callable_mp(this, &SurfaceStateMap::_samples_finish).call_deferred(out);
	return true;
}

void SurfaceStateMap::_gpu_sample(const Vector<int32_t> &p_cells) {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	int count = p_cells.size() / 3;
	if (!rd) {
		callable_mp(this, &SurfaceStateMap::_samples_finish).call_deferred(PackedFloat32Array());
		return;
	}
	if (sample_staging.is_null()) {
		RD::TextureFormat tf;
		tf.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
		tf.width = MAX_SAMPLES;
		tf.height = 1;
		tf.texture_type = RD::TEXTURE_TYPE_2D;
		tf.usage_bits = RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RD::TEXTURE_USAGE_CAN_COPY_TO_BIT;
		sample_staging = rd->texture_create(tf, RD::TextureView());
	}
	Error err = sample_staging.is_valid() ? OK : ERR_CANT_CREATE;
	if (err == OK) {
		for (int p = 0; p < count; p++) {
			int level = p_cells[p * 3];
			if (level < 0 || levels[level].rd_a[levels[level].cur].is_null()) {
				continue;
			}
			const Level &l = levels[level];
			err = rd->texture_copy(l.rd_a[l.cur], sample_staging, Vector3(p_cells[p * 3 + 1], p_cells[p * 3 + 2], 0), Vector3(p, 0, 0), Vector3(1, 1, 1), 0, 0, 0, 0);
			if (err != OK) {
				break;
			}
		}
	}
	if (err == OK) {
		// Which points were outside the windows is kept here: the read-back only holds cells.
		PackedInt32Array covered;
		covered.resize(count);
		for (int p = 0; p < count; p++) {
			covered.write[p] = p_cells[p * 3] >= 0 ? 1 : 0;
		}
		err = rd->texture_get_data_async(sample_staging, 0, callable_mp(this, &SurfaceStateMap::_samples_part_covered).bind(covered));
	}
	if (err != OK) {
		callable_mp(this, &SurfaceStateMap::_samples_finish).call_deferred(PackedFloat32Array());
	}
}

// Called by the device (render thread).
void SurfaceStateMap::_samples_part_covered(const Vector<uint8_t> &p_data, const PackedInt32Array &p_covered) {
	int count = p_covered.size();
	PackedFloat32Array out;
	out.resize(count * 5);
	float *o = out.ptrw();
	const uint16_t *h = reinterpret_cast<const uint16_t *>(p_data.ptr());
	bool enough = p_data.size() >= count * 8;
	for (int p = 0; p < count; p++) {
		o[p * 5] = (p_covered[p] && enough) ? 1.0f : 0.0f;
		for (int k = 0; k < 4; k++) {
			o[p * 5 + 1 + k] = (p_covered[p] && enough) ? Math::half_to_float(h[p * 4 + k]) : 0.0f;
		}
	}
	callable_mp(this, &SurfaceStateMap::_samples_finish).call_deferred(out);
}

void SurfaceStateMap::_samples_finish(const PackedFloat32Array &p_data) {
	samples_pending = false;
	PackedVector3Array points = sample_points;
	sample_points.clear();
	if (p_data.size() != points.size() * 5) {
		ERR_PRINT("SurfaceStateMap: reading the samples back failed.");
		emit_signal(SNAME("samples_ready"), points, PackedFloat32Array());
		return;
	}
	emit_signal(SNAME("samples_ready"), points, p_data);
}

void SurfaceStateMap::request_state_bytes() {
	ERR_FAIL_COND_MSG(!active || gpu_state == GPU_PENDING, "SurfaceStateMap: the map is not ready yet, there is nothing to save.");
	if (snapshot_pending) {
		return;
	}
	snapshot_pending = true;
	snapshot_deferred = true;
	_try_begin_snapshot();
}

// The state is saved once everything queued has been done (a long catch-up is done a slice per frame, see _flush).
void SurfaceStateMap::_try_begin_snapshot() {
	_wait_snapshot();
	_flush();
	if (!ops.is_empty()) {
		return;
	}
	snapshot_deferred = false;
	snapshot_header = SnapshotHeader();
	snapshot_expected = 0;
	for (int i = 0; i < LEVELS; i++) {
		const Level &l = levels[i];
		snapshot_header.in_use[i] = l.in_use && l.placed;
		snapshot_header.size[i] = l.size;
		snapshot_header.cell[i] = l.cell;
		snapshot_header.centre[i] = l.centre_cell;
		if (snapshot_header.in_use[i]) {
			snapshot_expected += 2;
		}
	}
	snapshot_header.rain = rain;
	snapshot_header.snowfall = snowfall;
	snapshot_header.temperature = temperature;
	snapshot_header.map_time = map_time;
	snapshot_pending = true;
	snapshot_got = 0;
	snapshot_failed = false;
	for (int i = 0; i < LEVELS; i++) {
		snapshot_data[i][0].clear();
		snapshot_data[i][1].clear();
	}
	if (gpu_state == GPU_READY) {
		// Read back by the device a frame or two later; nothing waits for it.
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_snapshot));
		return;
	}
	for (int i = 0; i < LEVELS; i++) {
		if (!snapshot_header.in_use[i]) {
			continue;
		}
		const Level &l = levels[i];
		for (int layer = 0; layer < 2; layer++) {
			const Vector<float> &src = layer == 0 ? l.cpu_a : l.cpu_b;
			Vector<uint8_t> raw;
			raw.resize(src.size() * 2);
			uint16_t *dst = reinterpret_cast<uint16_t *>(raw.ptrw());
			const float *f = src.ptr();
			for (int k = 0; k < src.size(); k++) {
				dst[k] = Math::make_half_float(f[k]);
			}
			snapshot_data[i][layer] = raw;
		}
	}
	snapshot_got = snapshot_expected;
	_snapshot_finish();
}

void SurfaceStateMap::_gpu_snapshot() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	for (int i = 0; i < LEVELS; i++) {
		if (!snapshot_header.in_use[i]) {
			continue;
		}
		const Level &l = levels[i];
		for (int layer = 0; layer < 2; layer++) {
			RID tex = layer == 0 ? l.rd_a[l.cur] : l.rd_b;
			Error err = rd ? rd->texture_get_data_async(tex, 0, callable_mp(this, &SurfaceStateMap::_snapshot_part).bind(i, layer)) : ERR_UNAVAILABLE;
			if (err != OK) {
				MutexLock lock(snapshot_mutex);
				snapshot_failed = true;
				snapshot_got++;
				if (snapshot_got == snapshot_expected) {
					callable_mp(this, &SurfaceStateMap::_snapshot_finish).call_deferred();
				}
			}
		}
	}
}

// Called by the device (render thread) when a texture has arrived.
void SurfaceStateMap::_snapshot_part(const Vector<uint8_t> &p_data, int p_level, int p_layer) {
	MutexLock lock(snapshot_mutex);
	snapshot_data[p_level][p_layer] = p_data;
	snapshot_got++;
	if (snapshot_got == snapshot_expected) {
		callable_mp(this, &SurfaceStateMap::_snapshot_finish).call_deferred();
	}
}

void SurfaceStateMap::_snapshot_finish() {
	if (snapshot_failed) {
		snapshot_pending = false;
		ERR_PRINT("SurfaceStateMap: reading the textures back failed, the state was not saved.");
		emit_signal(SNAME("state_bytes_ready"), PackedByteArray());
		return;
	}
	// Packing 20 MB takes a few tens of milliseconds: not on the main thread.
	snapshot_task = WorkerThreadPool::get_singleton()->add_task(callable_mp(this, &SurfaceStateMap::_snapshot_compress), false, "SurfaceStateMap pack");
}

void SurfaceStateMap::_snapshot_compress() {
	Vector<uint8_t> raw;
	for (int i = 0; i < LEVELS; i++) {
		if (!snapshot_header.in_use[i]) {
			continue;
		}
		for (int layer = 0; layer < 2; layer++) {
			raw.append_array(snapshot_data[i][layer]);
		}
	}
	int64_t max_size = Compression::get_max_compressed_buffer_size(raw.size(), Compression::MODE_ZSTD);
	Vector<uint8_t> packed;
	packed.resize(max_size);
	int64_t packed_size = Compression::compress(packed.ptrw(), raw.ptr(), raw.size(), Compression::MODE_ZSTD);
	packed.resize(MAX(packed_size, 0));

	PackedByteArray out;
	auto put_u32 = [&](uint32_t v) {
		int64_t o = out.size();
		out.resize(o + 4);
		encode_uint32(v, out.ptrw() + o);
	};
	auto put_u64 = [&](uint64_t v) {
		int64_t o = out.size();
		out.resize(o + 8);
		encode_uint64(v, out.ptrw() + o);
	};
	auto put_f32 = [&](float v) {
		int64_t o = out.size();
		out.resize(o + 4);
		encode_float(v, out.ptrw() + o);
	};
	out.append(uint8_t('S'));
	out.append(uint8_t('S'));
	out.append(uint8_t('M'));
	out.append(uint8_t('1'));
	put_u32(SNAPSHOT_VERSION);
	for (int i = 0; i < LEVELS; i++) {
		out.append(snapshot_header.in_use[i] ? 1 : 0);
		put_u32(snapshot_header.size[i]);
		put_f32(snapshot_header.cell[i]);
		put_u32(uint32_t(snapshot_header.centre[i].x));
		put_u32(uint32_t(snapshot_header.centre[i].y));
	}
	put_f32(snapshot_header.rain);
	put_f32(snapshot_header.snowfall);
	put_f32(snapshot_header.temperature);
	{
		int64_t o = out.size();
		out.resize(o + 8);
		encode_double(snapshot_header.map_time, out.ptrw() + o);
	}
	put_u64(raw.size());
	put_u64(packed.size());
	out.append_array(packed);
	callable_mp(this, &SurfaceStateMap::_snapshot_emit).call_deferred(out);
}

void SurfaceStateMap::_snapshot_emit(const PackedByteArray &p_bytes) {
	snapshot_pending = false;
	for (int i = 0; i < LEVELS; i++) {
		snapshot_data[i][0].clear();
		snapshot_data[i][1].clear();
	}
	emit_signal(SNAME("state_bytes_ready"), p_bytes);
}

Error SurfaceStateMap::restore_state_bytes(const PackedByteArray &p_bytes) {
	ERR_FAIL_COND_V_MSG(!active || gpu_state == GPU_PENDING, ERR_UNAVAILABLE, "SurfaceStateMap: the map is not ready yet.");
	const uint8_t *d = p_bytes.ptr();
	int64_t n = p_bytes.size();
	int64_t o = 0;
	auto need = [&](int64_t c) { return o + c <= n; };
	ERR_FAIL_COND_V_MSG(!need(8) || d[0] != 'S' || d[1] != 'S' || d[2] != 'M' || d[3] != '1', ERR_FILE_UNRECOGNIZED, "SurfaceStateMap: these bytes are not a saved surface state.");
	o = 4;
	uint32_t version = decode_uint32(d + o);
	o += 4;
	ERR_FAIL_COND_V_MSG(version != SNAPSHOT_VERSION, ERR_FILE_UNRECOGNIZED, vformat("SurfaceStateMap: saved state version %d is not known.", version));
	SnapshotHeader h;
	for (int i = 0; i < LEVELS; i++) {
		ERR_FAIL_COND_V(!need(17), ERR_FILE_CORRUPT);
		h.in_use[i] = d[o] != 0;
		h.size[i] = int(decode_uint32(d + o + 1));
		h.cell[i] = decode_float(d + o + 5);
		h.centre[i] = Vector2i(int(decode_uint32(d + o + 9)), int(decode_uint32(d + o + 13)));
		o += 17;
	}
	ERR_FAIL_COND_V(!need(12 + 8 + 16), ERR_FILE_CORRUPT);
	h.rain = decode_float(d + o);
	h.snowfall = decode_float(d + o + 4);
	h.temperature = decode_float(d + o + 8);
	o += 12;
	h.map_time = decode_double(d + o);
	o += 8;
	uint64_t raw_size = decode_uint64(d + o);
	uint64_t packed_size = decode_uint64(d + o + 8);
	o += 16;
	ERR_FAIL_COND_V(!need(int64_t(packed_size)), ERR_FILE_CORRUPT);
	// The windows must match: same size and cell size as this map's (a map saved on the CPU backend has smaller ones).
	uint64_t expected = 0;
	for (int i = 0; i < LEVELS; i++) {
		if (!h.in_use[i]) {
			continue;
		}
		ERR_FAIL_COND_V_MSG(!levels[i].in_use || levels[i].size != h.size[i] || !Math::is_equal_approx(levels[i].cell, h.cell[i]), ERR_INVALID_DATA, "SurfaceStateMap: the saved windows have another size or cell size than this map's.");
		expected += uint64_t(h.size[i]) * h.size[i] * 8 * 2;
	}
	ERR_FAIL_COND_V(expected != raw_size, ERR_FILE_CORRUPT);
	Vector<uint8_t> raw;
	raw.resize(raw_size);
	int64_t got = Compression::decompress(raw.ptrw(), raw_size, d + o, packed_size, Compression::MODE_ZSTD);
	ERR_FAIL_COND_V_MSG(got != int64_t(raw_size), ERR_FILE_CORRUPT, "SurfaceStateMap: the saved state is damaged.");

	// Whatever was still queued belongs to the state that is replaced now.
	ops.clear();
	snapshot_deferred = false;
	int64_t pos = 0;
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (!h.in_use[i]) {
			continue;
		}
		int64_t part = int64_t(h.size[i]) * h.size[i] * 8;
		l.centre_cell = h.centre[i];
		l.placed = true;
		for (int layer = 0; layer < 2; layer++) {
			Vector<uint8_t> chunk = raw.slice(pos, pos + part);
			pos += part;
			if (gpu_state == GPU_READY) {
				upload_data[i][layer] = chunk;
			} else {
				Vector<float> &dst = layer == 0 ? l.cpu_a : l.cpu_b;
				const uint16_t *src = reinterpret_cast<const uint16_t *>(chunk.ptr());
				float *f = dst.ptrw();
				for (int64_t k = 0; k < part / 2; k++) {
					f[k] = Math::half_to_float(src[k]);
				}
			}
		}
		if (gpu_state != GPU_READY) {
			l.cpu_dirty = true;
		}
	}
	rain = h.rain;
	snowfall = h.snowfall;
	temperature = h.temperature;
	map_time = h.map_time;
	idle_time = 0.0f;
	if (gpu_state == GPU_READY) {
		RenderingServer::get_singleton()->call_on_render_thread(callable_mp(this, &SurfaceStateMap::_gpu_upload));
	} else {
		_cpu_upload();
	}
	return OK;
}

void SurfaceStateMap::_gpu_upload() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	if (!rd) {
		return;
	}
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		if (upload_data[i][0].is_empty()) {
			continue;
		}
		rd->texture_update(l.rd_a[l.cur], 0, upload_data[i][0]);
		rd->texture_update(l.rd_b, 0, upload_data[i][1]);
		upload_data[i][0].clear();
		upload_data[i][1].clear();
	}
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
			_wait_snapshot();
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
			if (snapshot_deferred) {
				_try_begin_snapshot();
			}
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

void SurfaceStateMap::set_snowfall(float p_snowfall) {
	snowfall = CLAMP(p_snowfall, 0.0f, 1.0f);
	if (snowfall > 0.0f) {
		idle_time = 0.0f;
	}
	Dictionary e;
	e["type"] = "snowfall";
	e["value"] = snowfall;
	_record(e);
}

float SurfaceStateMap::get_snowfall() const {
	return snowfall;
}

void SurfaceStateMap::set_temperature(float p_temperature) {
	temperature = CLAMP(p_temperature, -60.0f, 60.0f);
	idle_time = 0.0f;
	Dictionary e;
	e["type"] = "temperature";
	e["value"] = temperature;
	_record(e);
}

float SurfaceStateMap::get_temperature() const {
	return temperature;
}

void SurfaceStateMap::set_catch_up_steps(int p_steps) {
	catch_up_steps = MAX(p_steps, 1);
}

int SurfaceStateMap::get_catch_up_steps() const {
	return catch_up_steps;
}

void SurfaceStateMap::set_max_events(int p_count) {
	max_events = MAX(p_count, 0);
}

int SurfaceStateMap::get_max_events() const {
	return max_events;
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
SURFACE_STATE_PLAIN_SETTER(snow_rate, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(melt_rate, MAX(p_value, 0.0f))
SURFACE_STATE_PLAIN_SETTER(event_lifetime, MAX(p_value, 0.0f))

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
	ClassDB::bind_method(D_METHOD("set_snowfall", "snowfall"), &SurfaceStateMap::set_snowfall);
	ClassDB::bind_method(D_METHOD("get_snowfall"), &SurfaceStateMap::get_snowfall);
	ClassDB::bind_method(D_METHOD("set_snow_rate", "rate"), &SurfaceStateMap::set_snow_rate);
	ClassDB::bind_method(D_METHOD("get_snow_rate"), &SurfaceStateMap::get_snow_rate);
	ClassDB::bind_method(D_METHOD("set_temperature", "temperature"), &SurfaceStateMap::set_temperature);
	ClassDB::bind_method(D_METHOD("get_temperature"), &SurfaceStateMap::get_temperature);
	ClassDB::bind_method(D_METHOD("set_melt_rate", "rate"), &SurfaceStateMap::set_melt_rate);
	ClassDB::bind_method(D_METHOD("get_melt_rate"), &SurfaceStateMap::get_melt_rate);
	ClassDB::bind_method(D_METHOD("set_event_lifetime", "seconds"), &SurfaceStateMap::set_event_lifetime);
	ClassDB::bind_method(D_METHOD("get_event_lifetime"), &SurfaceStateMap::get_event_lifetime);
	ClassDB::bind_method(D_METHOD("get_pending_steps"), &SurfaceStateMap::get_pending_steps);
	ClassDB::bind_method(D_METHOD("set_catch_up_steps", "steps"), &SurfaceStateMap::set_catch_up_steps);
	ClassDB::bind_method(D_METHOD("get_catch_up_steps"), &SurfaceStateMap::get_catch_up_steps);
	ClassDB::bind_method(D_METHOD("set_max_events", "count"), &SurfaceStateMap::set_max_events);
	ClassDB::bind_method(D_METHOD("get_max_events"), &SurfaceStateMap::get_max_events);
	ClassDB::bind_method(D_METHOD("compact_recorded_events"), &SurfaceStateMap::compact_recorded_events);
	ClassDB::bind_method(D_METHOD("request_samples", "points"), &SurfaceStateMap::request_samples);
	ClassDB::bind_method(D_METHOD("request_state_bytes"), &SurfaceStateMap::request_state_bytes);
	ClassDB::bind_method(D_METHOD("restore_state_bytes", "bytes"), &SurfaceStateMap::restore_state_bytes);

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
	ADD_GROUP("Snow", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snowfall", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snowfall", "get_snowfall");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow_rate", PROPERTY_HINT_RANGE, "0,0.001,0.00001,suffix:m/s"), "set_snow_rate", "get_snow_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "temperature", PROPERTY_HINT_RANGE, "-40,40,0.1,suffix:°C"), "set_temperature", "get_temperature");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "melt_rate", PROPERTY_HINT_RANGE, "0,0.0001,0.0000001,suffix:m/s per °C"), "set_melt_rate", "get_melt_rate");
	ADD_GROUP("Saving", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "event_lifetime", PROPERTY_HINT_RANGE, "0,36000,1,suffix:s"), "set_event_lifetime", "get_event_lifetime");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_events", PROPERTY_HINT_RANGE, "0,1000000,100"), "set_max_events", "get_max_events");
	ADD_GROUP("Backend", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "catch_up_steps", PROPERTY_HINT_RANGE, "1,1024,1"), "set_catch_up_steps", "get_catch_up_steps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "prefer_gpu"), "set_prefer_gpu", "get_prefer_gpu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "record_events"), "set_record_events", "is_recording_events");

	ADD_SIGNAL(MethodInfo("samples_ready", PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "points"), PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "data")));
	ADD_SIGNAL(MethodInfo("state_bytes_ready", PropertyInfo(Variant::PACKED_BYTE_ARRAY, "bytes")));

	BIND_ENUM_CONSTANT(PATTERN_ELLIPSE);
	BIND_ENUM_CONSTANT(PATTERN_RECT);
	BIND_ENUM_CONSTANT(PATTERN_BOOT);
}

SurfaceStateMap::SurfaceStateMap() {
}

SurfaceStateMap::~SurfaceStateMap() {
	_wait_snapshot();
}
