/**************************************************************************/
/*  texture_upscale_gpu.cpp                                               */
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

#include "texture_upscale_gpu.h"

#ifdef TEXTURE_UPSCALE_GPU

#include "compress_gpu.glsl.gen.h"
#include "upscale_gpu.glsl.gen.h"

#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/local_vector.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_context_driver.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rendering_device_binds.h"
#include "servers/rendering/rendering_server.h"

#if defined(VULKAN_ENABLED)
#include "drivers/vulkan/rendering_context_driver_vulkan.h"
#endif
#if defined(METAL_ENABLED)
#include "drivers/metal/rendering_context_driver_metal.h"
#endif

namespace {

enum Pass {
	PASS_LANCZOS_H,
	PASS_LANCZOS_V,
	PASS_BLUR_H,
	PASS_FINAL,
	PASS_MIP, // From here on: compress_gpu.glsl.
	PASS_ENCODE,
	PASS_COUNT,
};

struct PushConstant {
	int32_t src_size[2];
	int32_t dst_size[2];
	int32_t scale;
	int32_t wrap;
	int32_t use_blur;
	int32_t normals;
	float sharpen;
	float sigma;
	float grain_amplitude;
	int32_t row_offset;
};
static_assert(sizeof(PushConstant) == 48, "The push constant must match the shader.");

struct CompressPushConstant {
	int32_t src_size[2];
	int32_t dst_size[2];
	int32_t mode;
	int32_t normals;
	int32_t offset;
	int32_t row_offset;
};
static_assert(sizeof(CompressPushConstant) == 32, "The push constant must match the shader.");

// The rendering device may only be used by the thread that created it. So one thread of our own creates it and does
// all the work; callers hand it a job and wait for the answer.
struct Job {
	Ref<Image> image;
	TextureUpscaleGPU::Settings settings;
	Ref<Image> result;
	Semaphore done;
	bool quit = false;
};

Mutex gpu_mutex; // Guards the state below and makes initialize() run once.
bool tried_init = false;
bool device_ready = false;
Thread gpu_thread;
Semaphore init_done;
Semaphore job_available;
Mutex queue_mutex;
LocalVector<Job *> queue;
bool accepting_jobs = true; // Guarded by queue_mutex. False once the device is being shut down.

// Only touched by the GPU thread.
RenderingDevice *rd = nullptr;
RenderingContextDriver *rcd = nullptr;
RID sampler;
RID shaders[PASS_COUNT];
RID pipelines[PASS_COUNT];
bool compress_ready = false; // The compression shaders could be built.

const char *PASS_NAMES[PASS_COUNT] = { "lanczos_h", "lanczos_v", "blur_h", "final_pass", "mip_down", "encode" };

// Inverse standard deviation of the grain noise (see texture_upscaler.cpp): the noise is four bytes added up, and the
// part a Gaussian blur with sigma 1 and radius 3 keeps is taken out of it.
float noise_inverse_std() {
	const int radius = 3;
	double sum = 0, sum_sq = 0;
	for (int j = -radius; j <= radius; j++) {
		for (int i = -radius; i <= radius; i++) {
			double w = Math::exp(-(double)(i * i + j * j) / 2.0);
			sum += w;
			sum_sq += w * w;
		}
	}
	const double center = 1.0 / sum;
	const double byte_variance = (256.0 * 256.0 - 1.0) / 12.0;
	const double variance = 4.0 * byte_variance / (255.0 * 255.0) * (1.0 - 2.0 * center + sum_sq / (sum * sum));
	return (float)(1.0 / Math::sqrt(variance));
}

RID make_texture(RD::DataFormat p_format, int p_width, int p_height, BitField<RD::TextureUsageBits> p_usage, const Vector<uint8_t> &p_data = Vector<uint8_t>()) {
	RD::TextureFormat tf;
	tf.format = p_format;
	tf.width = p_width;
	tf.height = p_height;
	tf.texture_type = RD::TEXTURE_TYPE_2D;
	tf.usage_bits = p_usage;
	Vector<Vector<uint8_t>> data;
	if (!p_data.is_empty()) {
		data.push_back(p_data);
	}
	return rd->texture_create(tf, RD::TextureView(), data);
}

RD::Uniform sampled(int p_binding, RID p_texture) {
	RD::Uniform u;
	u.uniform_type = RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u.binding = p_binding;
	u.append_id(sampler);
	u.append_id(p_texture);
	return u;
}

RD::Uniform stored(int p_binding, RID p_texture) {
	RD::Uniform u;
	u.uniform_type = RD::UNIFORM_TYPE_IMAGE;
	u.binding = p_binding;
	u.append_id(p_texture);
	return u;
}

} // namespace

