/**************************************************************************/
/*  test_gpu_selection.cpp                                               */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_gpu_selection)

#include "servers/rendering/rendering_context_driver.h"

namespace TestGPUSelection {

using Device = RenderingContextDriver::Device;

static Device make_device(RenderingContextDriver::DeviceType p_type, uint64_t p_memory_mib) {
	Device device;
	device.type = p_type;
	device.memory_size = p_memory_mib * 1024 * 1024;
	return device;
}

static Vector<bool> all_usable(int p_count) {
	Vector<bool> usable;
	for (int i = 0; i < p_count; i++) {
		usable.push_back(true);
	}
	return usable;
}

TEST_CASE("[RenderingContextDriver] Automatic GPU choice") {
	SUBCASE("No devices") {
		Vector<Device> devices;
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(0), false) == -1);
	}

	SUBCASE("Two discrete cards: the one with more memory wins, whatever the listing order") {
		Vector<Device> devices; // RTX 3080 (10 GB), RTX 5090 (32 GB).
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 10240));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 32768));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(2), false) == 1);

		Vector<Device> reversed;
		reversed.push_back(devices[1]);
		reversed.push_back(devices[0]);
		CHECK(RenderingContextDriver::pick_best_device(reversed, all_usable(2), false) == 0);
	}

	SUBCASE("Discrete stays ahead of integrated, even if the integrated GPU reports more shared memory") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU, 65536));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 8192));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(2), false) == 1);
	}

	SUBCASE("Integrated is preferred when the user asks for it") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 32768));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU, 2048));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(2), true) == 1);
	}

	SUBCASE("Equal memory: the device listed first wins") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 10240));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 10240));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(2), false) == 0);
	}

	SUBCASE("Unknown memory (0) keeps the old behavior: the first device of the type wins") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 0));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 0));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(2), false) == 0);
	}

	SUBCASE("Devices that can't present are skipped") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU, 32768));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU, 2048));
		Vector<bool> usable;
		usable.push_back(false);
		usable.push_back(true);
		CHECK(RenderingContextDriver::pick_best_device(devices, usable, false) == 1);

		usable.write[1] = false;
		CHECK(RenderingContextDriver::pick_best_device(devices, usable, false) == -1);
	}

	SUBCASE("Software and other devices rank last") {
		Vector<Device> devices;
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_CPU, 65536));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_OTHER, 65536));
		devices.push_back(make_device(RenderingContextDriver::DEVICE_TYPE_VIRTUAL_GPU, 1024));
		CHECK(RenderingContextDriver::pick_best_device(devices, all_usable(3), false) == 2);
	}
}

} // namespace TestGPUSelection
