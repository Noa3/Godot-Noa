/**************************************************************************/
/*  clickertools_bignum.cpp                                               */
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

#include "clickertools_bignum.h"

#include "core/object/class_db.h"

#include <cmath>
#include <cstdio>
#include <limits>

int BlaziumBigNum::default_max_digits = 10;
int BlaziumBigNum::default_print_precision = 3;

namespace {
using Value = BlaziumBigNum::Value;

constexpr int64_t EXP_MAX = std::numeric_limits<int64_t>::max();
constexpr int64_t EXP_MIN = std::numeric_limits<int64_t>::min();
constexpr double LOG10_E = 0.43429448190325182765;

Value _nan_value() {
	Value v;
	v.mantissa = std::numeric_limits<double>::quiet_NaN();
	return v;
}

Value _inf(bool p_negative) {
	Value v;
	v.mantissa = p_negative ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
	return v;
}

bool _negative(const Value &p_v) {
	return std::signbit(p_v.mantissa);
}

// a + b, or false when it does not fit in 64 bits.
bool _add_exponents(int64_t p_a, int64_t p_b, int64_t &r_sum) {
	if (p_b > 0 && p_a > EXP_MAX - p_b) {
		return false;
	}
	if (p_b < 0 && p_a < EXP_MIN - p_b) {
		return false;
	}
	r_sum = p_a + p_b;
	return true;
}

// 10^p_exp for a double result; exact enough for the |p_exp| <= 330 that a double can hold.
long double _pow10(int p_exp) {
	return powl(10.0L, (long double)p_exp);
}

double _to_double(const Value &p_v) {
	if (p_v.is_nan() || p_v.is_inf() || p_v.is_zero()) {
		return p_v.mantissa;
	}
	if (p_v.exponent > 308) {
		return _negative(p_v) ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
	}
	if (p_v.exponent < -330) {
		return _negative(p_v) ? -0.0 : 0.0;
	}
	return (double)((long double)p_v.mantissa * _pow10((int)p_v.exponent));
}

String _trim_zeros(const String &p_number) {
	if (!p_number.contains(".")) {
		return p_number;
	}
	String s = p_number;
	while (s.ends_with("0")) {
		s = s.substr(0, s.length() - 1);
	}
	if (s.ends_with(".")) {
		s = s.substr(0, s.length() - 1);
	}
	return s;
}
} //namespace

BlaziumBigNum::Value BlaziumBigNum::make(double p_mantissa, int64_t p_exponent) {
	Value v;
	if (Math::is_nan(p_mantissa)) {
		return _nan_value();
	}
	if (Math::is_inf(p_mantissa)) {
		return _inf(p_mantissa < 0);
	}
	if (p_mantissa == 0.0) {
		return v;
	}
	long double m = p_mantissa;
	int shift = (int)floorl(log10l(fabsl(m)));
	m /= _pow10(shift);
	if (fabsl(m) >= 10.0L) {
		m /= 10.0L;
		shift++;
	} else if (fabsl(m) < 1.0L) {
		m *= 10.0L;
		shift--;
	}
	double rounded = (double)m;
	if (fabs(rounded) >= 10.0) { // rounding to a double can reach 10
		rounded /= 10.0;
		shift++;
	}
	int64_t e = 0;
	if (!_add_exponents(p_exponent, shift, e)) {
		return shift > 0 ? _inf(p_mantissa < 0) : Value();
	}
	v.mantissa = rounded;
	v.exponent = e;
	return v;
}

BlaziumBigNum::Value BlaziumBigNum::from_double(double p_value) {
	return make(p_value, 0);
}