// Runs on the GPU thread: creates the device, the sampler and the pipelines.
static bool init_on_gpu_thread() {
	if (!DisplayServer::can_create_rendering_device()) {
		return false;
	}

	RenderingContextDriver *driver = nullptr;
	RenderingDevice *device = RenderingServer::get_singleton()->create_local_rendering_device();
	if (device == nullptr) {
#if defined(METAL_ENABLED)
		driver = memnew(RenderingContextDriverMetal);
		device = memnew(RenderingDevice);
#endif
#if defined(VULKAN_ENABLED)
		if (driver == nullptr) {
			driver = memnew(RenderingContextDriverVulkan);
			device = memnew(RenderingDevice);
		}
#endif
		if (driver != nullptr && device != nullptr) {
			Error err = driver->initialize();
			if (err == OK) {
				err = device->initialize(driver);
			}
			if (err != OK) {
				memdelete(device);
				memdelete(driver);
				device = nullptr;
				driver = nullptr;
			}
		}
	}
	if (device == nullptr) {
		return false;
	}
	rd = device;
	rcd = driver;

	RD::SamplerState ss;
	ss.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	ss.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	ss.mag_filter = RD::SAMPLER_FILTER_NEAREST;
	ss.min_filter = RD::SAMPLER_FILTER_NEAREST;
	ss.mip_filter = RD::SAMPLER_FILTER_NEAREST;
	sampler = rd->sampler_create(ss);

	Ref<RDShaderFile> file;
	file.instantiate();
	Error err = file->parse_versions_from_text(upscale_gpu_shader_glsl);
	if (err != OK) {
		file->print_errors("Texture upscale shader");
		return false;
	}
	for (int i = 0; i < PASS_MIP; i++) {
		shaders[i] = rd->shader_create_from_spirv(file->get_spirv_stages(PASS_NAMES[i]));
		if (shaders[i].is_null()) {
			WARN_PRINT(String("TextureUpscaler: the graphics card could not build the shader ") + PASS_NAMES[i] + "; the CPU is used.");
			return false;
		}
		pipelines[i] = rd->compute_pipeline_create(shaders[i]);
		if (pipelines[i].is_null()) {
			return false;
		}
	}

	// The compression is optional: without it the result is simply left uncompressed.
	Ref<RDShaderFile> compress_file;
	compress_file.instantiate();
	compress_ready = compress_file->parse_versions_from_text(compress_gpu_shader_glsl) == OK;
	for (int i = PASS_MIP; i < PASS_COUNT && compress_ready; i++) {
		shaders[i] = rd->shader_create_from_spirv(compress_file->get_spirv_stages(PASS_NAMES[i]));
		if (shaders[i].is_valid()) {
			pipelines[i] = rd->compute_pipeline_create(shaders[i]);
		}
		compress_ready = shaders[i].is_valid() && pipelines[i].is_valid();
	}
	if (!compress_ready) {
		print_verbose("TextureUpscaler: the compression shaders could not be built; results are not compressed on the graphics card.");
	}
	return true;
}

static void free_on_gpu_thread() {
	if (rd == nullptr) {
		return;
	}
	for (int i = 0; i < PASS_COUNT; i++) {
		if (shaders[i].is_valid()) {
			rd->free_rid(shaders[i]);
			shaders[i] = RID();
			pipelines[i] = RID();
		}
	}
	if (sampler.is_valid()) {
		rd->free_rid(sampler);
		sampler = RID();
	}
	memdelete(rd);
	rd = nullptr;
	if (rcd != nullptr) {
		memdelete(rcd);
		rcd = nullptr;
	}
}

static Ref<Image> run_job(const Ref<Image> &p_image, const TextureUpscaleGPU::Settings &p_settings);

