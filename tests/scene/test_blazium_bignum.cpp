/**************************************************************************/
/*  test_blazium_bignum.cpp                                               */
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

TEST_FORCE_LINK(test_blazium_bignum)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_CLICKERTOOLS_ENABLED

#include "modules/clickertools/clickertools_bignum.h"

namespace TestBlaziumBigNum {

TEST_CASE("[BlaziumBigNum] Extreme print precisions do not break formatting") {
	Ref<BlaziumBigNum> small;
	small.instantiate();
	small->parse_mantissa_exponent(1.5, 0);
	Ref<BlaziumBigNum> large;
	large.instantiate();
	large->parse_mantissa_exponent(1.5, 40);

	for (int precision : { 0, 1, 3, 20, 400, 100000, INT32_MAX, -2, INT32_MIN }) {
		CHECK(!small->as_string(precision).is_empty());
		CHECK(!small->to_pretty_string(precision).is_empty());
		CHECK(!large->as_string(precision).is_empty());
		CHECK(!large->to_pretty_string(precision).is_empty());
	}
	// -1 keeps meaning "use the default precision".
	CHECK(small->as_string(-1) == small->as_string(BlaziumBigNum::get_default_print_precision()));
}

} // namespace TestBlaziumBigNum

#endif // MODULE_CLICKERTOOLS_ENABLED