BlaziumBigNum::Value BlaziumBigNum::parse(const String &p_text) {
	const String text = p_text.strip_edges().to_lower();
	if (text == "nan") {
		return _nan_value();
	}
	if (text == "inf" || text == "+inf" || text == "infinity" || text == "+infinity") {
		return _inf(false);
	}
	if (text == "-inf" || text == "-infinity") {
		return _inf(true);
	}
	const int length = text.length();
	int i = 0;
	bool negative = false;
	if (i < length && (text[i] == '+' || text[i] == '-')) {
		negative = text[i] == '-';
		i++;
	}
	String digits; // significant digits, at most 19
	int64_t integer_digits = 0; // digits before the point, from the first non-zero one
	int64_t leading_zeros = 0; // zeros after the point before the first non-zero digit
	bool seen_point = false;
	bool any_digit = false;
	for (; i < length; i++) {
		const char32_t c = text[i];
		if (c == '.' && !seen_point) {
			seen_point = true;
			continue;
		}
		if (c < '0' || c > '9') {
			break;
		}
		any_digit = true;
		const bool significant = !digits.is_empty() || c != '0';
		if (!seen_point) {
			if (significant) {
				integer_digits++;
				if (digits.length() < 19) {
					digits += String::chr(c);
				}
			}
		} else if (significant) {
			if (digits.length() < 19) {
				digits += String::chr(c);
			}
		} else {
			leading_zeros++;
		}
	}
	if (!any_digit) {
		return _nan_value();
	}
	int64_t exponent_part = 0;
	bool exponent_saturated = false;
	bool exponent_negative = false;
	if (i < length && text[i] == 'e') {
		i++;
		if (i < length && (text[i] == '+' || text[i] == '-')) {
			exponent_negative = text[i] == '-';
			i++;
		}
		if (i >= length) {
			return _nan_value();
		}
		for (; i < length; i++) {
			const char32_t c = text[i];
			if (c < '0' || c > '9') {
				return _nan_value();
			}
			if (exponent_part > (EXP_MAX - (c - '0')) / 10) {
				exponent_saturated = true;
			} else {
				exponent_part = exponent_part * 10 + (c - '0');
			}
		}
		if (exponent_negative) {
			exponent_part = -exponent_part;
		}
	}
	if (i < length) {
		return _nan_value();
	}
	if (digits.is_empty()) {
		return Value(); // zero (the sign of zero is not kept)
	}
	if (exponent_saturated) {
		return exponent_negative ? Value() : _inf(negative);
	}
	const int64_t first_exponent = integer_digits > 0 ? integer_digits - 1 : -(leading_zeros + 1);
	int64_t exponent = 0;
	if (!_add_exponents(first_exponent, exponent_part, exponent)) {
		return exponent_part > 0 ? _inf(negative) : Value();
	}
	const String number = digits.substr(0, 1) + "." + (digits.length() > 1 ? digits.substr(1) : String("0"));
	const double mantissa = number.to_float();
	return make(negative ? -mantissa : mantissa, exponent);
}

BlaziumBigNum::Value BlaziumBigNum::add_values(const Value &p_a, const Value &p_b) {
	if (p_a.is_nan() || p_b.is_nan()) {
		return _nan_value();
	}
	if (p_a.is_inf() || p_b.is_inf()) {
		if (p_a.is_inf() && p_b.is_inf() && p_a.mantissa != p_b.mantissa) {
			return _nan_value();
		}
		return p_a.is_inf() ? p_a : p_b;
	}
	if (p_a.is_zero()) {
		return p_b;
	}
	if (p_b.is_zero()) {
		return p_a;
	}
	const Value &high = p_b.exponent > p_a.exponent ? p_b : p_a;
	const Value &low = p_b.exponent > p_a.exponent ? p_a : p_b;
	const uint64_t difference = (uint64_t)high.exponent - (uint64_t)low.exponent; // high >= low, so this is exact
	if (difference > 17) {
		return high; // the smaller one is below the precision of a double
	}
	const long double sum = (long double)high.mantissa + (long double)low.mantissa * _pow10(-(int)difference);
	return make((double)sum, high.exponent);
}

BlaziumBigNum::Value BlaziumBigNum::multiply(const Value &p_a, const Value &p_b) {
	if (p_a.is_nan() || p_b.is_nan()) {
		return _nan_value();
	}
	if (p_a.is_inf() || p_b.is_inf()) {
		if (p_a.is_zero() || p_b.is_zero()) {
			return _nan_value();
		}
		return _inf(_negative(p_a) != _negative(p_b));
	}
	if (p_a.is_zero() || p_b.is_zero()) {
		return Value();
	}
	int64_t e = 0;
	const double m = p_a.mantissa * p_b.mantissa;
	if (!_add_exponents(p_a.exponent, p_b.exponent, e)) {
		return p_b.exponent > 0 ? _inf(m < 0) : Value();
	}
	return make(m, e);
}