static void gpu_thread_main(void *) {
	if (init_on_gpu_thread()) {
		device_ready = true;
	} else {
		free_on_gpu_thread();
	}
	init_done.post();
	if (!device_ready) {
		return;
	}
	while (true) {
		job_available.wait();
		Job *job = nullptr;
		{
			MutexLock lock(queue_mutex);
			if (queue.is_empty()) {
				continue;
			}
			job = queue[0];
			queue.remove_at(0);
		}
		if (job->quit) {
			job->done.post();
			break;
		}
		job->result = run_job(job->image, job->settings);
		job->done.post();
	}
	free_on_gpu_thread();
	device_ready = false;
}

bool TextureUpscaleGPU::initialize() {
	MutexLock lock(gpu_mutex);
	if (tried_init) {
		return device_ready;
	}
	tried_init = true;
	gpu_thread.start(gpu_thread_main, nullptr);
	init_done.wait();
	if (!device_ready) {
		gpu_thread.wait_to_finish();
	}
	return device_ready;
}

bool TextureUpscaleGPU::is_available() {
	MutexLock lock(gpu_mutex);
	return device_ready;
}

Ref<Image> TextureUpscaleGPU::upscale(const Ref<Image> &p_image, const Settings &p_settings) {
	{
		MutexLock lock(gpu_mutex);
		if (!device_ready) {
			return Ref<Image>();
		}
	}
	Job job;
	job.image = p_image;
	job.settings = p_settings;
	{
		MutexLock lock(queue_mutex);
		if (!accepting_jobs) {
			return Ref<Image>(); // The game is quitting: the CPU path takes over, nothing waits for a dead thread.
		}
		queue.push_back(&job);
	}
	job_available.post();
	job.done.wait();
	return job.result;
}

