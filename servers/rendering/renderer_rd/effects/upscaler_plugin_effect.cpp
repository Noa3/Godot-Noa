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

void UpscalerPluginEffect::upscale(UpscalerPluginContext *p_context, const UpscalerPluginContext::Parameters &p_params) {
	ERR_FAIL_NULL(p_context);
	ERR_FAIL_COND(p_context->plugin.is_null());

	if (p_context->needs_decoded_motion_vectors) {
		_decode_motion_vectors(p_params);
	}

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