BlaziumBigNum::Value BlaziumBigNum::divide(const Value &p_a, const Value &p_b) {
	if (p_a.is_nan() || p_b.is_nan()) {
		return _nan_value();
	}
	if (p_a.is_inf()) {
		return p_b.is_inf() ? _nan_value() : _inf(_negative(p_a) != _negative(p_b));
	}
	if (p_b.is_inf()) {
		return Value();
	}
	if (p_b.is_zero()) {
		return p_a.is_zero() ? _nan_value() : _inf(_negative(p_a));
	}
	if (p_a.is_zero()) {
		return Value();
	}
	const double m = p_a.mantissa / p_b.mantissa;
	int64_t e = 0;
	// a.exponent - b.exponent without overflow (b.exponent == EXP_MIN cannot be negated)
	if (p_b.exponent == EXP_MIN) {
		if (p_a.exponent >= 0) {
			return _inf(m < 0);
		}
		e = p_a.exponent - (p_b.exponent + 1);
		if (!_add_exponents(e, 1, e)) {
			return _inf(m < 0);
		}
		return make(m, e);
	}
	if (!_add_exponents(p_a.exponent, -p_b.exponent, e)) {
		return p_b.exponent < 0 ? _inf(m < 0) : Value();
	}
	return make(m, e);
}

int BlaziumBigNum::compare(const Value &p_a, const Value &p_b) {
	if (p_a.is_nan() || p_b.is_nan()) {
		return 2;
	}
	if (p_a.is_inf() || p_b.is_inf()) {
		return (p_a.mantissa > p_b.mantissa) - (p_a.mantissa < p_b.mantissa);
	}
	const int sign_a = p_a.is_zero() ? 0 : (_negative(p_a) ? -1 : 1);
	const int sign_b = p_b.is_zero() ? 0 : (_negative(p_b) ? -1 : 1);
	if (sign_a != sign_b) {
		return sign_a < sign_b ? -1 : 1;
	}
	if (sign_a == 0) {
		return 0;
	}
	int order = 0;
	if (p_a.exponent != p_b.exponent) {
		order = p_a.exponent < p_b.exponent ? -1 : 1;
		return sign_a < 0 ? -order : order; // among negative numbers the larger exponent is the smaller number
	} else {
		order = (p_a.mantissa > p_b.mantissa) - (p_a.mantissa < p_b.mantissa);
	}
	return order;
}

double BlaziumBigNum::log10_of(const Value &p_value) {
	if (p_value.is_nan() || _negative(p_value)) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	if (p_value.is_zero()) {
		return -std::numeric_limits<double>::infinity();
	}
	if (p_value.is_inf()) {
		return std::numeric_limits<double>::infinity();
	}
	const int64_t limit = 1LL << 53; // beyond this a double no longer holds the exponent exactly
	if (p_value.exponent > limit || p_value.exponent < -limit) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	return (double)p_value.exponent + std::log10(p_value.mantissa);
}

// 10^p_log10 for a log that can be huge.
static Value _from_log10(long double p_log) {
	if (std::isnan(p_log)) {
		return _nan_value();
	}
	if (p_log >= 9.2e18L) {
		return _inf(false);
	}
	if (p_log <= -9.2e18L) {
		return Value();
	}
	const long double whole = floorl(p_log);
	const long double fraction = p_log - whole;
	return BlaziumBigNum::make((double)powl(10.0L, fraction), (int64_t)whole);
}

BlaziumBigNum::Value BlaziumBigNum::power_int(const Value &p_base, int64_t p_power) {
	if (p_power == 0) {
		return make(1.0, 0);
	}
	if (p_base.is_nan()) {
		return _nan_value();
	}
	const bool invert = p_power < 0;
	uint64_t n = invert ? (uint64_t)0 - (uint64_t)p_power : (uint64_t)p_power;
	Value result = make(1.0, 0);
	Value square = p_base;
	while (n > 0) {
		if (n & 1) {
			result = multiply(result, square);
		}
		n >>= 1;
		if (n > 0) {
			square = multiply(square, square);
		}
		if (result.is_nan() || (result.is_inf() && square.is_inf())) {
			break;
		}
	}
	return invert ? divide(make(1.0, 0), result) : result;
}

