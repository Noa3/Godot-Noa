/**************************************************************************/
/*  test_clickertools_bignum.h                                            */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/
/* Copyright (c) 2024-present Blazium Engine contributors.                */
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


#pragma once

#include "tests/test_macros.h"

#include "modules/clickertools/clickertools_bignum.h"

namespace TestClickertoolsBigNum {

static Ref<BlaziumBigNum> num(const String &p_text) {
	return BlaziumBigNum::from_string(p_text);
}

TEST_CASE("[ClickerTools][BigNum] division is normalised") {
	// Quotients below 1 of the mantissas used to stay unnormalised and print as "02", "04", "033333".
	CHECK_EQ(num("1e3")->div(num("5e2"))->as_string(), String("2"));
	CHECK_EQ(num("1e100")->div(num("2.5e99"))->as_string(), String("4"));
	CHECK_EQ(num("1e5")->div(num("3"))->as_string(), String("33333"));
	CHECK_EQ(num("9e50")->div(num("3e50"))->as_string(), String("3"));
	CHECK_EQ(num("3")->div(num("4"))->as_string(), String("0.75"));
	// 5 / 2 keeps its fraction (it used to be rounded to 3).
	CHECK_EQ(num("5")->div(num("2"))->as_string(), String("2.5"));

	CHECK(num("1e100")->div(num("2.5e99"))->is_approximately_equal(BlaziumBigNum::from_float(4.0)));
	CHECK(num("1e3")->div(num("5e2"))->is_approximately_equal(BlaziumBigNum::from_float(2.0)));
	CHECK_EQ(num("1e100")->div(num("2.5e99"))->get_exponent(), 0);
	CHECK(num("1e5")->div(num("3"))->get_exponent() == 4);
	CHECK(num("1e5")->div(num("3"))->get_mantissa() >= 1.0);

	// Division by zero is nan, a huge divisor gives zero.
	CHECK(num("5")->div(num("0"))->is_nan());
	CHECK_EQ(num("5")->div(num("1e400"))->as_string(), String("0"));
}

TEST_CASE("[ClickerTools][BigNum] add and subtract") {
	CHECK_EQ(num("2")->add(num("3"))->as_string(), String("5"));
	CHECK_EQ(num("1e100")->add(num("1e100"))->as_string(), String("2.000e100"));
	CHECK_EQ(num("1.5e3")->sub(num("1.4e3"))->as_string(), String("100"));
	CHECK_EQ(num("1e3")->sub(num("1e3"))->as_string(), String("0"));
	CHECK_EQ(num("5")->sub(num("7"))->as_string(), String("-2"));
	// A small value next to a huge one disappears.
	CHECK(num("1e100")->add(num("1"))->is_equal_to(num("1e100")));
}

TEST_CASE("[ClickerTools][BigNum] comparison") {
	CHECK(num("1e100")->is_greater_than(num("9e99")));
	CHECK(num("9e99")->is_less_than(num("1e100")));
	CHECK(num("2.5e10")->is_equal_to(num("2.5e10")));
	CHECK(num("-1e50")->is_less_than(num("1")));
	CHECK(num("1e50")->is_greater_than_or_equal_to(num("1e50")));
	CHECK_EQ(num("3")->compare_to(num("4")), -1);
	CHECK_EQ(num("4")->compare_to(num("4")), 0);
	CHECK_EQ(num("1e20")->compare_to(num("1e19")), 1);
	CHECK(BlaziumBigNum::max_of(num("2"), num("1e10"))->is_equal_to(num("1e10")));
	CHECK(BlaziumBigNum::min_of(num("2"), num("1e10"))->is_equal_to(num("2")));
}

TEST_CASE("[ClickerTools][BigNum] printing") {
	CHECK_EQ(num("12345")->as_string(), String("12345"));
	CHECK_EQ(num("1.5e20")->as_string(), String("1.500e20"));
	CHECK_EQ(num("1.5e20")->as_string(1), String("1.5e20"));
	CHECK_EQ(num("0.5")->as_string(), String("0.5"));
	CHECK_EQ(num("-42")->as_string(), String("-42"));
	CHECK_EQ(BlaziumBigNum::get_inf()->as_string(), String("inf"));
	CHECK_EQ(BlaziumBigNum::get_nan()->as_string(), String("nan"));
}

TEST_CASE("[ClickerTools][BigNum] multiplication and powers") {
	CHECK_EQ(num("3")->mul(num("4"))->as_string(), String("12"));
	CHECK(num("1e60")->mul(num("1e60"))->is_equal_to(num("1e120")));
	CHECK(num("2")->pow_int(10)->is_equal_to(num("1024")));
	CHECK(num("1e100")->sqroot()->is_equal_to(num("1e50")));
}

} // namespace TestClickertoolsBigNum
