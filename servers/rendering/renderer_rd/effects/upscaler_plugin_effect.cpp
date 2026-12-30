/**************************************************************************/
/*  upscaler_plugin_effect.cpp                                            */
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

#include "upscaler_plugin_effect.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/image.h"
#include "core/math/math_funcs.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_device.h"

using namespace RendererRD;

// Native image layouts that the render graph leaves the textures in during the callback.
static constexpr int64_t VK_IMAGE_LAYOUT_GENERAL_VALUE = 1;
static constexpr int64_t VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL_VALUE = 5;

UpscalerPluginContext::~UpscalerPluginContext() {
	if (plugin.is_valid() && handle != 0) {
		plugin->destroy_context(handle);
	}
}

UpscalerPluginEffect::UpscalerPluginEffect() {
	Vector<String> modes;
	modes.push_back("\n");
	shaders.mvec_decode_shader.initialize(modes, "");
	shaders.mvec_decode_version = shaders.mvec_decode_shader.version_create();
	shaders.mvec_decode_pipeline = RD::get_singleton()->compute_pipeline_create(shaders.mvec_decode_shader.version_get_shader(shaders.mvec_decode_version, 0));
	RD::get_singleton()->set_resource_name(shaders.mvec_decode_pipeline, "Upscaler Plugin Motion Vector Decode Pipeline");
}

UpscalerPluginEffect::~UpscalerPluginEffect() {
	shaders.mvec_decode_shader.version_free(shaders.mvec_decode_version);
}

UpscalerPluginContext *UpscalerPluginEffect::create_context(const Ref<UpscalerPlugin> &p_plugin, const Size2i &p_internal_size, const Size2i &p_target_size, uint32_t p_view_count) {
	ERR_FAIL_COND_V(p_plugin.is_null(), nullptr);

	Dictionary info;
	info["render_size"] = Vector2i(p_internal_size);
	info["target_size"] = Vector2i(p_target_size);
	info["view_count"] = (int)p_view_count;
	info["features"] = (int)UpscalerPlugin::FEATURE_UPSCALING;

	int64_t handle = p_plugin->create_context(info);
	if (handle == 0) {
		WARN_PRINT_ONCE(vformat("Upscaler plugin '%s' could not create a context for %dx%d -> %dx%d.", p_plugin->get_name(), p_internal_size.x, p_internal_size.y, p_target_size.x, p_target_size.y));
		return nullptr;
	}

	UpscalerPluginContext *context = memnew(UpscalerPluginContext);
	context->plugin = p_plugin;
	context->handle = handle;
	context->render_size = p_internal_size;
	context->target_size = p_target_size;
	context->needs_decoded_motion_vectors = p_plugin->needs_decoded_motion_vectors();
	context->view_slots.resize(MAX(p_view_count, 1u));
	for (int i = 0; i < context->view_slots.size(); i++) {
		context->view_slots.write[i].context = context;
	}
	return context;
}

bool UpscalerPluginEffect::is_ready(UpscalerPluginContext *p_context) const {
	return p_context && p_context->plugin->is_ready(p_context->handle);
}

Dictionary UpscalerPluginEffect::_texture_info(RID p_texture, bool p_writable) {
	RD *rd = RD::get_singleton();
	RD::TextureFormat texture_format = rd->texture_get_format(p_texture);

	Dictionary ret;
	ret["image"] = (int64_t)rd->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE, p_texture);
	ret["view"] = (int64_t)rd->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE_VIEW, p_texture);
	ret["memory"] = (int64_t)rd->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE_DEVICE_MEMORY, p_texture);
	ret["native_format"] = (int64_t)rd->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE_DATA_FORMAT, p_texture);
	ret["usage_flags"] = (int64_t)rd->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE_USAGE_FLAGS, p_texture);
	ret["width"] = (int)texture_format.width;
	ret["height"] = (int)texture_format.height;
	ret["layers"] = (int)texture_format.array_layers;
	ret["mipmaps"] = (int)texture_format.mipmaps;
	// Vulkan layout the render graph leaves the image in while the plugin runs.
	ret["layout"] = p_writable ? VK_IMAGE_LAYOUT_GENERAL_VALUE : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL_VALUE;
	return ret;
}