BlaziumBigNum::Value BlaziumBigNum::power(const Value &p_base, double p_power) {
	if (p_base.is_nan() || Math::is_nan(p_power)) {
		return _nan_value();
	}
	if (p_power == 0.0) {
		return make(1.0, 0);
	}
	if (p_power == std::floor(p_power) && std::fabs(p_power) <= 1e9) {
		return power_int(p_base, (int64_t)p_power);
	}
	if (Math::is_inf(p_power)) {
		const int order = compare(p_base, make(1.0, 0));
		if (order == 0) {
			return _nan_value();
		}
		return ((order > 0) == (p_power > 0)) ? _inf(false) : Value();
	}
	if (_negative(p_base) && !p_base.is_zero()) {
		return _nan_value(); // a fractional power of a negative number
	}
	if (p_base.is_zero()) {
		return p_power > 0 ? Value() : _inf(false);
	}
	if (p_base.is_inf()) {
		return p_power > 0 ? _inf(false) : Value();
	}
	const long double log = (long double)p_power * ((long double)p_base.exponent + log10l((long double)p_base.mantissa));
	return _from_log10(log);
}

BlaziumBigNum::Value BlaziumBigNum::root_of(const Value &p_value, int64_t p_n) {
	if (p_n == 0 || p_value.is_nan()) {
		return _nan_value();
	}
	if (p_n == 1) {
		return p_value;
	}
	if (p_n < 0) {
		return divide(make(1.0, 0), root_of(p_value, p_n == EXP_MIN ? EXP_MAX : -p_n));
	}
	if (_negative(p_value) && !p_value.is_zero()) {
		if (p_n % 2 == 0) {
			return _nan_value();
		}
		Value positive = p_value;
		positive.mantissa = -positive.mantissa;
		Value r = root_of(positive, p_n);
		r.mantissa = -r.mantissa;
		return r;
	}
	if (p_value.is_zero() || p_value.is_inf()) {
		return p_value;
	}
	if (p_n == 2) {
		const int64_t half = p_value.exponent >= 0 ? p_value.exponent / 2 : -((-(p_value.exponent + 1)) / 2) - 1;
		const bool odd = (p_value.exponent - half * 2) != 0;
		return make(std::sqrt(odd ? p_value.mantissa * 10.0 : p_value.mantissa), half);
	}
	return power(p_value, 1.0 / (double)p_n);
}

// ---------------------------------------------------------------------------------------------------------------

String BlaziumBigNum::to_scientific(const Value &p_value, int p_precision, bool p_trim) {
	if (p_value.is_nan()) {
		return "nan";
	}
	if (p_value.is_inf()) {
		return _negative(p_value) ? "-inf" : "inf";
	}
	if (p_value.is_zero()) {
		return "0";
	}
	const int precision = CLAMP(p_precision < 0 ? default_print_precision : p_precision, 0, 17);
	const double scale = (double)_pow10(precision);
	double rounded = std::round(std::fabs(p_value.mantissa) * scale) / scale;
	int64_t exponent = p_value.exponent;
	if (rounded >= 10.0) {
		rounded = 1.0;
		if (exponent < EXP_MAX) {
			exponent++;
		}
	}
	char digits[40];
	snprintf(digits, sizeof(digits), "%.*f", precision, rounded);
	String mantissa_text = digits;
	if (p_trim) {
		mantissa_text = _trim_zeros(mantissa_text);
	}
	return (_negative(p_value) ? "-" : "") + mantissa_text + "e" + itos(exponent);
}

String BlaziumBigNum::to_text(const Value &p_value, int p_precision) {
	if (!p_value.is_finite_nonzero()) {
		return to_scientific(p_value, p_precision, true);
	}
	const int precision = CLAMP(p_precision < 0 ? default_print_precision : p_precision, 0, 17);
	if (p_value.exponent >= -4 && p_value.exponent < default_max_digits) {
		const int decimals = MIN(precision, MAX(0, 17 - (int)MAX(p_value.exponent, 0)));
		char digits[48];
		snprintf(digits, sizeof(digits), "%.*f", decimals, _to_double(p_value));
		return _trim_zeros(String(digits));
	}
	return to_scientific(p_value, precision, true);
}

// ---------------------------------------------------------------------------------------------------------------

Ref<BlaziumBigNum> BlaziumBigNum::_wrap(const Value &p_value) {
	Ref<BlaziumBigNum> result;
	result.instantiate();
	result->value = p_value;
	return result;
}

BlaziumBigNum::Value BlaziumBigNum::_of(const Ref<BlaziumBigNum> &p_other) {
	ERR_FAIL_COND_V_MSG(p_other.is_null(), _nan_value(), "BlaziumBigNum: the other number is null.");
	return p_other->value;
}