static Ref<Image> run_job(const Ref<Image> &p_image, const TextureUpscaleGPU::Settings &p_settings) {
	if (rd == nullptr || p_image.is_null() || p_image->get_format() != Image::FORMAT_RGBA8) {
		return Ref<Image>();
	}
	const int w = p_image->get_width();
	const int h = p_image->get_height();
	const int s = p_settings.scale;
	const int w2 = w * s;
	const int h2 = h * s;
	if (w2 > 16384 || h2 > 16384) {
		return Ref<Image>();
	}

	const BitField<RD::TextureUsageBits> sampled_and_stored = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT;
	RID src = make_texture(RD::DATA_FORMAT_R8G8B8A8_UNORM, w, h, RD::TEXTURE_USAGE_SAMPLING_BIT, p_image->get_data());
	RID tmp = make_texture(RD::DATA_FORMAT_R16G16B16A16_SFLOAT, w2, h, sampled_and_stored);
	RID up = make_texture(RD::DATA_FORMAT_R16G16B16A16_SFLOAT, w2, h2, sampled_and_stored);
	const bool sharpen = p_settings.sharpen > 0.0f;
	RID blur = sharpen ? make_texture(RD::DATA_FORMAT_R16G16B16A16_SFLOAT, w2, h2, sampled_and_stored) : RID();
	RID out = make_texture(RD::DATA_FORMAT_R8G8B8A8_UNORM, w2, h2, sampled_and_stored | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT);

	Ref<Image> result;
	LocalVector<RID> sets; // Freed first: they refer to the textures.
	LocalVector<RID> to_free; // Mip levels and the block buffer.
	if (src.is_valid() && tmp.is_valid() && up.is_valid() && out.is_valid() && (!sharpen || blur.is_valid())) {
		const float sigma = 0.75f * s;
		const int wrap = p_settings.tileable ? 1 : 0;
		const float grain = p_settings.grain_amplitude * noise_inverse_std();

		struct Dispatch {
			Pass pass;
			RID set;
			PushConstant pc;
			CompressPushConstant cpc;
			int groups_x;
			int groups_y;
		};
		LocalVector<Dispatch> dispatches;
		auto add = [&](Pass p_pass, Vector<RD::Uniform> p_uniforms, int p_sw, int p_sh, int p_dw, int p_dh, bool p_use_blur) {
			Dispatch d;
			d.pass = p_pass;
			d.set = rd->uniform_set_create(p_uniforms, shaders[p_pass], 0);
			d.pc = PushConstant();
			d.pc.src_size[0] = p_sw;
			d.pc.src_size[1] = p_sh;
			d.pc.dst_size[0] = p_dw;
			d.pc.dst_size[1] = p_dh;
			d.pc.scale = s;
			d.pc.wrap = wrap;
			d.pc.use_blur = p_use_blur ? 1 : 0;
			d.pc.normals = p_settings.normals ? 1 : 0;
			d.pc.sharpen = p_settings.sharpen;
			d.pc.sigma = sigma;
			d.pc.grain_amplitude = grain;
			d.groups_x = (p_dw + 7) / 8;
			d.groups_y = (p_dh + 7) / 8;
			dispatches.push_back(d);
		};
		add(PASS_LANCZOS_H, { sampled(0, src), stored(2, tmp) }, w, h, w2, h, false);
		add(PASS_LANCZOS_V, { sampled(0, tmp), stored(2, up) }, w2, h, w2, h2, false);
		if (sharpen) {
			add(PASS_BLUR_H, { sampled(0, up), stored(2, blur) }, w2, h2, w2, h2, false);
		}
		add(PASS_FINAL, { sampled(0, up), sampled(1, sharpen ? blur : up), stored(2, out) }, w2, h2, w2, h2, sharpen);
		const int upscale_dispatches = dispatches.size();

		// The last step on the same card: the mip chain and the block compression.
		const bool compress = p_settings.compress != TextureUpscaleGPU::COMPRESS_NONE && compress_ready;
		RID block_buffer;
		int total_uints = 0;
		bool compress_ok = compress;
		if (compress) {
			const int uints_per_block = p_settings.compress == TextureUpscaleGPU::COMPRESS_BC1 ? 2 : 4;
			auto add_compress = [&](Pass p_pass, Vector<RD::Uniform> p_uniforms, int p_sw, int p_sh, int p_dw, int p_dh, int p_offset) {
				Dispatch d;
				d.pass = p_pass;
				d.set = rd->uniform_set_create(p_uniforms, shaders[p_pass], 0);
				d.cpc.src_size[0] = p_sw;
				d.cpc.src_size[1] = p_sh;
				d.cpc.dst_size[0] = p_dw;
				d.cpc.dst_size[1] = p_dh;
				d.cpc.mode = p_settings.compress == TextureUpscaleGPU::COMPRESS_BC1 ? 0 : (p_settings.compress == TextureUpscaleGPU::COMPRESS_BC3 ? 1 : 2);
				d.cpc.normals = p_settings.normals ? 1 : 0;
				d.cpc.offset = p_offset;
				d.cpc.row_offset = 0;
				d.groups_x = (p_dw + 7) / 8;
				d.groups_y = (p_dh + 7) / 8;
				dispatches.push_back(d);
			};

			LocalVector<RID> levels;
			LocalVector<Size2i> sizes;
			levels.push_back(out);
			sizes.push_back(Size2i(w2, h2));
			while (sizes[sizes.size() - 1].x > 1 || sizes[sizes.size() - 1].y > 1) {
				const Size2i prev = sizes[sizes.size() - 1];
				const Size2i next(MAX(1, prev.x / 2), MAX(1, prev.y / 2));
				RID level = make_texture(RD::DATA_FORMAT_R8G8B8A8_UNORM, next.x, next.y, sampled_and_stored);
				if (level.is_null()) {
					compress_ok = false;
					break;
				}
				to_free.push_back(level);
				add_compress(PASS_MIP, { sampled(0, levels[levels.size() - 1]), stored(1, level) }, prev.x, prev.y, next.x, next.y, 0);
				levels.push_back(level);
				sizes.push_back(next);
			}
			if (compress_ok) {
				LocalVector<int> offsets;
				for (const Size2i &size : sizes) {
					offsets.push_back(total_uints);
					total_uints += MAX(1, (size.x + 3) / 4) * MAX(1, (size.y + 3) / 4) * uints_per_block;
				}
				block_buffer = rd->storage_buffer_create((uint32_t)total_uints * 4);
				compress_ok = block_buffer.is_valid();
				if (compress_ok) {
					to_free.push_back(block_buffer);
					RD::Uniform buffer_uniform;
					buffer_uniform.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER;
					buffer_uniform.binding = 1;
					buffer_uniform.append_id(block_buffer);
					for (uint32_t i = 0; i < levels.size(); i++) {
						add_compress(PASS_ENCODE, { sampled(0, levels[i]), buffer_uniform }, sizes[i].x, sizes[i].y, MAX(1, (sizes[i].x + 3) / 4), MAX(1, (sizes[i].y + 3) / 4), offsets[i]);
					}
				}
			}
		}

		bool sets_ok = true;
		for (const Dispatch &d : dispatches) {
			sets_ok = sets_ok && d.set.is_valid();
			sets.push_back(d.set);
		}
		if (sets_ok) {
			// Compression is only attempted when every set was built; without it the plain image is read back.
			const int run_count = compress_ok ? (int)dispatches.size() : upscale_dispatches;
			// Small textures go to the card in one piece. A big one is cut into bands of rows, each its own short
			// submit with a pause after it, so that the game's own frames are never stuck behind a long job.
			const bool banded = p_settings.tile_pixels > 0 && (int64_t)w2 * h2 > p_settings.tile_pixels;
			RD::ComputeListID list = RD::INVALID_ID;
			if (!banded) {
				list = rd->compute_list_begin();
			}
			for (int i = 0; i < run_count; i++) {
				Dispatch &d = dispatches[i];
				const bool compress_pass = d.pass >= PASS_MIP;
				const int width = compress_pass ? d.cpc.dst_size[0] : d.pc.dst_size[0];
				int bands_groups = d.groups_y;
				if (banded) {
					bands_groups = MAX(1, (int)(p_settings.tile_pixels / ((int64_t)MAX(width, 1) * 8)));
				}
				for (int first = 0; first < d.groups_y; first += bands_groups) {
					const int count = MIN(bands_groups, d.groups_y - first);
					if (compress_pass) {
						d.cpc.row_offset = first * 8;
					} else {
						d.pc.row_offset = first * 8;
					}
					if (banded) {
						list = rd->compute_list_begin();
					}
					rd->compute_list_bind_compute_pipeline(list, pipelines[d.pass]);
					rd->compute_list_bind_uniform_set(list, d.set, 0);
					if (compress_pass) {
						rd->compute_list_set_push_constant(list, &d.cpc, sizeof(CompressPushConstant));
					} else {
						rd->compute_list_set_push_constant(list, &d.pc, sizeof(PushConstant));
					}
					rd->compute_list_dispatch(list, d.groups_x, count, 1);
					if (banded) {
						rd->compute_list_end();
						rd->submit();
						rd->sync();
						OS::get_singleton()->delay_usec(500);
					} else {
						rd->compute_list_add_barrier(list);
					}
				}
			}
			if (!banded) {
				rd->compute_list_end();
				rd->submit();
				rd->sync();
			}
			if (compress_ok) {
				Vector<uint8_t> data = rd->buffer_get_data(block_buffer);
				if (data.size() == (int64_t)total_uints * 4) {
					Image::Format format = Image::FORMAT_DXT1;
					if (p_settings.compress == TextureUpscaleGPU::COMPRESS_BC3) {
						format = Image::FORMAT_DXT5;
					} else if (p_settings.compress == TextureUpscaleGPU::COMPRESS_BC5) {
						format = Image::FORMAT_RGTC_RG;
					}
					result = Image::create_from_data(w2, h2, true, format, data);
				}
			}
			if (result.is_null()) {
				Vector<uint8_t> data = rd->texture_get_data(out, 0);
				if (data.size() == (int64_t)w2 * h2 * 4) {
					result = Image::create_from_data(w2, h2, false, Image::FORMAT_RGBA8, data);
				}
			}
		}
	}
	for (RID r : sets) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	for (RID r : to_free) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	for (RID r : { src, tmp, up, blur, out }) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	return result;
}

void TextureUpscaleGPU::free_device() {
	MutexLock lock(gpu_mutex);
	if (!tried_init || !device_ready) {
		return;
	}
	Job job;
	job.quit = true;
	{
		// Jobs that are already queued still run first; later ones are refused (see upscale()).
		MutexLock queue_lock(queue_mutex);
		accepting_jobs = false;
		queue.push_back(&job);
	}
	job_available.post();
	job.done.wait();
	gpu_thread.wait_to_finish();
}

#endif // TEXTURE_UPSCALE_GPU
