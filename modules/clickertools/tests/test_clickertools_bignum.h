/**************************************************************************/
/*  test_clickertools_bignum.h                                            */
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

#include "../clickertools_bignum.h"

#include "tests/test_macros.h"

// Written from the documented behaviour of BlaziumBigNum (doc_classes/BlaziumBigNum.xml).
namespace TestClickerToolsBigNum {

static Ref<BlaziumBigNum> num(const String &p_text) {
	return BlaziumBigNum::from_string(p_text);
}

TEST_CASE("[Modules][BigNum] from_string reads plain and scientific numbers") {
	CHECK(num("0")->get_mantissa() == 0.0);
	CHECK(num("1234")->get_exponent() == 3);
	CHECK(num("1234")->get_mantissa() == doctest::Approx(1.234));
	CHECK(num("-0.00125")->get_exponent() == -3);
	CHECK(num("-0.00125")->get_mantissa() == doctest::Approx(-1.25));
	CHECK(num("1.2e200")->get_exponent() == 200);
	CHECK(num("  5E-7 ")->get_exponent() == -7);
	CHECK(num("+12e+3")->get_exponent() == 4);
	CHECK(num("000123")->get_exponent() == 2);
	CHECK(num("123456789012345678901234567890")->get_exponent() == 29);
	CHECK(num("1e9000000000000000000")->get_exponent() == 9000000000000000000LL);
	CHECK(num("1e99999999999999999999")->is_inf());
	CHECK(num("1e-99999999999999999999")->get_mantissa() == 0.0);
	CHECK(num("inf")->is_inf());
	CHECK(num("-inf")->is_negative());
	CHECK(num("nan")->is_nan());
	for (const String bad : { "", "abc", "1.2.3", "1e", "e5", "--1", "1e5x", "." }) {
		CHECK_MESSAGE(num(bad)->is_nan(), vformat("'%s' is not a number", bad));
	}
}

TEST_CASE("[Modules][BigNum] mantissa and exponent are kept in 1..10") {
	Ref<BlaziumBigNum> n = BlaziumBigNum::from_mantissa_exponent(250.0, 3);
	CHECK(n->get_mantissa() == doctest::Approx(2.5));
	CHECK(n->get_exponent() == 5);
	n = BlaziumBigNum::from_mantissa_exponent(0.04, 0);
	CHECK(n->get_mantissa() == doctest::Approx(4.0));
	CHECK(n->get_exponent() == -2);
	CHECK(BlaziumBigNum::from_float(12345.0)->get_exponent() == 4);
	CHECK(BlaziumBigNum::from_float(-0.5)->get_mantissa() == doctest::Approx(-5.0));
	CHECK(BlaziumBigNum::from_float(0.0)->get_exponent() == 0);
	CHECK(BlaziumBigNum::from_float(Math::INF)->is_inf());
	CHECK(BlaziumBigNum::from_float(Math::NaN)->is_nan());
	Ref<BlaziumBigNum> p;
	p.instantiate();
	p->parse_float(7.0);
	CHECK(p->to_int() == 7);
	p->parse_mantissa_exponent(3.0, 2);
	CHECK(p->to_int() == 300);
	p->parse_string("42");
	CHECK(p->to_int() == 42);
	CHECK(BlaziumBigNum::from_bignum(p)->to_int() == 42);
}

TEST_CASE("[Modules][BigNum] add and sub") {
	CHECK(num("1e3")->add(num("2e3"))->is_equal_to(num("3e3")));
	CHECK(num("999")->add(num("1"))->is_equal_to(num("1000")));
	CHECK(num("5")->sub(num("5"))->is_equal_to(num("0")));
	CHECK(num("5")->sub(num("7"))->is_equal_to(num("-2")));
	CHECK(num("-5")->add(num("-7"))->is_equal_to(num("-12")));
	CHECK(num("0")->add(num("7"))->is_equal_to(num("7")));
	// a much smaller number does not change a big one
	CHECK(num("1e100")->add(num("1"))->is_equal_to(num("1e100")));
	CHECK(num("1e100")->sub(num("1e50"))->is_approximately_equal(num("1e100")));
	// opposite huge exponents do not overflow
	CHECK(num("1e9000000000000000000")->add(num("-1e-9000000000000000000"))->is_equal_to(num("1e9000000000000000000")));
	// close numbers keep their difference
	CHECK(num("1.000001")->sub(num("1"))->is_approximately_equal(num("1e-6"), 1e-6));
	CHECK(BlaziumBigNum::get_inf()->add(BlaziumBigNum::get_inf())->is_inf());
	CHECK(BlaziumBigNum::get_inf()->sub(BlaziumBigNum::get_inf())->is_nan());
	CHECK(BlaziumBigNum::get_nan()->add(num("1"))->is_nan());
}

TEST_CASE("[Modules][BigNum] mul and div") {
	CHECK(num("12")->mul(num("12"))->is_equal_to(num("144")));
	CHECK(num("-3")->mul(num("4"))->is_equal_to(num("-12")));
	CHECK(num("1e200")->mul(num("1e200"))->is_equal_to(num("1e400")));
	CHECK(num("0")->mul(num("1e50"))->is_equal_to(num("0")));
	CHECK(num("0")->mul(BlaziumBigNum::get_inf())->is_nan());
	CHECK(num("1e9000000000000000000")->mul(num("1e9000000000000000000"))->is_inf());
	CHECK(num("1e-9000000000000000000")->mul(num("1e-9000000000000000000"))->is_equal_to(num("0")));
	CHECK(num("144")->div(num("12"))->is_equal_to(num("12")));
	CHECK(num("1")->div(num("4"))->is_approximately_equal(num("0.25")));
	CHECK(num("1e400")->div(num("1e200"))->is_equal_to(num("1e200")));
	CHECK(num("1")->div(num("0"))->is_inf());
	CHECK(num("-1")->div(num("0"))->is_negative());
	CHECK(num("0")->div(num("0"))->is_nan());
	CHECK(num("5")->div(BlaziumBigNum::get_inf())->is_equal_to(num("0")));
	CHECK(num("1e-9000000000000000000")->div(num("1e9000000000000000000"))->is_equal_to(num("0")));
	CHECK(num("1e9000000000000000000")->div(num("1e-9000000000000000000"))->is_inf());
}

TEST_CASE("[Modules][BigNum] comparison") {
	CHECK(num("2")->is_greater_than(num("1")));
	CHECK(num("1")->is_less_than(num("2")));
	CHECK(num("-2")->is_less_than(num("-1")));
	CHECK(num("-1e50")->is_less_than(num("-1e10")));
	CHECK(num("1e50")->is_greater_than(num("1e49")));
	CHECK(num("0")->is_greater_than(num("-1e-50")));
	CHECK(num("3")->is_greater_than_or_equal_to(num("3")));
	CHECK(num("3")->is_less_than_or_equal_to(num("3")));
	CHECK(!num("3")->is_greater_than(num("3")));
	CHECK(BlaziumBigNum::get_inf()->is_greater_than(BlaziumBigNum::get_max()));
	CHECK(BlaziumBigNum::get_min()->is_less_than(num("-1e500")));
	// as documented: 1 if the other is bigger, -1 if it is smaller
	CHECK(num("1")->compare_to(num("2")) == 1);
	CHECK(num("2")->compare_to(num("1")) == -1);
	CHECK(num("2")->compare_to(num("2")) == 0);
	// NaN is never equal and never ordered
	Ref<BlaziumBigNum> nan = BlaziumBigNum::get_nan();
	CHECK(!nan->is_equal_to(nan));
	CHECK(!nan->is_greater_than(num("1")));
	CHECK(!num("1")->is_less_than(nan));
	CHECK(BlaziumBigNum::max_of(num("1"), num("2"))->is_equal_to(num("2")));
	CHECK(BlaziumBigNum::min_of(num("1"), num("2"))->is_equal_to(num("1")));
	CHECK(BlaziumBigNum::max_of(nan, num("1"))->is_nan());
}

TEST_CASE("[Modules][BigNum] is_approximately_equal") {
	CHECK(num("1")->is_approximately_equal(num("1.0000000001")));
	CHECK(!num("1")->is_approximately_equal(num("1.001")));
	CHECK(num("1")->is_approximately_equal(num("1.001"), 0.01));
	CHECK(num("1e300")->is_approximately_equal(num("1.0000000001e300")));
	CHECK(!num("1e300")->is_approximately_equal(num("1e299")));
	CHECK(!num("1")->is_approximately_equal(num("-1")));
	CHECK(!num("0")->is_approximately_equal(num("1e-30")));
	CHECK(num("0")->is_approximately_equal(num("0")));
	CHECK(!BlaziumBigNum::get_nan()->is_approximately_equal(BlaziumBigNum::get_nan()));
}

TEST_CASE("[Modules][BigNum] sign helpers") {
	CHECK(num("-1")->abs_num()->is_equal_to(num("1")));
	CHECK(num("4")->negate()->is_equal_to(num("-4")));
	CHECK(num("0")->negate()->is_equal_to(num("0")));
	CHECK(num("-1")->is_negative());
	CHECK(!num("0")->is_negative());
	CHECK(!num("0")->is_positive());
	CHECK(num("1e-400")->is_positive());
	CHECK(!BlaziumBigNum::get_nan()->is_positive());
	CHECK(!BlaziumBigNum::get_nan()->is_negative());
}

TEST_CASE("[Modules][BigNum] powers, roots, exp and log10") {
	CHECK(num("2")->pow_int(10)->is_approximately_equal(num("1024")));
	CHECK(num("-2")->pow_int(3)->is_approximately_equal(num("-8")));
	CHECK(num("-2")->pow_int(2)->is_approximately_equal(num("4")));
	CHECK(num("7")->pow_int(0)->is_equal_to(num("1")));
	CHECK(num("0")->pow_int(0)->is_equal_to(num("1")));
	CHECK(num("2")->pow_int(-2)->is_approximately_equal(num("0.25")));
	CHECK(num("10")->pow_int(1000)->is_approximately_equal(num("1e1000")));
	CHECK(num("10")->pow_int(1000000000000)->get_exponent() == 1000000000000LL);
	CHECK(num("1e5000000000000000000")->pow_int(2)->is_inf());
	CHECK(num("4")->pow_float(0.5)->is_approximately_equal(num("2")));
	CHECK(num("1e100")->pow_float(0.5)->is_approximately_equal(num("1e50")));
	CHECK(num("8")->pow_float(1.0 / 3.0)->is_approximately_equal(num("2"), 1e-9));
	CHECK(num("-8")->pow_float(0.5)->is_nan());
	CHECK(num("3")->pow_float(2.0)->is_equal_to(num("9")));
	CHECK(num("1e10")->pow_float(1e12)->get_exponent() == 10000000000000LL);

	CHECK(num("9")->sqroot()->is_approximately_equal(num("3")));
	CHECK(num("1e101")->sqroot()->is_approximately_equal(num("3.1622776601683795e50")));
	CHECK(num("1e-101")->sqroot()->is_approximately_equal(num("3.1622776601683795e-51")));
	CHECK(num("-4")->sqroot()->is_nan());
	CHECK(num("27")->root(3)->is_approximately_equal(num("3")));
	CHECK(num("-27")->root(3)->is_approximately_equal(num("-3")));
	CHECK(num("-16")->root(4)->is_nan());
	CHECK(num("16")->root(0)->is_nan());
	CHECK(num("16")->root(1)->is_equal_to(num("16")));
	CHECK(num("4")->root(-2)->is_approximately_equal(num("0.5")));

	CHECK(BlaziumBigNum::exp(0)->is_equal_to(num("1")));
	CHECK(BlaziumBigNum::exp(1)->is_approximately_equal(num("2.718281828459045"), 1e-12));
	CHECK(BlaziumBigNum::exp(1000)->get_exponent() == 434);

	CHECK(num("1000")->log10() == doctest::Approx(3.0));
	CHECK(num("1e300")->log10() == doctest::Approx(300.0));
	CHECK(Math::is_nan(num("-1")->log10()));
	CHECK(Math::is_inf(num("0")->log10()));
	CHECK(Math::is_nan(num("1e9000000000000000000")->log10()));
}

TEST_CASE("[Modules][BigNum] to_int") {
	CHECK(num("12345")->to_int() == 12345);
	CHECK(num("-12345.9")->to_int() == -12345);
	CHECK(num("0.9")->to_int() == 0);
	CHECK(num("1e30")->to_int() == INT64_MAX);
	CHECK(num("-1e30")->to_int() == INT64_MIN);
	CHECK(num("9223372036854775000")->to_int() > 9000000000000000000LL);
	CHECK(BlaziumBigNum::get_nan()->to_int() == 0);
	CHECK(BlaziumBigNum::get_inf()->to_int() == INT64_MAX);
}

TEST_CASE("[Modules][BigNum] text output") {
	CHECK(num("1234")->as_string() == "1234");
	CHECK(num("1234.5678")->as_string() == "1234.568");
	CHECK(num("1234.5678")->as_string(1) == "1234.6");
	CHECK(num("1234.5678")->as_string(0) == "1235");
	CHECK(num("0")->as_string() == "0");
	CHECK(num("-12")->as_string() == "-12");
	CHECK(num("0.5")->as_string() == "0.5");
	CHECK(num("1e25")->as_string() == "1e25");
	CHECK(num("1.23456e25")->as_string() == "1.235e25");
	CHECK(num("1.23456e25")->as_string(1) == "1.2e25");
	CHECK(num("1.23456e-9")->as_string() == "1.235e-9");
	CHECK(num("1.23456e1000")->to_pretty_string() == "1.235e1000");
	CHECK(num("1234")->to_pretty_string() == "1.234e3");
	CHECK(num("-1234")->to_pretty_string(1) == "-1.2e3");
	CHECK(num("9.9996e5")->to_pretty_string() == "1.000e6");
	CHECK(num("0")->to_pretty_string() == "0");
	CHECK(BlaziumBigNum::get_inf()->as_string() == "inf");
	CHECK(BlaziumBigNum::get_inf()->negate()->to_pretty_string() == "-inf");
	CHECK(BlaziumBigNum::get_nan()->as_string() == "nan");
}

TEST_CASE("[Modules][BigNum] the display defaults can be changed") {
	const int digits = BlaziumBigNum::get_default_max_digits();
	const int precision = BlaziumBigNum::get_default_print_precision();
	CHECK(digits == 10);
	CHECK(precision == 3);
	BlaziumBigNum::set_default_max_digits(4);
	CHECK(BlaziumBigNum::get_default_max_digits() == 4);
	CHECK(num("123456")->as_string() == "1.235e5");
	CHECK(num("1234")->as_string() == "1234");
	BlaziumBigNum::set_default_print_precision(1);
	CHECK(num("123456")->as_string() == "1.2e5");
	CHECK(num("123456")->to_pretty_string() == "1.2e5");
	BlaziumBigNum::set_default_max_digits(digits);
	BlaziumBigNum::set_default_print_precision(precision);
}

TEST_CASE("[Modules][BigNum] limits and null arguments") {
	CHECK(BlaziumBigNum::get_max()->get_exponent() == INT64_MAX);
	CHECK(BlaziumBigNum::get_max()->is_positive());
	CHECK(BlaziumBigNum::get_min()->is_negative());
	CHECK(BlaziumBigNum::get_max()->mul(num("10"))->is_inf());
	CHECK(BlaziumBigNum::get_max()->add(BlaziumBigNum::get_max())->is_inf());
	// a null argument is an error and gives NaN, not a crash
	ERR_PRINT_OFF;
	Ref<BlaziumBigNum> none;
	CHECK(num("1")->add(none)->is_nan());
	CHECK(!num("1")->is_equal_to(none));
	CHECK(num("1")->compare_to(none) == 0);
	ERR_PRINT_ON;
}

} //namespace TestClickerToolsBigNum
