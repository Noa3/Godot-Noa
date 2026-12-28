/**************************************************************************/
/*  xess_plugin.h                                                         */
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

// Intel XeSS Super Resolution as an UpscalerPlugin, on top of Intel's XeSS SDK (Vulkan).
//
// This package contains no Intel binary. The SDK (headers: MIT, libxess.dll: Intel Simplified Software License)
// is downloaded by build.py; see ../README.md. Windows only: Intel publishes the Vulkan backend as libxess.dll.

#include <godot_cpp/classes/upscaler_plugin.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <vector>

struct _xess_context_handle_t;

namespace godot {

class XeSSPlugin : public UpscalerPlugin {
	GDCLASS(XeSSPlugin, UpscalerPlugin)

	struct ViewState {
		_xess_context_handle_t *xess = nullptr;
		bool reverse_depth = false;
	};

	struct Context {
		Vector2i render_size;
		Vector2i target_size;
		int quality = 0; // xess_quality_settings_t
		std::vector<ViewState> views;
		bool failed = false;
	};

	bool initialized = false;
	// Used to ask XeSS for resolutions before any viewport exists.
	_xess_context_handle_t *probe = nullptr;
	int64_t vk_instance = 0;
	int64_t vk_physical_device = 0;
	int64_t vk_device = 0;
	std::vector<Context *> contexts;

	bool _init_view(Context *p_context, ViewState &p_view, bool p_reverse_depth);
	void _release_view(ViewState &p_view);
	void _wait_idle() const;

protected:
	static void _bind_methods() {}

public:
	String _get_name() const override;
	String _get_display_name() const override;
	int32_t _get_features() const override;
	String _get_license_notice() const override;
	String _get_license_url() const override;
	PackedStringArray _get_vulkan_instance_extensions() const override;
	PackedStringArray _get_vulkan_device_extensions(int64_t p_instance, int64_t p_physical_device) const override;
	PackedStringArray _get_vulkan_device_features() const override;
	bool _initialize(const Dictionary &p_device_info) override;
	void _shutdown() override;
	Vector2i _get_render_size(const Vector2i &p_target_size, float p_scale) const override;
	int64_t _create_context(const Dictionary &p_info) override;
	void _destroy_context(int64_t p_context) override;
	bool _needs_decoded_motion_vectors() const override;
	void _evaluate(int64_t p_context, const Dictionary &p_params) override;
	bool _is_ready(int64_t p_context) const override;
};

} // namespace godot