Ref<BlaziumBigNum> BlaziumBigNum::add(const Ref<BlaziumBigNum> &p_other) const {
	return _wrap(add_values(value, _of(p_other)));
}

Ref<BlaziumBigNum> BlaziumBigNum::sub(const Ref<BlaziumBigNum> &p_other) const {
	Value other = _of(p_other);
	other.mantissa = -other.mantissa;
	return _wrap(add_values(value, other));
}

Ref<BlaziumBigNum> BlaziumBigNum::mul(const Ref<BlaziumBigNum> &p_other) const {
	return _wrap(multiply(value, _of(p_other)));
}

Ref<BlaziumBigNum> BlaziumBigNum::div(const Ref<BlaziumBigNum> &p_other) const {
	return _wrap(divide(value, _of(p_other)));
}

Ref<BlaziumBigNum> BlaziumBigNum::abs_num() const {
	Value v = value;
	v.mantissa = std::fabs(v.mantissa);
	return _wrap(v);
}

Ref<BlaziumBigNum> BlaziumBigNum::negate() const {
	Value v = value;
	if (!v.is_zero()) {
		v.mantissa = -v.mantissa;
	}
	return _wrap(v);
}

bool BlaziumBigNum::is_greater_than(const Ref<BlaziumBigNum> &p_other) const {
	return compare(value, _of(p_other)) == 1;
}

bool BlaziumBigNum::is_greater_than_or_equal_to(const Ref<BlaziumBigNum> &p_other) const {
	const int order = compare(value, _of(p_other));
	return order == 1 || order == 0;
}

bool BlaziumBigNum::is_less_than(const Ref<BlaziumBigNum> &p_other) const {
	return compare(value, _of(p_other)) == -1;
}

bool BlaziumBigNum::is_less_than_or_equal_to(const Ref<BlaziumBigNum> &p_other) const {
	const int order = compare(value, _of(p_other));
	return order == -1 || order == 0;
}

bool BlaziumBigNum::is_equal_to(const Ref<BlaziumBigNum> &p_other) const {
	return compare(value, _of(p_other)) == 0;
}

bool BlaziumBigNum::is_approximately_equal(const Ref<BlaziumBigNum> &p_other, double p_tolerance) const {
	const Value other = _of(p_other);
	const int order = compare(value, other);
	if (order == 2) {
		return false;
	}
	if (order == 0) {
		return true;
	}
	if (value.is_inf() || other.is_inf() || value.is_zero() || other.is_zero() || _negative(value) != _negative(other)) {
		return false;
	}
	Value negated = other;
	negated.mantissa = -negated.mantissa;
	Value difference = add_values(value, negated);
	difference.mantissa = std::fabs(difference.mantissa);
	Value a = value;
	Value b = other;
	a.mantissa = std::fabs(a.mantissa);
	b.mantissa = std::fabs(b.mantissa);
	const Value larger = compare(a, b) >= 0 ? a : b;
	return _to_double(divide(difference, larger)) <= MAX(p_tolerance, 0.0);
}

int BlaziumBigNum::compare_to(const Ref<BlaziumBigNum> &p_other) const {
	const int order = compare(value, _of(p_other));
	return order == 2 ? 0 : -order; // 1 when the other one is bigger
}

bool BlaziumBigNum::is_negative() const {
	return !value.is_nan() && !value.is_zero() && _negative(value);
}

bool BlaziumBigNum::is_positive() const {
	return !value.is_nan() && !value.is_zero() && !_negative(value);
}

void BlaziumBigNum::set_default_max_digits(int p_max_digits) {
	default_max_digits = MAX(1, p_max_digits);
}

int BlaziumBigNum::get_default_max_digits() {
	return default_max_digits;
}

void BlaziumBigNum::set_default_print_precision(int p_precision) {
	default_print_precision = CLAMP(p_precision, 0, 17);
}

int BlaziumBigNum::get_default_print_precision() {
	return default_print_precision;
}

Ref<BlaziumBigNum> BlaziumBigNum::max_of(const Ref<BlaziumBigNum> &p_a, const Ref<BlaziumBigNum> &p_b) {
	const Value a = _of(p_a);
	const Value b = _of(p_b);
	const int order = compare(a, b);
	return _wrap(order == 2 ? _nan_value() : (order >= 0 ? a : b));
}

