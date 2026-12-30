/**************************************************************************/
/*  test_cloud_layer.cpp                                                  */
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

TEST_FORCE_LINK(test_cloud_layer)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_ATMOSPHERE_ENABLED

#include "core/os/os.h"

#include "modules/atmosphere/cloud_layer.h"

namespace TestCloudLayer {

TEST_CASE("[CloudLayer] get_cover_in_direction limits the number of steps") {
	Ref<CloudLayer> layer;
	layer.instantiate();

	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	const float cover = layer->get_cover_in_direction(Vector3(0, 1, 0), 50000000);
	const uint64_t elapsed = OS::get_singleton()->get_ticks_msec() - start;

	CHECK(cover >= 0.0f);
	CHECK(cover <= 1.0f);

	const float depth = layer->get_optical_depth(Vector3(), Vector3(0, 1, 0), 50000000);
	CHECK(depth >= 0.0f);
	const uint64_t total = OS::get_singleton()->get_ticks_msec() - start;
	// Without a limit this marches fifty million samples per call.
	CHECK(elapsed < 3000);
	CHECK(total < 6000);
}

} // namespace TestCloudLayer

#endif // MODULE_ATMOSPHERE_ENABLED