void UpscalerPluginEffect::_decode_motion_vectors(const UpscalerPluginContext::Parameters &p_params) {
	RD::get_singleton()->draw_command_begin_label("Decode Invalid Motion Vectors");
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);

	RD::Uniform u_velocity_image(RD::UNIFORM_TYPE_IMAGE, 0, p_params.velocity);
	RD::Uniform u_depth_texture(RD::UNIFORM_TYPE_TEXTURE, 0, p_params.depth);

	RID shader = shaders.mvec_decode_shader.version_get_shader(shaders.mvec_decode_version, 0);
	ERR_FAIL_COND(shader.is_null());

	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, shaders.mvec_decode_pipeline);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_velocity_image), 0);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_depth_texture), 1);

	RD::TextureFormat texture_format = RD::get_singleton()->texture_get_format(p_params.velocity);

	float push_constants[20];
	push_constants[0] = texture_format.width;
	push_constants[1] = texture_format.height;
	push_constants[2] = 0.0f;
	push_constants[3] = 0.0f;
	memcpy(push_constants + 4, &p_params.reprojection.columns[0].x, sizeof(float) * 16);
	RD::get_singleton()->compute_list_set_push_constant(compute_list, push_constants, sizeof(push_constants));

	RD::get_singleton()->compute_list_dispatch_threads(compute_list, texture_format.width, texture_format.height, 1);
	RD::get_singleton()->compute_list_add_barrier(compute_list);
	RD::get_singleton()->compute_list_end();
	RD::get_singleton()->draw_command_end_label();
}