Ref<BlaziumBigNum> BlaziumBigNum::min_of(const Ref<BlaziumBigNum> &p_a, const Ref<BlaziumBigNum> &p_b) {
	const Value a = _of(p_a);
	const Value b = _of(p_b);
	const int order = compare(a, b);
	return _wrap(order == 2 ? _nan_value() : (order <= 0 ? a : b));
}

void BlaziumBigNum::parse_mantissa_exponent(double p_mantissa, int64_t p_exponent) {
	value = make(p_mantissa, p_exponent);
}

Ref<BlaziumBigNum> BlaziumBigNum::from_mantissa_exponent(double p_mantissa, int64_t p_exponent) {
	return _wrap(make(p_mantissa, p_exponent));
}

void BlaziumBigNum::parse_float(double p_value) {
	value = from_double(p_value);
}

Ref<BlaziumBigNum> BlaziumBigNum::from_float(double p_value) {
	return _wrap(from_double(p_value));
}

void BlaziumBigNum::parse_string(const String &p_value) {
	value = parse(p_value);
}

Ref<BlaziumBigNum> BlaziumBigNum::from_string(const String &p_value) {
	return _wrap(parse(p_value));
}

Ref<BlaziumBigNum> BlaziumBigNum::from_bignum(const Ref<BlaziumBigNum> &p_value) {
	return _wrap(_of(p_value));
}

Ref<BlaziumBigNum> BlaziumBigNum::get_inf() {
	return _wrap(_inf(false));
}

Ref<BlaziumBigNum> BlaziumBigNum::get_nan() {
	return _wrap(_nan_value());
}

Ref<BlaziumBigNum> BlaziumBigNum::get_max() {
	Value v;
	v.mantissa = std::nextafter(10.0, 0.0);
	v.exponent = EXP_MAX;
	return _wrap(v);
}

Ref<BlaziumBigNum> BlaziumBigNum::get_min() {
	Value v;
	v.mantissa = -std::nextafter(10.0, 0.0);
	v.exponent = EXP_MAX;
	return _wrap(v);
}

Ref<BlaziumBigNum> BlaziumBigNum::pow_float(double p_power) const {
	return _wrap(power(value, p_power));
}

Ref<BlaziumBigNum> BlaziumBigNum::pow_int(int64_t p_power) const {
	return _wrap(power_int(value, p_power));
}

Ref<BlaziumBigNum> BlaziumBigNum::root(int64_t p_n) const {
	return _wrap(root_of(value, p_n));
}

Ref<BlaziumBigNum> BlaziumBigNum::sqroot() const {
	return _wrap(root_of(value, 2));
}

Ref<BlaziumBigNum> BlaziumBigNum::exp(int64_t p_n) {
	return _wrap(_from_log10((long double)p_n * LOG10_E));
}

double BlaziumBigNum::log10() const {
	return log10_of(value);
}

int64_t BlaziumBigNum::to_int() const {
	if (value.is_nan() || value.is_zero()) {
		return 0;
	}
	if (value.is_inf() || value.exponent >= 19) {
		return _negative(value) ? EXP_MIN : EXP_MAX;
	}
	if (value.exponent < 0) {
		return 0;
	}
	const long double exact = (long double)value.mantissa * _pow10((int)value.exponent);
	// the mantissa is a double, so 12345 can come out as 12344.999999999998: round when that close to a whole number
	const long double nearest = roundl(exact);
	const long double whole = fabsl(exact - nearest) <= fabsl(exact) * 1e-14L ? nearest : truncl(exact);
	if (whole >= 9223372036854775807.0L) {
		return EXP_MAX;
	}
	if (whole <= -9223372036854775808.0L) {
		return EXP_MIN;
	}
	return (int64_t)whole;
}

String BlaziumBigNum::as_string(int p_precision) const {
	return to_text(value, p_precision);
}

String BlaziumBigNum::to_pretty_string(int p_precision) const {
	return to_scientific(value, p_precision, false);
}

