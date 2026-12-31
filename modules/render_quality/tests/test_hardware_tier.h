/**************************************************************************/
/*  test_hardware_tier.h                                                  */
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

#include "../hardware_tier.h"
#include "../render_quality.h"

#include "servers/rendering/rendering_server.h"
#include "tests/test_macros.h"

namespace TestHardwareTier {

static HardwareTier::Info make(HardwareTier::Method p_method, HardwareTier::Device p_device, int64_t p_vram_mb, int64_t p_ram_mb, int p_cores) {
	HardwareTier::Info info;
	info.method = p_method;
	info.device = p_device;
	info.video_memory_mb = p_vram_mb;
	info.ram_mb = p_ram_mb;
	info.cores = p_cores;
	return info;
}

TEST_CASE("[HardwareTier] Dedicated cards follow their memory") {
	using H = HardwareTier;
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 32000, 64000, 32)) == H::LEVEL_ULTRA);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 12288, 32000, 16)) == H::LEVEL_ULTRA);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 10240, 32000, 16)) == H::LEVEL_HIGH);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 8192, 16000, 8)) == H::LEVEL_HIGH);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 4096, 16000, 8)) == H::LEVEL_MEDIUM);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 2048, 16000, 8)) == H::LEVEL_LOW);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 0, 16000, 8)) == H::LEVEL_MEDIUM);
}

TEST_CASE("[HardwareTier] Integrated graphics start low, only the Mobile renderer on a large machine gets Medium") {
	using H = HardwareTier;
	// Forward+: RAM and cores do not matter (a 16-core CPU can have a 2-unit iGPU that reports 42 GB of "device memory").
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_INTEGRATED, 512, 8192, 4)) == H::LEVEL_LOW);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_INTEGRATED, 512, 16384, 16)) == H::LEVEL_LOW);
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_INTEGRATED, 42985, 65536, 32)) == H::LEVEL_LOW);
	// Mobile renderer.
	CHECK(H::recommend(make(H::METHOD_MOBILE, H::DEVICE_INTEGRATED, 42985, 65536, 32)) == H::LEVEL_MEDIUM);
	CHECK(H::recommend(make(H::METHOD_MOBILE, H::DEVICE_INTEGRATED, 512, 16384, 4)) == H::LEVEL_LOW);
	CHECK(H::recommend(make(H::METHOD_MOBILE, H::DEVICE_INTEGRATED, 512, 8192, 16)) == H::LEVEL_LOW);
	// Compatibility renderer (Intel graphics recognized by name): Low.
	CHECK(H::recommend(make(H::METHOD_COMPATIBILITY, H::DEVICE_INTEGRATED, 0, 32768, 16)) == H::LEVEL_LOW);
}

TEST_CASE("[HardwareTier] Software rendering, web and phones") {
	using H = HardwareTier;
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_SOFTWARE, 0, 64000, 32)) == H::LEVEL_LOW);

	H::Info web = make(H::METHOD_COMPATIBILITY, H::DEVICE_UNKNOWN, 0, 0, 4);
	web.web = true;
	CHECK(H::recommend(web) == H::LEVEL_LOW);

	H::Info phone = make(H::METHOD_MOBILE, H::DEVICE_INTEGRATED, 0, 12000, 8);
	phone.mobile_os = true;
	CHECK(H::recommend(phone) == H::LEVEL_MEDIUM);
	phone.ram_mb = 6000;
	CHECK(H::recommend(phone) == H::LEVEL_LOW);
	phone.ram_mb = 12000;
	phone.method = H::METHOD_COMPATIBILITY;
	CHECK(H::recommend(phone) == H::LEVEL_LOW);
}

TEST_CASE("[HardwareTier] Caps by renderer and RAM, and a reason is given") {
	using H = HardwareTier;
	// The Mobile and Compatibility renderers have no Ultra.
	CHECK(H::recommend(make(H::METHOD_MOBILE, H::DEVICE_DISCRETE, 24000, 64000, 32)) == H::LEVEL_HIGH);
	CHECK(H::recommend(make(H::METHOD_COMPATIBILITY, H::DEVICE_DISCRETE, 24000, 64000, 32)) == H::LEVEL_HIGH);
	// Little RAM wins over a big card.
	String reason;
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 24000, 2048, 32), &reason) == H::LEVEL_LOW);
	CHECK(reason.contains("RAM"));
	// Unknown RAM (0) does not cap.
	CHECK(H::recommend(make(H::METHOD_FORWARD_PLUS, H::DEVICE_DISCRETE, 24000, 0, 32), &reason) == H::LEVEL_ULTRA);
	CHECK(!reason.is_empty());
	// Unknown device on a desktop: the middle level.
	CHECK(H::recommend(make(H::METHOD_COMPATIBILITY, H::DEVICE_UNKNOWN, 0, 16000, 8)) == H::LEVEL_MEDIUM);
}

TEST_CASE("[HardwareTier][RenderQuality] The singleton describes this device") {
	RenderQuality *rq = RenderQuality::get_singleton();
	REQUIRE(rq != nullptr);
	const RenderQuality::Level level = rq->get_recommended_level();
	CHECK(level >= RenderQuality::LEVEL_LOW);
	CHECK(level <= RenderQuality::LEVEL_ULTRA);
	const Dictionary summary = rq->get_hardware_summary();
	CHECK(summary.has("adapter_name"));
	CHECK(summary.has("rendering_method"));
	CHECK(summary.has("device_type"));
	CHECK(summary.has("cores"));
	CHECK(int(summary["recommended_level"]) == int(level));
	CHECK(!String(summary["reason"]).is_empty());
#ifdef RD_ENABLED
	if (RenderingServer::get_singleton()->get_rendering_device()) {
		CHECK(summary.has("device_api"));
		CHECK(summary.has("host_visible_video_memory"));
		CHECK(summary.has("resizable_bar"));
		CHECK(!String(summary["resizable_bar_reason"]).is_empty());
		CHECK(summary.has("subgroup_size"));
	}
#endif
}

} // namespace TestHardwareTier