#ifdef DEBUG_ENABLED
UpscalerPluginEffect::DumpStats UpscalerPluginEffect::_dump_texture(const String &p_dir, int p_request, const String &p_name, RID p_texture, bool p_absolute) {
	DumpStats result;
	RD *rd = RD::get_singleton();
	RD::TextureFormat format = rd->texture_get_format(p_texture);
	const String label = vformat("UPSCALER DUMP %d %s %dx%d format %d:", p_request, p_name, (int)format.width, (int)format.height, (int)format.format);
	if (!(format.usage_bits & RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT)) {
		print_line(label + " cannot be read back (the texture has no copy-from usage; set rendering/scaling_3d/debug/dump_plugin_inputs_readable=true in project.godot).");
		return result;
	}

	int channels = 0;
	int bytes_per_channel = 0;
	enum Kind { KIND_HALF,
		KIND_FLOAT,
		KIND_UNORM8,
		KIND_SNORM8 } kind = KIND_FLOAT;
	switch (format.format) {
		case RD::DATA_FORMAT_R16G16B16A16_SFLOAT:
			channels = 4, bytes_per_channel = 2, kind = KIND_HALF;
			break;
		case RD::DATA_FORMAT_R16G16_SFLOAT:
			channels = 2, bytes_per_channel = 2, kind = KIND_HALF;
			break;
		case RD::DATA_FORMAT_R16_SFLOAT:
			channels = 1, bytes_per_channel = 2, kind = KIND_HALF;
			break;
		case RD::DATA_FORMAT_R32G32B32A32_SFLOAT:
			channels = 4, bytes_per_channel = 4, kind = KIND_FLOAT;
			break;
		case RD::DATA_FORMAT_R32G32_SFLOAT:
			channels = 2, bytes_per_channel = 4, kind = KIND_FLOAT;
			break;
		case RD::DATA_FORMAT_R32_SFLOAT:
		case RD::DATA_FORMAT_D32_SFLOAT:
		case RD::DATA_FORMAT_D32_SFLOAT_S8_UINT: // Only the depth aspect is read back.
			channels = 1, bytes_per_channel = 4, kind = KIND_FLOAT;
			break;
		case RD::DATA_FORMAT_R8G8B8A8_UNORM:
		case RD::DATA_FORMAT_B8G8R8A8_UNORM:
			channels = 4, bytes_per_channel = 1, kind = KIND_UNORM8;
			break;
		case RD::DATA_FORMAT_R8G8B8A8_SNORM:
			channels = 4, bytes_per_channel = 1, kind = KIND_SNORM8;
			break;
		case RD::DATA_FORMAT_R8G8_UNORM:
			channels = 2, bytes_per_channel = 1, kind = KIND_UNORM8;
			break;
		case RD::DATA_FORMAT_R8_UNORM:
			channels = 1, bytes_per_channel = 1, kind = KIND_UNORM8;
			break;
		default:
			print_line(label + " this format is not decoded by the dump.");
			return result;
	}

	Vector<uint8_t> data = rd->texture_get_data(p_texture, 0);
	const int64_t pixels = (int64_t)format.width * format.height;
	if (data.size() < pixels * channels * bytes_per_channel) {
		print_line(vformat("%s read back %d bytes, expected %d.", label, (int)data.size(), (int)(pixels * channels * bytes_per_channel)));
		return result;
	}

	Vector<float> values;
	values.resize(pixels * channels);
	float *out = values.ptrw();
	const uint8_t *in = data.ptr();
	for (int64_t i = 0; i < pixels * channels; i++) {
		switch (kind) {
			case KIND_HALF: {
				uint16_t h;
				memcpy(&h, in + i * 2, 2);
				out[i] = Math::half_to_float(h);
			} break;
			case KIND_FLOAT: {
				memcpy(&out[i], in + i * 4, 4);
			} break;
			case KIND_UNORM8:
				out[i] = in[i] / 255.0f;
				break;
			case KIND_SNORM8:
				out[i] = MAX((int8_t)in[i] / 127.0f, -1.0f);
				break;
		}
	}

	float mins[4] = { 1e30f, 1e30f, 1e30f, 1e30f };
	float maxs[4] = { -1e30f, -1e30f, -1e30f, -1e30f };
	double sums[4] = { 0, 0, 0, 0 };
	int64_t nonfinite = 0;
	for (int64_t i = 0; i < pixels; i++) {
		for (int c = 0; c < channels; c++) {
			float v = out[i * channels + c];
			if (!Math::is_finite(v)) {
				nonfinite++;
				continue;
			}
			mins[c] = MIN(mins[c], v);
			maxs[c] = MAX(maxs[c], v);
			sums[c] += v;
		}
	}
	String stats;
	for (int c = 0; c < channels; c++) {
		stats += vformat(" ch%d[min %.4f max %.4f mean %.4f]", c, mins[c], maxs[c], sums[c] / MAX<int64_t>(pixels, 1));
	}
	print_line(label + stats + vformat(" non-finite values %d", (int)nonfinite));
	result.ok = true;
	result.channels = channels;
	result.non_finite = nonfinite;
	for (int c = 0; c < channels; c++) {
		result.mins[c] = mins[c];
		result.maxs[c] = maxs[c];
		result.means[c] = sums[c] / MAX<int64_t>(pixels, 1);
	}

	// Pictures: colour channels stretched over their common range, alpha (if any) on its own.
	const int colour_channels = MIN(channels, 3);
	float lo = 1e30f, hi = -1e30f;
	for (int c = 0; c < colour_channels; c++) {
		lo = MIN(lo, mins[c]);
		hi = MAX(hi, maxs[c]);
	}
	if (p_absolute) {
		lo = 0.0f;
		hi = 1.0f;
	}
	const float range = hi > lo ? hi - lo : 1.0f;
	Vector<uint8_t> rgb;
	rgb.resize(pixels * 3);
	uint8_t *rgb_ptr = rgb.ptrw();
	for (int64_t i = 0; i < pixels; i++) {
		for (int c = 0; c < 3; c++) {
			float v = (c < colour_channels) ? out[i * channels + c] : lo;
			v = Math::is_finite(v) ? v : lo;
			rgb_ptr[i * 3 + c] = (uint8_t)CLAMP((v - lo) / range * 255.0f + 0.5f, 0.0f, 255.0f);
		}
	}
	Ref<Image> image = Image::create_from_data(format.width, format.height, false, Image::FORMAT_RGB8, rgb);
	image->save_png(p_dir.path_join(vformat("%d_%s.png", p_request, p_name)));
	if (channels == 4) {
		const float a_range = maxs[3] > mins[3] ? maxs[3] - mins[3] : 1.0f;
		Vector<uint8_t> alpha;
		alpha.resize(pixels);
		uint8_t *alpha_ptr = alpha.ptrw();
		for (int64_t i = 0; i < pixels; i++) {
			float v = out[i * channels + 3];
			v = Math::is_finite(v) ? v : mins[3];
			alpha_ptr[i] = (uint8_t)CLAMP((v - mins[3]) / a_range * 255.0f + 0.5f, 0.0f, 255.0f);
		}
		Ref<Image> alpha_image = Image::create_from_data(format.width, format.height, false, Image::FORMAT_L8, alpha);
		alpha_image->save_png(p_dir.path_join(vformat("%d_%s_a.png", p_request, p_name)));
	}
	return result;
}

