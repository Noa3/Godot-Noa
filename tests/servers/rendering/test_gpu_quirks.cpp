/**************************************************************************/
/*  test_gpu_quirks.cpp                                                   */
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

TEST_FORCE_LINK(test_gpu_quirks)

#include "servers/rendering/gpu_quirks.h"

namespace TestGpuQuirks {

TEST_CASE("[GpuQuirks] Adreno model from the device name") {
	CHECK(GpuQuirks::adreno_model("Adreno (TM) 618") == 618);
	CHECK(GpuQuirks::adreno_model("Adreno (TM) 619") == 619);
	CHECK(GpuQuirks::adreno_model("Adreno (TM) 642L") == 642);
	CHECK(GpuQuirks::adreno_model("Adreno 660") == 660);
	CHECK(GpuQuirks::adreno_model("Qualcomm Adreno (TM) 730") == 730);
	CHECK(GpuQuirks::adreno_model("ADRENO (TM) 610") == 610);
	CHECK(GpuQuirks::adreno_model("Mali-G78") == 0);
	CHECK(GpuQuirks::adreno_model("NVIDIA GeForce RTX 5090") == 0);
	CHECK(GpuQuirks::adreno_model("Adreno") == 0);
	CHECK(GpuQuirks::adreno_model("") == 0);
	// Mesa's open driver is a different stack.
	CHECK(GpuQuirks::adreno_model("Turnip Adreno (TM) 618") == 0);
}

TEST_CASE("[GpuQuirks] Auto mode only touches Adreno 6xx") {
	CHECK(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 618"));
	CHECK(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 619"));
	CHECK(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 642L"));
	CHECK(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 650"));
	CHECK(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 660"));
	// Newer and older families, other vendors and the open driver keep their ubershaders.
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 730"));
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 740"));
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(true, "Adreno (TM) 540"));
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(true, "Turnip Adreno (TM) 618"));
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(false, "Adreno (TM) 618"));
	CHECK_FALSE(GpuQuirks::auto_disable_ubershaders(false, "Mali-G78"));
}

TEST_CASE("[GpuQuirks] A few failed builds are tolerated, a stream of them is not") {
	GpuQuirks::UbershaderHealth health;
	for (uint32_t i = 0; i < GpuQuirks::UbershaderHealth::FAILURE_LIMIT - 1; i++) {
		CHECK_FALSE(health.record(false));
	}
	// Successes do not reset the count: the pipelines that work are not the problem.
	CHECK_FALSE(health.record(true));
	CHECK_FALSE(health.given_up);
	// The limit is reported exactly once.
	CHECK(health.record(false));
	CHECK(health.given_up);
	CHECK_FALSE(health.record(false));
}

TEST_CASE("[GpuQuirks] The quirks key contains the driver") {
	CHECK(GpuQuirks::quirks_key(" Adreno (TM) 618 ", "abc-driver-1") == "Adreno (TM) 618|abc-driver-1");
	CHECK(GpuQuirks::quirks_key("Adreno (TM) 618", "abc-driver-1") != GpuQuirks::quirks_key("Adreno (TM) 618", "abc-driver-2"));
}

} // namespace TestGpuQuirks