void BlaziumBigNum::_bind_methods() {
	ClassDB::bind_method(D_METHOD("add", "other"), &BlaziumBigNum::add);
	ClassDB::bind_method(D_METHOD("sub", "other"), &BlaziumBigNum::sub);
	ClassDB::bind_method(D_METHOD("mul", "other"), &BlaziumBigNum::mul);
	ClassDB::bind_method(D_METHOD("div", "other"), &BlaziumBigNum::div);
	ClassDB::bind_method(D_METHOD("abs_num"), &BlaziumBigNum::abs_num);
	ClassDB::bind_method(D_METHOD("negate"), &BlaziumBigNum::negate);

	ClassDB::bind_method(D_METHOD("is_greater_than", "other"), &BlaziumBigNum::is_greater_than);
	ClassDB::bind_method(D_METHOD("is_greater_than_or_equal_to", "other"), &BlaziumBigNum::is_greater_than_or_equal_to);
	ClassDB::bind_method(D_METHOD("is_less_than", "other"), &BlaziumBigNum::is_less_than);
	ClassDB::bind_method(D_METHOD("is_less_than_or_equal_to", "other"), &BlaziumBigNum::is_less_than_or_equal_to);
	ClassDB::bind_method(D_METHOD("is_equal_to", "other"), &BlaziumBigNum::is_equal_to);
	ClassDB::bind_method(D_METHOD("is_approximately_equal", "other", "tolerance"), &BlaziumBigNum::is_approximately_equal, DEFVAL(1e-9));
	ClassDB::bind_method(D_METHOD("compare_to", "other"), &BlaziumBigNum::compare_to);

	ClassDB::bind_method(D_METHOD("is_nan"), &BlaziumBigNum::is_nan);
	ClassDB::bind_method(D_METHOD("is_inf"), &BlaziumBigNum::is_inf);
	ClassDB::bind_method(D_METHOD("is_negative"), &BlaziumBigNum::is_negative);
	ClassDB::bind_method(D_METHOD("is_positive"), &BlaziumBigNum::is_positive);

	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("set_default_max_digits", "max_digits"), &BlaziumBigNum::set_default_max_digits);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_default_max_digits"), &BlaziumBigNum::get_default_max_digits);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("set_default_print_precision", "precision"), &BlaziumBigNum::set_default_print_precision);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_default_print_precision"), &BlaziumBigNum::get_default_print_precision);

	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("max_of", "a", "b"), &BlaziumBigNum::max_of);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("min_of", "a", "b"), &BlaziumBigNum::min_of);

	ClassDB::bind_method(D_METHOD("parse_mantissa_exponent", "mantissa", "exponent"), &BlaziumBigNum::parse_mantissa_exponent);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("from_mantissa_exponent", "mantissa", "exponent"), &BlaziumBigNum::from_mantissa_exponent);
	ClassDB::bind_method(D_METHOD("parse_float", "value"), &BlaziumBigNum::parse_float);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("from_float", "value"), &BlaziumBigNum::from_float);
	ClassDB::bind_method(D_METHOD("parse_string", "value"), &BlaziumBigNum::parse_string);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("from_string", "value"), &BlaziumBigNum::from_string);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("from_bignum", "value"), &BlaziumBigNum::from_bignum);

	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_inf"), &BlaziumBigNum::get_inf);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_nan"), &BlaziumBigNum::get_nan);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_max"), &BlaziumBigNum::get_max);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("get_min"), &BlaziumBigNum::get_min);

	ClassDB::bind_method(D_METHOD("get_mantissa"), &BlaziumBigNum::get_mantissa);
	ClassDB::bind_method(D_METHOD("get_exponent"), &BlaziumBigNum::get_exponent);

	ClassDB::bind_method(D_METHOD("pow_float", "power"), &BlaziumBigNum::pow_float);
	ClassDB::bind_method(D_METHOD("pow_int", "power"), &BlaziumBigNum::pow_int);
	ClassDB::bind_method(D_METHOD("root", "n"), &BlaziumBigNum::root);
	ClassDB::bind_method(D_METHOD("sqroot"), &BlaziumBigNum::sqroot);
	ClassDB::bind_static_method("BlaziumBigNum", D_METHOD("exp", "n"), &BlaziumBigNum::exp);
	ClassDB::bind_method(D_METHOD("log10"), &BlaziumBigNum::log10);
	ClassDB::bind_method(D_METHOD("to_int"), &BlaziumBigNum::to_int);

	ClassDB::bind_method(D_METHOD("as_string", "precision"), &BlaziumBigNum::as_string, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("to_pretty_string", "precision"), &BlaziumBigNum::to_pretty_string, DEFVAL(-1));
}