void UpscalerPluginEffect::_dump_inputs(const UpscalerPluginContext::Parameters &p_params) {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	String dir = ps->globalize_path(ps->get_setting("rendering/scaling_3d/debug/dump_plugin_inputs_path", "user://upscaler_dump"));

	// The frame after a dump: the output still holds what the plugin wrote in the dumped frame (nothing else touches it
	// before this call), so it is written out now. It was filled with a known colour before the plugin ran.
	if (pending_output_dump.is_valid()) {
		const RID output = pending_output_dump;
		const int request = pending_output_request;
		pending_output_dump = RID();
		pending_output_request = 0;
		if (output == p_params.output) {
			DumpStats stats = _dump_texture(dir, request, "output", output, true);
			if (stats.ok) {
				bool unchanged = true;
				bool black = true;
				for (int c = 0; c < MIN(stats.channels, 3); c++) {
					const float sentinel[3] = { 0.25f, 0.5f, 0.75f };
					unchanged = unchanged && Math::abs(stats.mins[c] - sentinel[c]) < 1e-3f && Math::abs(stats.maxs[c] - sentinel[c]) < 1e-3f;
					black = black && stats.maxs[c] <= 1e-4f;
				}
				if (stats.non_finite > 0) {
					print_line(vformat("UPSCALER DUMP %d output verdict: the plugin wrote %d values that are not numbers (NaN or infinity).", request, (int)stats.non_finite));
				} else if (unchanged) {
					print_line(vformat("UPSCALER DUMP %d output verdict: UNCHANGED, the plugin did not write the output at all (it still has the colour the engine filled it with).", request));
				} else if (black) {
					print_line(vformat("UPSCALER DUMP %d output verdict: BLACK, the plugin wrote the output and wrote zeros.", request));
				} else {
					print_line(vformat("UPSCALER DUMP %d output verdict: the plugin wrote a picture (maximum %f).", request, MAX(stats.maxs[0], MAX(stats.maxs[1], stats.maxs[2]))));
				}
			}
		}
	}

	// A new value of the setting is a new request: the inputs of the next frame are written once.
	const int request = ps->get_setting("rendering/scaling_3d/debug/dump_plugin_inputs", 0);
	if (request == 0 || request == last_dump_request) {
		return;
	}
	last_dump_request = request;
	DirAccess::make_dir_recursive_absolute(dir);
	print_line(vformat("UPSCALER DUMP %d: render size %dx%d, target size %dx%d, jitter (%f, %f), reverse depth %s, z near %f, z far %f, fovy %f, delta time %f s, reset %s, view %d", request, p_params.internal_size.x, p_params.internal_size.y, p_params.target_size.x, p_params.target_size.y, p_params.jitter.x, p_params.jitter.y, p_params.reverse_depth ? "yes" : "no", p_params.z_near, p_params.z_far, p_params.fovy, p_params.delta_time, p_params.reset_accumulation ? "yes" : "no", (int)p_params.view));
	_dump_texture(dir, request, "color", p_params.color);
	_dump_texture(dir, request, "depth", p_params.depth);
	_dump_texture(dir, request, "velocity", p_params.velocity);
	if (p_params.exposure.is_valid()) {
		_dump_texture(dir, request, "exposure", p_params.exposure);
	}
	for (const KeyValue<String, RID> &guide : p_params.guides) {
		if (guide.value.is_valid()) {
			_dump_texture(dir, request, guide.key, guide.value);
		}
	}

	// Fill the output with a known colour, so that the next frame's dump can tell "written" from "left alone".
	if (p_params.output.is_valid()) {
		const RD::TextureFormat output_format = RD::get_singleton()->texture_get_format(p_params.output);
		if ((output_format.usage_bits & RD::TEXTURE_USAGE_CAN_COPY_TO_BIT) && (output_format.usage_bits & RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT)) {
			RD::get_singleton()->texture_clear(p_params.output, Color(0.25f, 0.5f, 0.75f, 1.0f), 0, 1, 0, MAX(output_format.array_layers, 1u));
			pending_output_dump = p_params.output;
			pending_output_request = request;
		} else {
			print_line(vformat("UPSCALER DUMP %d output: the output texture cannot be read back or cleared (set rendering/scaling_3d/debug/dump_plugin_inputs_readable=true in project.godot).", request));
		}
	}
}
#endif // DEBUG_ENABLED

