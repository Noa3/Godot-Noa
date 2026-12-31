/**************************************************************************/
/*  clickertools_bignum.h                                                 */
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

#include "core/object/ref_counted.h"

// Numbers from -1e(2^63) to 1e(2^63) for incremental games: a sign, a mantissa from 1 up to 10 (a double) and a
// 64 bit decimal exponent, the same idea as a floating point number with a much larger exponent. Results are good
// to about 15 digits. Zero, infinity and NaN are special values; every operation is total (no operation raises
// an error; an impossible one gives NaN).
class BlaziumBigNum : public RefCounted {
	GDCLASS(BlaziumBigNum, RefCounted);

public:
	// value = mantissa * 10^exponent. Finite non-zero values have 1 <= |mantissa| < 10. Zero has mantissa 0 and
	// exponent 0, infinity and NaN keep that exponent and a mantissa of +-inf / NaN.
	struct Value {
		double mantissa = 0.0;
		int64_t exponent = 0;

		bool is_nan() const { return Math::is_nan(mantissa); }
		bool is_inf() const { return Math::is_inf(mantissa); }
		bool is_zero() const { return mantissa == 0.0; }
		bool is_finite_nonzero() const { return !is_zero() && !is_nan() && !is_inf(); }
	};

	static Value make(double p_mantissa, int64_t p_exponent);
	static Value from_double(double p_value);
	static Value parse(const String &p_text);
	static Value add_values(const Value &p_a, const Value &p_b);
	static Value multiply(const Value &p_a, const Value &p_b);
	static Value divide(const Value &p_a, const Value &p_b);
	static Value power(const Value &p_base, double p_power);
	static Value power_int(const Value &p_base, int64_t p_power);
	static Value root_of(const Value &p_value, int64_t p_n);
	static int compare(const Value &p_a, const Value &p_b); // -1, 0, 1; 2 if one is NaN
	static double log10_of(const Value &p_value);
	static String to_scientific(const Value &p_value, int p_precision, bool p_trim);
	static String to_text(const Value &p_value, int p_precision);

private:
	Value value;
	static int default_max_digits;
	static int default_print_precision;

	static Ref<BlaziumBigNum> _wrap(const Value &p_value);
	static Value _of(const Ref<BlaziumBigNum> &p_other);

protected:
	static void _bind_methods();

public:
	BlaziumBigNum() {}
	explicit BlaziumBigNum(const Value &p_value) :
			value(p_value) {}
	const Value &get_value() const { return value; }

	Ref<BlaziumBigNum> add(const Ref<BlaziumBigNum> &p_other) const;
	Ref<BlaziumBigNum> sub(const Ref<BlaziumBigNum> &p_other) const;
	Ref<BlaziumBigNum> mul(const Ref<BlaziumBigNum> &p_other) const;
	Ref<BlaziumBigNum> div(const Ref<BlaziumBigNum> &p_other) const;
	Ref<BlaziumBigNum> abs_num() const;
	Ref<BlaziumBigNum> negate() const;

	bool is_greater_than(const Ref<BlaziumBigNum> &p_other) const;
	bool is_greater_than_or_equal_to(const Ref<BlaziumBigNum> &p_other) const;
	bool is_less_than(const Ref<BlaziumBigNum> &p_other) const;
	bool is_less_than_or_equal_to(const Ref<BlaziumBigNum> &p_other) const;
	bool is_equal_to(const Ref<BlaziumBigNum> &p_other) const;
	bool is_approximately_equal(const Ref<BlaziumBigNum> &p_other, double p_tolerance = 1e-9) const;
	int compare_to(const Ref<BlaziumBigNum> &p_other) const;

	bool is_nan() const { return value.is_nan(); }
	bool is_inf() const { return value.is_inf(); }
	bool is_negative() const;
	bool is_positive() const;

	static void set_default_max_digits(int p_max_digits);
	static int get_default_max_digits();
	static void set_default_print_precision(int p_precision);
	static int get_default_print_precision();

	static Ref<BlaziumBigNum> max_of(const Ref<BlaziumBigNum> &p_a, const Ref<BlaziumBigNum> &p_b);
	static Ref<BlaziumBigNum> min_of(const Ref<BlaziumBigNum> &p_a, const Ref<BlaziumBigNum> &p_b);

	void parse_mantissa_exponent(double p_mantissa, int64_t p_exponent);
	static Ref<BlaziumBigNum> from_mantissa_exponent(double p_mantissa, int64_t p_exponent);
	void parse_float(double p_value);
	static Ref<BlaziumBigNum> from_float(double p_value);
	void parse_string(const String &p_value);
	static Ref<BlaziumBigNum> from_string(const String &p_value);
	static Ref<BlaziumBigNum> from_bignum(const Ref<BlaziumBigNum> &p_value);

	static Ref<BlaziumBigNum> get_inf();
	static Ref<BlaziumBigNum> get_nan();
	static Ref<BlaziumBigNum> get_max();
	static Ref<BlaziumBigNum> get_min();

	double get_mantissa() const { return value.mantissa; }
	int64_t get_exponent() const { return value.exponent; }

	Ref<BlaziumBigNum> pow_float(double p_power) const;
	Ref<BlaziumBigNum> pow_int(int64_t p_power) const;
	Ref<BlaziumBigNum> root(int64_t p_n) const;
	Ref<BlaziumBigNum> sqroot() const;
	static Ref<BlaziumBigNum> exp(int64_t p_n);
	double log10() const;
	int64_t to_int() const;

	String as_string(int p_precision = -1) const;
	String to_pretty_string(int p_precision = -1) const;
};