void UpscalerPluginEffect::upscale(UpscalerPluginContext *p_context, const UpscalerPluginContext::Parameters &p_params) {
	ERR_FAIL_NULL(p_context);
	ERR_FAIL_COND(p_context->plugin.is_null());

	if (p_context->needs_decoded_motion_vectors) {
		_decode_motion_vectors(p_params);
	}
#ifdef DEBUG_ENABLED
	_dump_inputs(p_params);
#endif // DEBUG_ENABLED

	// Collect the frame data now (render thread). The plugin gets it inside the render graph.
	Dictionary frame;
	frame["device_api"] = RD::get_singleton()->get_device_api_name().to_lower();
	frame["view"] = (int)p_params.view;
	frame["render_size"] = Vector2i(p_params.internal_size);
	frame["target_size"] = Vector2i(p_params.target_size);
	frame["jitter"] = p_params.jitter;
	frame["delta_time"] = p_params.delta_time;
	frame["sharpness"] = p_params.sharpness;
	frame["z_near"] = p_params.z_near;
	frame["z_far"] = p_params.z_far;
	frame["fovy"] = p_params.fovy;
	frame["reverse_depth"] = p_params.reverse_depth;
	frame["reset_accumulation"] = p_params.reset_accumulation;
	frame["reprojection"] = p_params.reprojection;
	frame["cam_projection"] = p_params.cam_projection;
	frame["prev_cam_projection"] = p_params.prev_cam_projection;
	frame["cam_transform"] = p_params.cam_transform;
	frame["prev_cam_transform"] = p_params.prev_cam_transform;
	{
		// The matrices as the GPU uses them: view to clip with the flipped y axis and the reversed depth range.
		Projection correction;
		correction.set_depth_correction(true, true, false);
		frame["view_to_clip"] = correction * p_params.cam_projection;
		frame["world_to_view"] = Projection(p_params.cam_transform.affine_inverse());
	}

	LocalVector<RD::CallbackResource> resources;
	auto add_input = [&](const char *p_key, RID p_rid, Dictionary &r_target, bool p_alias = false) {
		if (p_rid.is_null() || !p_rid.is_valid()) {
			return;
		}
		r_target[p_key] = _texture_info(p_rid, false);
		if (p_alias) {
			// A view of a texture that is already listed: the render graph takes the texture only once.
			return;
		}

		// The render graph accepts each texture only once per callback, so skip one that is already listed.
		// The render graph accepts every resource only once per callback.
		for (const RD::CallbackResource &existing : resources) {
			if (existing.rid == p_rid) {
				return;
			}
		}
		RD::CallbackResource res;
		res.rid = p_rid;
		res.usage = RD::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE;
		resources.push_back(res);
	};

	add_input("color", p_params.color, frame);
	add_input("depth", p_params.depth, frame);
	add_input("velocity", p_params.velocity, frame);
	// The reactive mask is the alpha channel of the color buffer, seen through another view.
	add_input("reactive", p_params.reactive, frame, true);
	add_input("exposure", p_params.exposure, frame);

	Dictionary guides;
	for (const KeyValue<String, RID> &guide : p_params.guides) {
		add_input(guide.key.utf8().get_data(), guide.value, guides);
	}
	frame["guides"] = guides;

	ERR_FAIL_COND(p_params.output.is_null());
	frame["output"] = _texture_info(p_params.output, true);
	RD::CallbackResource output_res;
	output_res.rid = p_params.output;
	output_res.usage = RD::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE;
	resources.push_back(output_res);

	ERR_FAIL_INDEX(p_params.view, (uint32_t)p_context->view_slots.size());
	UpscalerPluginContext::ViewSlot &slot = p_context->view_slots.write[p_params.view];
	slot.params = frame;
	RD::get_singleton()->driver_callback_add((RDD::DriverCallback)UpscalerPluginEffect::_graph_callback, &slot, VectorView<RD::CallbackResource>(resources.ptr(), resources.size()));
}

void UpscalerPluginEffect::_graph_callback(RenderingDeviceDriver *p_driver, RDD::CommandBufferID p_command_buffer, void *p_userdata) {
	UpscalerPluginContext::ViewSlot *slot = (UpscalerPluginContext::ViewSlot *)p_userdata;
	Dictionary params = slot->params;
	params["command_buffer"] = (int64_t)(uintptr_t)p_driver->command_buffer_get_native_handle(p_command_buffer);
	slot->context->plugin->evaluate(slot->context->handle, params);
}
