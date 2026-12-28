/**************************************************************************/
/*  gdscript_native.cpp                                                   */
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

#ifdef TOOLS_ENABLED

#include "gdscript_native.h"

#include "gdscript.h"
#include "gdscript_compiler.h"
#include "gdscript_function.h"
#include "gdscript_native_runtime.h"
#include "gdscript_parser.h"

#include "core/math/math_funcs.h"
#include "core/variant/variant_internal.h"

#include <stdio.h>

// How the translation works
// - Input: the compiled bytecode of a function.
// - Every stack slot becomes a typed C variable. A function is accepted only if all instructions are in the supported
//   set and every slot has exactly one type. Anything else is rejected with a reason and a line, and the function keeps
//   running in the VM.
// - Output: C99 code with the same arithmetic as the engine (float32 vectors, int64 with wrap-around, double floats).

static const char *const OPCODE_NAMES[] = {
	"OPERATOR",
	"OPERATOR_VALIDATED",
	"TYPE_TEST_BUILTIN",
	"TYPE_TEST_ARRAY",
	"TYPE_TEST_DICTIONARY",
	"TYPE_TEST_NATIVE",
	"TYPE_TEST_SCRIPT",
	"SET_KEYED",
	"SET_KEYED_VALIDATED",
	"SET_INDEXED_VALIDATED",
	"GET_KEYED",
	"GET_KEYED_VALIDATED",
	"GET_INDEXED_VALIDATED",
	"SET_NAMED",
	"SET_NAMED_VALIDATED",
	"GET_NAMED",
	"GET_NAMED_VALIDATED",
	"SET_MEMBER",
	"GET_MEMBER",
	"SET_STATIC_VARIABLE",
	"GET_STATIC_VARIABLE",
	"ASSIGN",
	"ASSIGN_NULL",
	"ASSIGN_TRUE",
	"ASSIGN_FALSE",
	"ASSIGN_TYPED_BUILTIN",
	"ASSIGN_TYPED_ARRAY",
	"ASSIGN_TYPED_DICTIONARY",
	"ASSIGN_TYPED_NATIVE",
	"ASSIGN_TYPED_SCRIPT",
	"CAST_TO_BUILTIN",
	"CAST_TO_NATIVE",
	"CAST_TO_SCRIPT",
	"CONSTRUCT",
	"CONSTRUCT_VALIDATED",
	"CONSTRUCT_ARRAY",
	"CONSTRUCT_TYPED_ARRAY",
	"CONSTRUCT_DICTIONARY",
	"CONSTRUCT_TYPED_DICTIONARY",
	"CALL",
	"CALL_RETURN",
	"CALL_ASYNC",
	"CALL_UTILITY",
	"CALL_UTILITY_VALIDATED",
	"CALL_GDSCRIPT_UTILITY",
	"CALL_BUILTIN_TYPE_VALIDATED",
	"CALL_SELF_BASE",
	"CALL_METHOD_BIND",
	"CALL_METHOD_BIND_RET",
	"CALL_BUILTIN_STATIC",
	"CALL_NATIVE_STATIC",
	"CALL_NATIVE_STATIC_VALIDATED_RETURN",
	"CALL_NATIVE_STATIC_VALIDATED_NO_RETURN",
	"CALL_METHOD_BIND_VALIDATED_RETURN",
	"CALL_METHOD_BIND_VALIDATED_NO_RETURN",
	"AWAIT",
	"AWAIT_RESUME",
	"CREATE_LAMBDA",
	"CREATE_SELF_LAMBDA",
	"JUMP",
	"JUMP_IF",
	"JUMP_IF_NOT",
	"JUMP_TO_DEF_ARGUMENT",
	"JUMP_IF_SHARED",
	"RETURN",
	"RETURN_TYPED_BUILTIN",
	"RETURN_TYPED_ARRAY",
	"RETURN_TYPED_DICTIONARY",
	"RETURN_TYPED_NATIVE",
	"RETURN_TYPED_SCRIPT",
	"ITERATE_BEGIN",
	"ITERATE_BEGIN_INT",
	"ITERATE_BEGIN_FLOAT",
	"ITERATE_BEGIN_VECTOR2",
	"ITERATE_BEGIN_VECTOR2I",
	"ITERATE_BEGIN_VECTOR3",
	"ITERATE_BEGIN_VECTOR3I",
	"ITERATE_BEGIN_STRING",
	"ITERATE_BEGIN_DICTIONARY",
	"ITERATE_BEGIN_ARRAY",
	"ITERATE_BEGIN_PACKED_BYTE_ARRAY",
	"ITERATE_BEGIN_PACKED_INT32_ARRAY",
	"ITERATE_BEGIN_PACKED_INT64_ARRAY",
	"ITERATE_BEGIN_PACKED_FLOAT32_ARRAY",
	"ITERATE_BEGIN_PACKED_FLOAT64_ARRAY",
	"ITERATE_BEGIN_PACKED_STRING_ARRAY",
	"ITERATE_BEGIN_PACKED_VECTOR2_ARRAY",
	"ITERATE_BEGIN_PACKED_VECTOR3_ARRAY",
	"ITERATE_BEGIN_PACKED_COLOR_ARRAY",
	"ITERATE_BEGIN_PACKED_VECTOR4_ARRAY",
	"ITERATE_BEGIN_OBJECT",
	"ITERATE_BEGIN_RANGE",
	"ITERATE",
	"ITERATE_INT",
	"ITERATE_FLOAT",
	"ITERATE_VECTOR2",
	"ITERATE_VECTOR2I",
	"ITERATE_VECTOR3",
	"ITERATE_VECTOR3I",
	"ITERATE_STRING",
	"ITERATE_DICTIONARY",
	"ITERATE_ARRAY",
	"ITERATE_PACKED_BYTE_ARRAY",
	"ITERATE_PACKED_INT32_ARRAY",
	"ITERATE_PACKED_INT64_ARRAY",
	"ITERATE_PACKED_FLOAT32_ARRAY",
	"ITERATE_PACKED_FLOAT64_ARRAY",
	"ITERATE_PACKED_STRING_ARRAY",
	"ITERATE_PACKED_VECTOR2_ARRAY",
	"ITERATE_PACKED_VECTOR3_ARRAY",
	"ITERATE_PACKED_COLOR_ARRAY",
	"ITERATE_PACKED_VECTOR4_ARRAY",
	"ITERATE_OBJECT",
	"ITERATE_RANGE",
	"STORE_GLOBAL",
	"STORE_NAMED_GLOBAL",
	"TYPE_ADJUST_BOOL",
	"TYPE_ADJUST_INT",
	"TYPE_ADJUST_FLOAT",
	"TYPE_ADJUST_STRING",
	"TYPE_ADJUST_VECTOR2",
	"TYPE_ADJUST_VECTOR2I",
	"TYPE_ADJUST_RECT2",
	"TYPE_ADJUST_RECT2I",
	"TYPE_ADJUST_VECTOR3",
	"TYPE_ADJUST_VECTOR3I",
	"TYPE_ADJUST_TRANSFORM2D",
	"TYPE_ADJUST_VECTOR4",
	"TYPE_ADJUST_VECTOR4I",
	"TYPE_ADJUST_PLANE",
	"TYPE_ADJUST_QUATERNION",
	"TYPE_ADJUST_AABB",
	"TYPE_ADJUST_BASIS",
	"TYPE_ADJUST_TRANSFORM3D",
	"TYPE_ADJUST_PROJECTION",
	"TYPE_ADJUST_COLOR",
	"TYPE_ADJUST_STRING_NAME",
	"TYPE_ADJUST_NODE_PATH",
	"TYPE_ADJUST_RID",
	"TYPE_ADJUST_OBJECT",
	"TYPE_ADJUST_CALLABLE",
	"TYPE_ADJUST_SIGNAL",
	"TYPE_ADJUST_DICTIONARY",
	"TYPE_ADJUST_ARRAY",
	"TYPE_ADJUST_PACKED_BYTE_ARRAY",
	"TYPE_ADJUST_PACKED_INT32_ARRAY",
	"TYPE_ADJUST_PACKED_INT64_ARRAY",
	"TYPE_ADJUST_PACKED_FLOAT32_ARRAY",
	"TYPE_ADJUST_PACKED_FLOAT64_ARRAY",
	"TYPE_ADJUST_PACKED_STRING_ARRAY",
	"TYPE_ADJUST_PACKED_VECTOR2_ARRAY",
	"TYPE_ADJUST_PACKED_VECTOR3_ARRAY",
	"TYPE_ADJUST_PACKED_COLOR_ARRAY",
	"TYPE_ADJUST_PACKED_VECTOR4_ARRAY",
	"ASSERT",
	"BREAKPOINT",
	"LINE",
	"NATIVE",
	"END"
};
static_assert(sizeof(OPCODE_NAMES) / sizeof(OPCODE_NAMES[0]) == GDScriptFunction::OPCODE_END + 1, "Update the opcode names for the native translation.");

namespace {

String _hex_float(double p_value) {
	char buf[64];
	snprintf(buf, sizeof(buf), "%a", p_value);
	return String(buf);
}

bool _is_array_type(Variant::Type p_type) {
	return p_type == Variant::PACKED_VECTOR2_ARRAY || p_type == Variant::PACKED_FLOAT32_ARRAY || p_type == Variant::PACKED_INT32_ARRAY || p_type == Variant::PACKED_VECTOR3_ARRAY;
}

String _c_type(Variant::Type p_type) {
	switch (p_type) {
		case Variant::BOOL:
			return "int";
		case Variant::INT:
			return "int64_t";
		case Variant::FLOAT:
			return "double";
		case Variant::VECTOR2:
			return "V2";
		case Variant::VECTOR3:
			return "V3";
		default:
			return _is_array_type(p_type) ? "Arr" : "";
	}
}

// Element type and C element type of the supported packed arrays.
bool _element(Variant::Type p_array, Variant::Type &r_type, String &r_c_elem) {
	switch (p_array) {
#ifndef REAL_T_IS_DOUBLE // The packed vector arrays hold doubles then.
		case Variant::PACKED_VECTOR2_ARRAY:
			r_type = Variant::VECTOR2;
			r_c_elem = "V2";
			return true;
		case Variant::PACKED_VECTOR3_ARRAY:
			r_type = Variant::VECTOR3;
			r_c_elem = "V3";
			return true;
#endif
		case Variant::PACKED_FLOAT32_ARRAY:
			r_type = Variant::FLOAT;
			r_c_elem = "float";
			return true;
		case Variant::PACKED_INT32_ARRAY:
			r_type = Variant::INT;
			r_c_elem = "int32_t";
			return true;
		default:
			return false;
	}
}

const char *PRELUDE =
		"#include <stdint.h>\n#include <stddef.h>\n#include <math.h>\n"
		"typedef struct { float x, y; } V2;\ntypedef struct { float x, y, z; } V3;\n"
		"typedef struct { void *p; int64_t n; } Arr;\n"
		"typedef union { int64_t i; double f; V2 v2; V3 v3; Arr a; } Val;\n"
		"typedef struct { int code; int line; int64_t a; int64_t b; int cont; int pending; void *(*alloc)(void *, int64_t); void *ctx; int neg_resize; } Err;\n"
		"#define U(x) ((uint64_t)(x))\n"
		// minf, maxf, clampf and their int twins: the same expressions as the engine's MIN, MAX and CLAMP.
		"static inline double fmin_gd(double a, double b) { return a < b ? a : b; }\n"
		"static inline double fmax_gd(double a, double b) { return a > b ? a : b; }\n"
		"static inline double fclamp_gd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }\n"
		"static inline int64_t imin_gd(int64_t a, int64_t b) { return a < b ? a : b; }\n"
		"static inline int64_t imax_gd(int64_t a, int64_t b) { return a > b ? a : b; }\n"
		"static inline int64_t iclamp_gd(int64_t x, int64_t lo, int64_t hi) { return x < lo ? lo : (x > hi ? hi : x); }\n"
		"static inline V2 mk2(float x, float y) { V2 r = { x, y }; return r; }\n"
		"static inline V3 mk3(float x, float y, float z) { V3 r = { x, y, z }; return r; }\n"
		"static inline V2 v2_add(V2 a, V2 b) { return mk2(a.x + b.x, a.y + b.y); }\n"
		"static inline V2 v2_sub(V2 a, V2 b) { return mk2(a.x - b.x, a.y - b.y); }\n"
		"static inline V2 v2_mul(V2 a, V2 b) { return mk2(a.x * b.x, a.y * b.y); }\n"
		"static inline V2 v2_div(V2 a, V2 b) { return mk2(a.x / b.x, a.y / b.y); }\n"
		"static inline V2 v2_muls(V2 a, float s) { return mk2(a.x * s, a.y * s); }\n"
		"static inline V2 v2_divs(V2 a, float s) { return mk2(a.x / s, a.y / s); }\n"
		"static inline V2 v2_neg(V2 a) { return mk2(-a.x, -a.y); }\n"
		"static inline V3 v3_add(V3 a, V3 b) { return mk3(a.x + b.x, a.y + b.y, a.z + b.z); }\n"
		"static inline V3 v3_sub(V3 a, V3 b) { return mk3(a.x - b.x, a.y - b.y, a.z - b.z); }\n"
		"static inline V3 v3_mul(V3 a, V3 b) { return mk3(a.x * b.x, a.y * b.y, a.z * b.z); }\n"
		"static inline V3 v3_muls(V3 a, float s) { return mk3(a.x * s, a.y * s, a.z * s); }\n"
		"static inline V3 v3_divs(V3 a, float s) { return mk3(a.x / s, a.y / s, a.z / s); }\n"
		"static inline V3 v3_neg(V3 a) { return mk3(-a.x, -a.y, -a.z); }\n"
		"static inline double v2_len2(V2 a) { return (double)(a.x * a.x + a.y * a.y); }\n"
		"static inline double v2_len(V2 a) { return (double)sqrtf(a.x * a.x + a.y * a.y); }\n"
		"static inline double v2_dot(V2 a, V2 b) { return (double)(a.x * b.x + a.y * b.y); }\n"
		"static inline double v2_dist(V2 a, V2 b) { return (double)sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }\n"
		"static inline V2 v2_norm(V2 a) { float l = a.x * a.x + a.y * a.y; if (l != 0) { l = sqrtf(l); a.x /= l; a.y /= l; } return a; }\n"
		"static inline double v3_len2(V3 a) { return (double)(a.x * a.x + a.y * a.y + a.z * a.z); }\n"
		"static inline double v3_len(V3 a) { return (double)sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }\n"
		"static inline double v3_dot(V3 a, V3 b) { return (double)(a.x * b.x + a.y * b.y + a.z * b.z); }\n"
		"static inline int64_t idiv(int64_t a, int64_t b, Err *e) { if (b == 0) { e->code = 1; return 0; } if (b == -1) return (int64_t)(0 - U(a)); return a / b; }\n"
		"static inline int64_t imod(int64_t a, int64_t b, Err *e) { if (b == 0) { e->code = 2; return 0; } if (b == -1) return 0; return a % b; }\n"
		// Arrays made inside a function live in memory that the engine hands out and takes back after the call.
		"static inline int64_t arr_resize(Arr *a, int64_t n, int64_t es, Err *e) {\n"
		// A negative size is an error message and ERR_INVALID_PARAMETER in the VM; the function goes on.
		"\tif (n < 0) { e->neg_resize++; return 31; }\n"
		"\tif (n == 0) { a->p = 0; a->n = 0; return 0; }\n"
		"\tif (n > (INT64_C(1) << 28)) { e->code = 5; e->a = n; return 0; }\n"
		"\tvoid *p = e->alloc(e->ctx, n * es);\n"
		"\tif (!p) { e->code = 5; e->a = n; return 0; }\n"
		"\tint64_t keep = a->n < n ? a->n : n;\n"
		"\tif (keep > 0) __builtin_memcpy(p, a->p, (size_t)(keep * es));\n"
		"\tif (n > keep) __builtin_memset((char *)p + keep * es, 0, (size_t)((n - keep) * es));\n"
		"\ta->p = p; a->n = n; return 0;\n}\n"
		"static inline void arr_copy(Arr *d, Arr s, int64_t es, Err *e) {\n"
		"\tif (s.n == 0) { d->p = 0; d->n = 0; return; }\n"
		"\tvoid *p = e->alloc(e->ctx, s.n * es);\n"
		"\tif (!p) { e->code = 5; e->a = s.n; return; }\n"
		"\t__builtin_memcpy(p, s.p, (size_t)(s.n * es));\n"
		"\td->p = p; d->n = s.n;\n}\n";

struct Insn {
	int ip = 0;
	int op = 0;
	int size = 0;
};

} // namespace

struct GDScriptNativeTranslator {
	const GDScriptFunction *f;
	const int *code;
	int code_size;
	String reason;
	String body;
	Vector<Variant::Type> slot_types; // NIL = unknown.
	HashSet<int> targets;
	int temp_counter = 0;
	int arg_writes = 0; // Bit per argument: an element of it is written.
	const GDScript *script = nullptr;
	Vector<int> member_indices; // Used members (index into the instance's member array).
	Vector<Variant::Type> member_types;

	int current_line = 0; // Source line of the instruction being translated.
	int fail_line = 0;

	bool fail(const String &p_reason) {
		if (reason.is_empty()) {
			reason = p_reason;
			fail_line = current_line;
		}
		return false;
	}

	static int insn_size(const int *code, int ip, int op, int code_size) {
		using F = GDScriptFunction;
		switch (op) {
			case F::OPCODE_LINE:
				return 2;
			case F::OPCODE_ASSIGN:
				return 3;
			case F::OPCODE_ASSIGN_TRUE:
			case F::OPCODE_ASSIGN_FALSE:
			case F::OPCODE_ASSIGN_NULL:
				return 2;
			case F::OPCODE_OPERATOR:
				return 7 + (int)(sizeof(Variant::ValidatedOperatorEvaluator) / sizeof(int));
			case F::OPCODE_OPERATOR_VALIDATED:
				return 5;
			case F::OPCODE_CONSTRUCT_VALIDATED:
			case F::OPCODE_CALL_UTILITY_VALIDATED:
			case F::OPCODE_CALL_BUILTIN_TYPE_VALIDATED:
				if (ip + 1 >= code_size) {
					return -1;
				}
				return code[ip + 1] + 4;
			case F::OPCODE_GET_NAMED_VALIDATED:
			case F::OPCODE_SET_NAMED_VALIDATED:
				return 4;
			case F::OPCODE_GET_INDEXED_VALIDATED:
			case F::OPCODE_SET_INDEXED_VALIDATED:
				return 5;
			case F::OPCODE_JUMP:
				return 2;
			case F::OPCODE_JUMP_IF:
			case F::OPCODE_JUMP_IF_NOT:
				return 3;
			case F::OPCODE_ITERATE_BEGIN_INT:
			case F::OPCODE_ITERATE_INT:
				return 5;
			case F::OPCODE_ITERATE_BEGIN_RANGE:
				return 7;
			case F::OPCODE_ITERATE_RANGE:
				return 6;
			case F::OPCODE_RETURN:
				return 2;
			case F::OPCODE_RETURN_TYPED_BUILTIN:
				return 3;
			case F::OPCODE_END:
				return 1;
			default:
				return -1;
		}
	}

	String slot_name(int p_index) const { return "s" + itos(p_index); }

	// Index into the list of used members; adds the member if needed. Only plain typed members without setter or getter.
	bool member(int p_index, String &r_expr, Variant::Type &r_type, bool p_for_write) {
		for (int i = 0; i < member_indices.size(); i++) {
			if (member_indices[i] == p_index) {
				r_type = member_types[i];
				if (p_for_write && _is_array_type(r_type)) {
					return fail("assigns a whole packed array member");
				}
				r_expr = (_is_array_type(r_type) ? "m" : "(*m") + itos(p_index) + (_is_array_type(r_type) ? "" : ")");
				return true;
			}
		}
		for (const KeyValue<StringName, GDScript::MemberInfo> &E : script->member_indices) {
			if (E.value.index != p_index) {
				continue;
			}
			const GDScriptDataType &dt = E.value.data_type;
			if (!E.value.setter.is_empty() || !E.value.getter.is_empty()) {
				return fail("uses member " + String(E.key) + " with a setter or getter");
			}
			if (dt.kind != GDScriptDataType::BUILTIN || _c_type(dt.builtin_type).is_empty()) {
				return fail("member " + String(E.key) + " has no supported type");
			}
			member_indices.push_back(p_index);
			member_types.push_back(dt.builtin_type);
			return member(p_index, r_expr, r_type, p_for_write);
		}
		return fail("unknown member");
	}

	// Operand for reading: returns its C expression and type.
	bool operand(int p_addr, String &r_expr, Variant::Type &r_type) {
		const int type = (p_addr & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS;
		const int index = p_addr & GDScriptFunction::ADDR_MASK;
		if (type == GDScriptFunction::ADDR_TYPE_STACK) {
			if (index < GDScriptFunction::FIXED_ADDRESSES_MAX) {
				return fail("uses self or the class");
			}
			if (index >= slot_types.size() || slot_types[index] == Variant::NIL) {
				return fail("reads a variable before it is known (slot " + itos(index) + ")");
			}
			r_expr = slot_name(index);
			r_type = slot_types[index];
			return true;
		}
		if (type == GDScriptFunction::ADDR_TYPE_CONSTANT) {
			if (index < 0 || index >= f->constants.size()) {
				return fail("bad constant");
			}
			const Variant &v = f->constants[index];
			r_type = v.get_type();
			switch (r_type) {
				case Variant::BOOL:
					r_expr = bool(v) ? "1" : "0";
					return true;
				case Variant::INT:
					r_expr = "INT64_C(" + itos(int64_t(v)) + ")";
					if (int64_t(v) == INT64_MIN) {
						r_expr = "(-INT64_C(9223372036854775807) - 1)";
					}
					return true;
				case Variant::FLOAT:
					if (!Math::is_finite(double(v))) {
						return fail("non-finite float constant");
					}
					r_expr = _hex_float(double(v));
					return true;
				case Variant::VECTOR2: {
					const Vector2 c = v;
					r_expr = "mk2(" + _hex_float(c.x) + "f," + _hex_float(c.y) + "f)";
					return true;
				}
				case Variant::VECTOR3: {
					const Vector3 c = v;
					r_expr = "mk3(" + _hex_float(c.x) + "f," + _hex_float(c.y) + "f," + _hex_float(c.z) + "f)";
					return true;
				}
				default:
					return fail("constant of type " + Variant::get_type_name(r_type));
			}
		}
		if (type == GDScriptFunction::ADDR_TYPE_MEMBER) {
			return member(index, r_expr, r_type, false);
		}
		return fail("bad address");
	}

	// Slot written by an instruction: declares its type or checks it against the earlier one.
	bool dest(int p_addr, Variant::Type p_type, String &r_name) {
		const int type = (p_addr & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS;
		const int index = p_addr & GDScriptFunction::ADDR_MASK;
		if (type == GDScriptFunction::ADDR_TYPE_MEMBER) {
			Variant::Type mt;
			if (!member(index, r_name, mt, true)) {
				return false;
			}
			if (mt != p_type) {
				return fail("assigns " + Variant::get_type_name(p_type) + " to a " + Variant::get_type_name(mt) + " member");
			}
			return true;
		}
		if (type != GDScriptFunction::ADDR_TYPE_STACK || index < GDScriptFunction::FIXED_ADDRESSES_MAX) {
			return fail("writes a fixed slot");
		}
		if (_c_type(p_type).is_empty()) {
			return fail("value of type " + Variant::get_type_name(p_type));
		}
		if (index >= slot_types.size()) {
			return fail("slot out of range");
		}
		if (slot_types[index] != Variant::NIL && slot_types[index] != p_type) {
			return fail("slot " + itos(index) + " used with two types (" + Variant::get_type_name(slot_types[index]) + " and " + Variant::get_type_name(p_type) + ")");
		}
		slot_types.write[index] = p_type;
		r_name = slot_name(index);
		return true;
	}

	bool binary_op(Variant::Operator p_op, Variant::Type ta, Variant::Type tb, const String &a, const String &b, String &r_expr, Variant::Type &r_type) {
		const bool na = ta == Variant::INT || ta == Variant::FLOAT;
		const bool nb = tb == Variant::INT || tb == Variant::FLOAT;
		auto cmp = [&](const char *c_op) {
			r_type = Variant::BOOL;
			if (ta == Variant::INT && tb == Variant::INT) {
				r_expr = "(" + a + " " + c_op + " " + b + ")";
			} else {
				r_expr = "((double)" + a + " " + c_op + " (double)" + b + ")";
			}
			return true;
		};
		if (na && nb) {
			const bool ints = ta == Variant::INT && tb == Variant::INT;
			switch (p_op) {
				case Variant::OP_ADD:
				case Variant::OP_SUBTRACT:
				case Variant::OP_MULTIPLY: {
					const char *c_op = p_op == Variant::OP_ADD ? "+" : (p_op == Variant::OP_SUBTRACT ? "-" : "*");
					if (ints) {
						r_type = Variant::INT;
						r_expr = "(int64_t)(U(" + a + ") " + c_op + " U(" + b + "))";
					} else {
						r_type = Variant::FLOAT;
						r_expr = "((double)" + a + " " + c_op + " (double)" + b + ")";
					}
					return true;
				}
				case Variant::OP_DIVIDE:
					if (ints) {
						r_type = Variant::INT;
						r_expr = "idiv(" + a + "," + b + ",e)";
					} else {
						r_type = Variant::FLOAT;
						r_expr = "((double)" + a + " / (double)" + b + ")";
					}
					return true;
				case Variant::OP_MODULE:
					if (!ints) {
						return false;
					}
					r_type = Variant::INT;
					r_expr = "imod(" + a + "," + b + ",e)";
					return true;
				case Variant::OP_LESS:
					return cmp("<");
				case Variant::OP_LESS_EQUAL:
					return cmp("<=");
				case Variant::OP_GREATER:
					return cmp(">");
				case Variant::OP_GREATER_EQUAL:
					return cmp(">=");
				case Variant::OP_EQUAL:
					return cmp("==");
				case Variant::OP_NOT_EQUAL:
					return cmp("!=");
				default:
					return false;
			}
		}
		const bool v2a = ta == Variant::VECTOR2, v2b = tb == Variant::VECTOR2, v3a = ta == Variant::VECTOR3, v3b = tb == Variant::VECTOR3;
		if (v2a && v2b) {
			r_type = Variant::VECTOR2;
			switch (p_op) {
				case Variant::OP_ADD:
					r_expr = "v2_add(" + a + "," + b + ")";
					return true;
				case Variant::OP_SUBTRACT:
					r_expr = "v2_sub(" + a + "," + b + ")";
					return true;
				case Variant::OP_MULTIPLY:
					r_expr = "v2_mul(" + a + "," + b + ")";
					return true;
				case Variant::OP_DIVIDE:
					r_expr = "v2_div(" + a + "," + b + ")";
					return true;
				case Variant::OP_EQUAL:
					r_type = Variant::BOOL;
					r_expr = "((" + a + ").x == (" + b + ").x && (" + a + ").y == (" + b + ").y)";
					return true;
				default:
					return false;
			}
		}
		if (v2a && tb == Variant::FLOAT) {
			r_type = Variant::VECTOR2;
			if (p_op == Variant::OP_MULTIPLY) {
				r_expr = "v2_muls(" + a + ",(float)" + b + ")";
				return true;
			}
			if (p_op == Variant::OP_DIVIDE) {
				r_expr = "v2_divs(" + a + ",(float)" + b + ")";
				return true;
			}
			return false;
		}
		if (ta == Variant::FLOAT && v2b && p_op == Variant::OP_MULTIPLY) {
			r_type = Variant::VECTOR2;
			r_expr = "v2_muls(" + b + ",(float)" + a + ")";
			return true;
		}
		if (v3a && v3b) {
			r_type = Variant::VECTOR3;
			switch (p_op) {
				case Variant::OP_ADD:
					r_expr = "v3_add(" + a + "," + b + ")";
					return true;
				case Variant::OP_SUBTRACT:
					r_expr = "v3_sub(" + a + "," + b + ")";
					return true;
				case Variant::OP_MULTIPLY:
					r_expr = "v3_mul(" + a + "," + b + ")";
					return true;
				default:
					return false;
			}
		}
		if (v3a && tb == Variant::FLOAT) {
			r_type = Variant::VECTOR3;
			if (p_op == Variant::OP_MULTIPLY) {
				r_expr = "v3_muls(" + a + ",(float)" + b + ")";
				return true;
			}
			if (p_op == Variant::OP_DIVIDE) {
				r_expr = "v3_divs(" + a + ",(float)" + b + ")";
				return true;
			}
			return false;
		}
		if (ta == Variant::FLOAT && v3b && p_op == Variant::OP_MULTIPLY) {
			r_type = Variant::VECTOR3;
			r_expr = "v3_muls(" + b + ",(float)" + a + ")";
			return true;
		}
		return false;
	}

	bool resolve_operator(int p_index, Variant::Operator &r_op, Variant::Type &r_a, Variant::Type &r_b) {
		if (p_index < 0 || p_index >= f->operator_funcs.size()) {
			return fail("bad operator index");
		}
		const Variant::ValidatedOperatorEvaluator evaluator = f->operator_funcs[p_index];
		for (int op = 0; op < Variant::OP_MAX; op++) {
			for (int a = 0; a < Variant::VARIANT_MAX; a++) {
				for (int b = 0; b < Variant::VARIANT_MAX; b++) {
					if (Variant::get_validated_operator_evaluator((Variant::Operator)op, (Variant::Type)a, (Variant::Type)b) == evaluator) {
						r_op = (Variant::Operator)op;
						r_a = (Variant::Type)a;
						r_b = (Variant::Type)b;
						return true;
					}
				}
			}
		}
		return fail("unknown operator evaluator");
	}

	bool emit_binary(int p_dst, int p_a, int p_b, Variant::Operator p_op, bool p_known, Variant::Type p_ta_hint, Variant::Type p_tb_hint) {
		String a, b, d, expr;
		Variant::Type ta, tb, tr;
		if (p_b == GDScriptFunction::ADDR_NIL) {
			// Unary operator.
			if (!operand(p_a, a, ta)) {
				return false;
			}
			if (p_op == Variant::OP_NEGATE) {
				tr = ta;
				switch (ta) {
					case Variant::INT:
						expr = "(int64_t)(0 - U(" + a + "))";
						break;
					case Variant::FLOAT:
						expr = "(-" + a + ")";
						break;
					case Variant::VECTOR2:
						expr = "v2_neg(" + a + ")";
						break;
					case Variant::VECTOR3:
						expr = "v3_neg(" + a + ")";
						break;
					default:
						return fail("negation of " + Variant::get_type_name(ta));
				}
			} else if (p_op == Variant::OP_NOT && ta == Variant::BOOL) {
				tr = Variant::BOOL;
				expr = "(!" + a + ")";
			} else {
				return fail(String("unary operator ") + Variant::get_operator_name(p_op));
			}
			if (!dest(p_dst, tr, d)) {
				return false;
			}
			body += "\t" + d + " = " + expr + ";\n";
			return true;
		}
		if (!operand(p_a, a, ta) || !operand(p_b, b, tb)) {
			return false;
		}
		if (p_known && (ta != p_ta_hint || tb != p_tb_hint)) {
			return fail("operand types differ from the validated operator");
		}
		if (!binary_op(p_op, ta, tb, a, b, expr, tr)) {
			return fail("operator " + String(Variant::get_operator_name(p_op)) + " on " + Variant::get_type_name(ta) + " and " + Variant::get_type_name(tb));
		}
		if (!dest(p_dst, tr, d)) {
			return false;
		}
		body += "\t" + d + " = " + expr + ";\n\tif (e->code) { if (!e->cont) { e->line = " + itos(current_line) + "; return e->code; } e->pending |= e->code; e->code = 0; }\n";
		return true;
	}

	// Maps a utility function to a C expression.
	bool utility(const StringName &p_name, const Vector<String> &args, const Vector<Variant::Type> &types, String &r_expr, Variant::Type &r_type) {
		const String n = p_name;
		auto all = [&](Variant::Type t) {
			for (int i = 0; i < types.size(); i++) {
				if (types[i] != t) {
					return false;
				}
			}
			return true;
		};
		if (args.size() == 1 && all(Variant::FLOAT)) {
			static const char *one[][2] = { { "sqrt", "sqrt" }, { "sin", "sin" }, { "cos", "cos" }, { "tan", "tan" }, { "floor", "floor" }, { "ceil", "ceil" }, { "absf", "fabs" }, { "exp", "exp" }, { "log", "log" }, { "acos", "acos" }, { "asin", "asin" }, { "atan", "atan" } };
			for (const auto &e : one) {
				if (n == e[0]) {
					r_expr = String(e[1]) + "(" + args[0] + ")";
					r_type = Variant::FLOAT;
					return true;
				}
			}
		}
		if (args.size() == 2 && all(Variant::FLOAT)) {
			if (n == "minf") {
				r_expr = "fmin_gd(" + args[0] + "," + args[1] + ")";
			} else if (n == "maxf") {
				r_expr = "fmax_gd(" + args[0] + "," + args[1] + ")";
			} else if (n == "pow") {
				r_expr = "pow(" + args[0] + "," + args[1] + ")";
			} else if (n == "atan2") {
				r_expr = "atan2(" + args[0] + "," + args[1] + ")";
			} else {
				return false;
			}
			r_type = Variant::FLOAT;
			return true;
		}
		if (args.size() == 3 && all(Variant::FLOAT)) {
			if (n == "clampf") {
				r_expr = "fclamp_gd(" + args[0] + "," + args[1] + "," + args[2] + ")";
			} else if (n == "lerpf") {
				// The engine's lerpf: from + (to - from) * weight.
				r_expr = "(" + args[0] + " + (" + args[1] + " - " + args[0] + ") * " + args[2] + ")";
			} else {
				return false;
			}
			r_type = Variant::FLOAT;
			return true;
		}
		if (args.size() == 2 && all(Variant::INT) && (n == "mini" || n == "maxi")) {
			r_expr = String(n == "mini" ? "imin_gd(" : "imax_gd(") + args[0] + "," + args[1] + ")";
			r_type = Variant::INT;
			return true;
		}
		if (args.size() == 3 && all(Variant::INT) && n == "clampi") {
			r_expr = "iclamp_gd(" + args[0] + "," + args[1] + "," + args[2] + ")";
			r_type = Variant::INT;
			return true;
		}
		if (args.size() == 1 && all(Variant::INT) && n == "absi") {
			r_expr = "(" + args[0] + " < 0 ? (int64_t)(0 - U(" + args[0] + ")) : " + args[0] + ")";
			r_type = Variant::INT;
			return true;
		}
		return false;
	}

	bool run(String &r_code, const String &p_symbol) {
		const int stack = f->get_max_stack_size();
		slot_types.resize(stack);
		slot_types.fill(Variant::NIL);

		// Pass 1: instruction boundaries and jump targets.
		Vector<Insn> insns;
		for (int ip = 0; ip < code_size;) {
			Insn in;
			in.ip = ip;
			in.op = code[ip];
			in.size = insn_size(code, ip, in.op, code_size);
			if (in.op == GDScriptFunction::OPCODE_LINE && ip + 1 < code_size) {
				current_line = code[ip + 1];
			}
			if (in.size <= 0 || ip + in.size > code_size) {
				return fail(unsupported_reason(in.op));
			}
			using F = GDScriptFunction;
			switch (in.op) {
				case F::OPCODE_JUMP:
					targets.insert(code[ip + 1]);
					break;
				case F::OPCODE_JUMP_IF:
				case F::OPCODE_JUMP_IF_NOT:
					targets.insert(code[ip + 2]);
					break;
				case F::OPCODE_ITERATE_BEGIN_INT:
				case F::OPCODE_ITERATE_INT:
					targets.insert(code[ip + 4]);
					break;
				case F::OPCODE_ITERATE_BEGIN_RANGE:
					targets.insert(code[ip + 6]);
					break;
				case F::OPCODE_ITERATE_RANGE:
					targets.insert(code[ip + 5]);
					break;
			}
			insns.push_back(in);
			ip += in.size;
		}

		// Arguments are the first slots after the fixed ones.
		const int argc = f->get_argument_count();
		if (f->is_vararg()) {
			return fail("takes a variable number of arguments");
		}
		if (f->_default_arg_count > 0) {
			return fail("has default argument values");
		}
		String prologue;
		for (int i = 0; i < argc; i++) {
			const GDScriptDataType &dt = f->argument_types[i];
			if (dt.kind != GDScriptDataType::BUILTIN || _c_type(dt.builtin_type).is_empty()) {
				return fail("argument " + itos(i) + " has no supported type");
			}
			slot_types.write[GDScriptFunction::FIXED_ADDRESSES_MAX + i] = dt.builtin_type;
		}
		if (f->return_type.kind == GDScriptDataType::BUILTIN && !_c_type(f->return_type.builtin_type).is_empty()) {
		} else if (f->return_type.kind == GDScriptDataType::BUILTIN && f->return_type.builtin_type == Variant::NIL) {
		} else {
			return fail("return type is not a supported builtin type");
		}

		using F = GDScriptFunction;
		for (const Insn &in : insns) {
			const int ip = in.ip;
			if (targets.has(ip)) {
				body += "L" + itos(ip) + ":;\n";
			}
			switch (in.op) {
				case F::OPCODE_LINE:
					current_line = code[ip + 1];
					break;
				case F::OPCODE_ASSIGN: {
					String s, d;
					Variant::Type t;
					if (!operand(code[ip + 2], s, t) || !dest(code[ip + 1], t, d)) {
						return false;
					}
					if (_is_array_type(t)) {
						// Packed arrays are values: the copy is made now (the VM shares it until one of them is written).
						Variant::Type et;
						String ce;
						_element(t, et, ce);
						body += "\tarr_copy(&" + d + ", " + s + ", sizeof(" + ce + "), e);\n\tif (e->code) { e->line = " + itos(current_line) + "; return e->code; }\n";
						break;
					}
					body += "\t" + d + " = " + s + ";\n";
				} break;
				case F::OPCODE_ASSIGN_NULL: {
					// The compiler clears temporaries that held a packed array.
					const int a = code[ip + 1];
					const int type = (a & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS;
					const int index = a & GDScriptFunction::ADDR_MASK;
					if (type != GDScriptFunction::ADDR_TYPE_STACK || index < GDScriptFunction::FIXED_ADDRESSES_MAX || index >= slot_types.size()) {
						return fail("assigns null");
					}
					if (_is_array_type(slot_types[index])) {
						body += "\t" + slot_name(index) + ".p = 0;\n\t" + slot_name(index) + ".n = 0;\n";
					} else if (slot_types[index] != Variant::NIL) {
						return fail("assigns null");
					}
				} break;
				case F::OPCODE_ASSIGN_TRUE:
				case F::OPCODE_ASSIGN_FALSE: {
					String d;
					if (!dest(code[ip + 1], Variant::BOOL, d)) {
						return false;
					}
					body += "\t" + d + String(in.op == F::OPCODE_ASSIGN_TRUE ? " = 1;\n" : " = 0;\n");
				} break;
				case F::OPCODE_OPERATOR_VALIDATED: {
					Variant::Operator op;
					Variant::Type ta, tb;
					if (!resolve_operator(code[ip + 4], op, ta, tb)) {
						return false;
					}
					if (!emit_binary(code[ip + 3], code[ip + 1], code[ip + 2], op, true, ta, tb)) {
						return false;
					}
				} break;
				case F::OPCODE_OPERATOR: {
					const Variant::Operator op = (Variant::Operator)code[ip + 4];
					if (!emit_binary(code[ip + 3], code[ip + 1], code[ip + 2], op, false, Variant::NIL, Variant::NIL)) {
						return false;
					}
				} break;
				case F::OPCODE_CONSTRUCT_VALIDATED: {
					const int n = code[ip + 1];
					const int argn = code[ip + 2 + n];
					const int ctor = code[ip + 3 + n];
					if (argn != n - 1 || ctor < 0 || ctor >= f->constructors.size()) {
						return fail("bad construct");
					}
					Variant::Type ctype = Variant::NIL;
					for (int t = 0; t < Variant::VARIANT_MAX && ctype == Variant::NIL; t++) {
						for (int c = 0; c < Variant::get_constructor_count((Variant::Type)t); c++) {
							if (Variant::get_validated_constructor((Variant::Type)t, c) == f->constructors[ctor]) {
								ctype = (Variant::Type)t;
								break;
							}
						}
					}
					Vector<String> a;
					Vector<Variant::Type> at;
					for (int i = 0; i < argn; i++) {
						String s;
						Variant::Type t;
						if (!operand(code[ip + 2 + i], s, t)) {
							return false;
						}
						a.push_back(s);
						at.push_back(t);
					}
					String expr, d;
					if (_is_array_type(ctype) && argn == 0) {
						// A new empty array: it gets its memory when it is resized.
						expr = "(Arr){0, 0}";
					} else if (ctype == Variant::FLOAT && argn == 1 && (at[0] == Variant::INT || at[0] == Variant::FLOAT)) {
						expr = "(double)" + a[0];
					} else if (ctype == Variant::INT && argn == 1 && at[0] == Variant::FLOAT) {
						expr = "(int64_t)" + a[0];
					} else if (ctype == Variant::INT && argn == 1 && at[0] == Variant::INT) {
						expr = a[0];
					} else if (ctype == Variant::VECTOR2 && argn == 2 && at[0] == Variant::FLOAT && at[1] == Variant::FLOAT) {
						expr = "mk2((float)" + a[0] + ",(float)" + a[1] + ")";
					} else if (ctype == Variant::VECTOR3 && argn == 3 && at[0] == Variant::FLOAT && at[1] == Variant::FLOAT && at[2] == Variant::FLOAT) {
						expr = "mk3((float)" + a[0] + ",(float)" + a[1] + ",(float)" + a[2] + ")";
					} else {
						return fail("constructor of " + Variant::get_type_name(ctype));
					}
					if (!dest(code[ip + 2 + argn], ctype, d)) {
						return false;
					}
					body += "\t" + d + " = " + expr + ";\n";
				} break;
				case F::OPCODE_CALL_UTILITY_VALIDATED: {
					const int n = code[ip + 1];
					const int argn = code[ip + 2 + n];
					const int idx = code[ip + 3 + n];
					if (argn != n - 1 || idx < 0 || idx >= f->utilities.size()) {
						return fail("bad utility call");
					}
					StringName uname;
					List<StringName> names;
					Variant::get_utility_function_list(&names);
					for (const StringName &un : names) {
						if (Variant::get_validated_utility_function(un) == f->utilities[idx]) {
							uname = un;
							break;
						}
					}
					Vector<String> a;
					Vector<Variant::Type> at;
					for (int i = 0; i < argn; i++) {
						String s;
						Variant::Type t;
						if (!operand(code[ip + 2 + i], s, t)) {
							return false;
						}
						a.push_back(s);
						at.push_back(t);
					}
					String expr, d;
					Variant::Type rt;
					if (!utility(uname, a, at, expr, rt)) {
						return fail("utility function " + String(uname));
					}
					if (!dest(code[ip + 2 + argn], rt, d)) {
						return false;
					}
					body += "\t" + d + " = " + expr + ";\n";
				} break;
				case F::OPCODE_CALL_BUILTIN_TYPE_VALIDATED: {
					const int n = code[ip + 1];
					const int argn = code[ip + 2 + n];
					const int idx = code[ip + 3 + n];
					if (argn != n - 2 || idx < 0 || idx >= f->builtin_methods.size()) {
						return fail("bad method call");
					}
					String base;
					Variant::Type bt;
					if (!operand(code[ip + 2 + argn], base, bt)) {
						return false;
					}
					StringName mname;
					List<StringName> names;
					Variant::get_builtin_method_list(bt, &names);
					for (const StringName &mn : names) {
						if (Variant::get_validated_builtin_method(bt, mn) == f->builtin_methods[idx]) {
							mname = mn;
							break;
						}
					}
					Vector<String> a;
					Vector<Variant::Type> at;
					for (int i = 0; i < argn; i++) {
						String s;
						Variant::Type t;
						if (!operand(code[ip + 2 + i], s, t)) {
							return false;
						}
						a.push_back(s);
						at.push_back(t);
					}
					const String m = mname;
					const String prefix = bt == Variant::VECTOR2 ? "v2_" : (bt == Variant::VECTOR3 ? "v3_" : "");
					String expr;
					Variant::Type rt = Variant::FLOAT;
					const bool is_size = _is_array_type(bt) && argn == 0 && m == "size";
					const bool is_resize = _is_array_type(bt) && argn == 1 && m == "resize";
					bool resize_check = false;
					if (prefix.is_empty() && !is_size && !is_resize) {
						return fail("method " + m + " on " + Variant::get_type_name(bt));
					}
					if (is_resize) {
						// Only arrays that belong to this call (locals and arguments): a member array is shared with the object.
						const int base_addr = code[ip + 2 + argn];
						if (((base_addr & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS) != GDScriptFunction::ADDR_TYPE_STACK || at[0] != Variant::INT) {
							return fail("resizes an array that is not a local variable or argument");
						}
						Variant::Type et;
						String ce;
						_element(bt, et, ce);
						expr = "arr_resize(&" + base + ", " + a[0] + ", (int64_t)sizeof(" + ce + "), e)";
						rt = Variant::INT;
						resize_check = true;
					} else if (is_size) {
						expr = "(int64_t)" + base + ".n";
						rt = Variant::INT;
					} else if (argn == 0 && m == "length_squared") {
						expr = prefix + "len2(" + base + ")";
					} else if (argn == 0 && m == "length") {
						expr = prefix + "len(" + base + ")";
					} else if (argn == 1 && m == "dot") {
						expr = prefix + "dot(" + base + "," + a[0] + ")";
					} else if (argn == 1 && m == "distance_to" && bt == Variant::VECTOR2) {
						expr = "v2_dist(" + base + "," + a[0] + ")";
					} else if (argn == 0 && m == "normalized" && bt == Variant::VECTOR2) {
						expr = "v2_norm(" + base + ")";
						rt = Variant::VECTOR2;
					} else {
						return fail("method " + m + " on " + Variant::get_type_name(bt));
					}
					String d;
					if (!dest(code[ip + 3 + argn], rt, d)) {
						return false;
					}
					body += "\t" + d + " = " + expr + ";\n";
					if (resize_check) {
						body += "\tif (e->code) { e->line = " + itos(current_line) + "; return e->code; }\n";
					}
				} break;
				case F::OPCODE_GET_NAMED_VALIDATED:
				case F::OPCODE_SET_NAMED_VALIDATED: {
					const bool get = in.op == F::OPCODE_GET_NAMED_VALIDATED;
					const int idx = code[ip + 3];
					String base;
					Variant::Type bt;
					const int base_addr = get ? code[ip + 1] : code[ip + 1];
					if (!operand(base_addr, base, bt)) {
						return false;
					}
					if (bt != Variant::VECTOR2 && bt != Variant::VECTOR3) {
						return fail("member access on " + Variant::get_type_name(bt));
					}
					StringName member;
					List<StringName> names;
					Variant::get_member_list(bt, &names);
					for (const StringName &mn : names) {
						if (get) {
							if (idx >= 0 && idx < f->getters.size() && Variant::get_member_validated_getter(bt, mn) == f->getters[idx]) {
								member = mn;
								break;
							}
						} else if (idx >= 0 && idx < f->setters.size() && Variant::get_member_validated_setter(bt, mn) == f->setters[idx]) {
							member = mn;
							break;
						}
					}
					const String m = member;
					if (m != "x" && m != "y" && !(m == "z" && bt == Variant::VECTOR3)) {
						return fail("member " + m + " of " + Variant::get_type_name(bt));
					}
					if (get) {
						String d;
						if (!dest(code[ip + 2], Variant::FLOAT, d)) {
							return false;
						}
						body += "\t" + d + " = (double)" + base + "." + m + ";\n";
					} else {
						String v;
						Variant::Type vt;
						if (!operand(code[ip + 2], v, vt) || vt != Variant::FLOAT) {
							return fail("set member with a non-float value");
						}
						body += "\t" + base + "." + m + " = (float)" + v + ";\n";
					}
				} break;
				case F::OPCODE_GET_INDEXED_VALIDATED:
				case F::OPCODE_SET_INDEXED_VALIDATED: {
					const bool get = in.op == F::OPCODE_GET_INDEXED_VALIDATED;
					String base, idx;
					Variant::Type bt, it;
					if (!operand(code[ip + 1], base, bt) || !operand(code[ip + 2], idx, it)) {
						return false;
					}
					Variant::Type et;
					String ce;
					if (!_is_array_type(bt) || !_element(bt, et, ce) || it != Variant::INT) {
						return fail("indexed access on " + Variant::get_type_name(bt));
					}
					if (!get) {
						const int base_addr = code[ip + 1];
						const int base_index = base_addr & GDScriptFunction::ADDR_MASK;
						if (((base_addr & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS) == GDScriptFunction::ADDR_TYPE_STACK && base_index >= GDScriptFunction::FIXED_ADDRESSES_MAX && base_index - GDScriptFunction::FIXED_ADDRESSES_MAX < f->get_argument_count() && base_index - GDScriptFunction::FIXED_ADDRESSES_MAX < 32) {
							arg_writes |= 1 << (base_index - GDScriptFunction::FIXED_ADDRESSES_MAX);
						}
					}
					const String i = "i" + itos(temp_counter++);
					body += "\t{ int64_t " + i + " = " + idx + "; int64_t " + i + "o = " + i + "; if (" + i + " < 0) " + i + " += " + base + ".n; if (" + i + " < 0 || " + i + " >= " + base + ".n) { e->code = " + String(get ? "3" : "4") + "; e->line = " + itos(current_line) + "; e->a = " + i + "o; e->b = " + itos((int)bt) + "; return e->code; }\n";
					if (get) {
						String d;
						if (!dest(code[ip + 3], et, d)) {
							return false;
						}
						body += "\t" + d + " = " + (et == Variant::FLOAT ? "(double)" : (et == Variant::INT ? "(int64_t)" : "")) + "((" + ce + " *)" + base + ".p)[" + i + "]; }\n";
					} else {
						String v;
						Variant::Type vt;
						if (!operand(code[ip + 3], v, vt) || vt != et) {
							return fail("indexed set with a value of another type");
						}
						body += "\t((" + ce + " *)" + base + ".p)[" + i + "] = " + (et == Variant::FLOAT ? "(float)" : (et == Variant::INT ? "(int32_t)" : "")) + v + "; }\n";
					}
				} break;
				case F::OPCODE_JUMP:
					body += "\tgoto L" + itos(code[ip + 1]) + ";\n";
					break;
				case F::OPCODE_JUMP_IF:
				case F::OPCODE_JUMP_IF_NOT: {
					String c;
					Variant::Type ct;
					if (!operand(code[ip + 1], c, ct)) {
						return false;
					}
					if (ct != Variant::BOOL) {
						return fail("condition is not a bool");
					}
					body += String("\tif (") + (in.op == F::OPCODE_JUMP_IF ? "" : "!") + c + ") goto L" + itos(code[ip + 2]) + ";\n";
				} break;
				case F::OPCODE_ITERATE_BEGIN_INT: {
					String counter, container, it;
					Variant::Type ctt;
					if (!operand(code[ip + 2], container, ctt) || ctt != Variant::INT || !dest(code[ip + 1], Variant::INT, counter) || !dest(code[ip + 3], Variant::INT, it)) {
						return fail("for loop over a non-int container");
					}
					body += "\t" + counter + " = 0;\n\tif (!(" + container + " > 0)) goto L" + itos(code[ip + 4]) + ";\n\t" + it + " = 0;\n";
				} break;
				case F::OPCODE_ITERATE_INT: {
					String counter, container, it;
					Variant::Type ctt;
					if (!operand(code[ip + 2], container, ctt) || ctt != Variant::INT || !dest(code[ip + 1], Variant::INT, counter) || !dest(code[ip + 3], Variant::INT, it)) {
						return false;
					}
					body += "\t" + counter + " += 1;\n\tif (" + counter + " >= " + container + ") goto L" + itos(code[ip + 4]) + ";\n\t" + it + " = " + counter + ";\n";
				} break;
				case F::OPCODE_ITERATE_BEGIN_RANGE: {
					String counter, from, to, step, it;
					Variant::Type t1, t2, t3;
					if (!operand(code[ip + 2], from, t1) || !operand(code[ip + 3], to, t2) || !operand(code[ip + 4], step, t3) || t1 != Variant::INT || t2 != Variant::INT || t3 != Variant::INT || !dest(code[ip + 1], Variant::INT, counter) || !dest(code[ip + 5], Variant::INT, it)) {
						return fail("range loop with non-int values");
					}
					body += "\t" + counter + " = " + from + ";\n\tif (!(" + from + " == " + to + " ? 0 : (" + from + " < " + to + " ? " + step + " > 0 : " + step + " < 0))) goto L" + itos(code[ip + 6]) + ";\n\t" + it + " = " + from + ";\n";
				} break;
				case F::OPCODE_ITERATE_RANGE: {
					String counter, to, step, it;
					Variant::Type t2, t3;
					if (!operand(code[ip + 2], to, t2) || !operand(code[ip + 3], step, t3) || t2 != Variant::INT || t3 != Variant::INT || !dest(code[ip + 1], Variant::INT, counter) || !dest(code[ip + 4], Variant::INT, it)) {
						return false;
					}
					body += "\t" + counter + " = (int64_t)(U(" + counter + ") + U(" + step + "));\n\tif ((" + step + " < 0 && " + counter + " <= " + to + ") || (" + step + " > 0 && " + counter + " >= " + to + ")) goto L" + itos(code[ip + 5]) + ";\n\t" + it + " = " + counter + ";\n";
				} break;
				case F::OPCODE_RETURN:
				case F::OPCODE_RETURN_TYPED_BUILTIN: {
					if (code[ip + 1] == GDScriptFunction::ADDR_NIL && f->return_type.kind == GDScriptDataType::BUILTIN && f->return_type.builtin_type == Variant::NIL) {
						body += "\treturn 0;\n";
						break;
					}
					String v;
					Variant::Type vt;
					if (!operand(code[ip + 1], v, vt)) {
						return false;
					}
					Variant::Type want = f->return_type.builtin_type;
					if (f->return_type.kind != GDScriptDataType::BUILTIN || want == Variant::NIL) {
						return fail("returns a value from a function without a typed return");
					}
					String conv = v;
					if (vt != want) {
						if (vt == Variant::INT && want == Variant::FLOAT) {
							conv = "(double)" + v;
						} else {
							return fail("returns " + Variant::get_type_name(vt) + " as " + Variant::get_type_name(want));
						}
					}
					const char *field = want == Variant::INT || want == Variant::BOOL ? "i" : (want == Variant::FLOAT ? "f" : (want == Variant::VECTOR2 ? "v2" : "v3"));
					if (_is_array_type(want)) {
						body += "\tret->a = " + conv + ";\n\treturn 0;\n";
					} else if (want == Variant::VECTOR2) {
						body += "\tret->v2 = " + conv + ";\n\treturn 0;\n";
					} else if (want == Variant::VECTOR3) {
						body += "\tret->v3 = " + conv + ";\n\treturn 0;\n";
					} else {
						body += String("\tret->") + field + " = " + conv + ";\n\treturn 0;\n";
					}
				} break;
				case F::OPCODE_END:
					body += "\treturn 0;\n";
					break;
				default:
					return fail(unsupported_reason(in.op));
			}
		}

		String decl;
		for (int i = GDScriptFunction::FIXED_ADDRESSES_MAX + argc; i < slot_types.size(); i++) {
			if (slot_types[i] != Variant::NIL) {
				const String ct = _c_type(slot_types[i]);
				decl += "\t" + ct + " " + slot_name(i) + ";\n\t__builtin_memset(&" + slot_name(i) + ", 0, sizeof(" + slot_name(i) + "));\n";
			}
		}
		for (int i = 0; i < argc; i++) {
			const Variant::Type t = slot_types[GDScriptFunction::FIXED_ADDRESSES_MAX + i];
			String init;
			switch (t) {
				case Variant::BOOL:
					init = "(int)args[" + itos(i) + "].i";
					break;
				case Variant::INT:
					init = "args[" + itos(i) + "].i";
					break;
				case Variant::FLOAT:
					init = "args[" + itos(i) + "].f";
					break;
				case Variant::VECTOR2:
					init = "args[" + itos(i) + "].v2";
					break;
				case Variant::VECTOR3:
					init = "args[" + itos(i) + "].v3";
					break;
				default:
					init = "args[" + itos(i) + "].a";
					break;
			}
			prologue += "\t" + _c_type(t) + " " + slot_name(GDScriptFunction::FIXED_ADDRESSES_MAX + i) + " = " + init + ";\n";
		}
		for (int k = 0; k < member_indices.size(); k++) {
			const Variant::Type mt = member_types[k];
			if (_is_array_type(mt)) {
				prologue += "\tArr m" + itos(member_indices[k]) + " = *(Arr *)members[" + itos(k) + "];\n";
			} else {
				const String ct = mt == Variant::BOOL ? String("uint8_t") : _c_type(mt);
				prologue += "\t" + ct + " *m" + itos(member_indices[k]) + " = (" + ct + " *)members[" + itos(k) + "];\n";
			}
		}
		r_code = "int " + p_symbol + "(Val *args, Val *ret, void **members, Err *e) {\n\t(void)args; (void)ret; (void)members; (void)e;\n" + prologue + decl + body + "}\n";
		return true;
	}

	static GDScriptNative::Result translate_function(const GDScript *p_script, const GDScriptFunction *p_function, const String &p_symbol) {
		GDScriptNative::Result result;
		GDScriptNativeTranslator t;
		t.f = p_function;
		t.code = p_function->code.ptr();
		t.code_size = p_function->code.size();
		t.script = p_script;
		bool translated = t.run(result.code, p_symbol);
		if (translated && (p_function->get_argument_count() > 8 || t.member_indices.size() > 32)) {
			// The engine side keeps arguments and members in fixed size tables.
			t.reason = p_function->get_argument_count() > 8 ? "takes more than 8 arguments" : "uses more than 32 members of the object";
			t.fail_line = 0;
			translated = false;
		}
		if (translated) {
			result.ok = true;
			for (int i = 0; i < p_function->get_argument_count(); i++) {
				result.info.arg_types.push_back(p_function->argument_types[i].builtin_type);
			}
			result.info.ret_type = p_function->return_type.builtin_type;
			result.info.arg_writes = t.arg_writes;
			result.info.member_indices = t.member_indices;
			result.info.member_types = t.member_types;
		} else {
			result.reason = t.reason;
			result.line = t.fail_line;
			result.code = String();
		}
		return result;
	}

	struct NativeFunctionRef {
		Vector<StringName> class_path; // Inner classes from the outside in.
		StringName name;
		int line = 0;
	};

	static void collect_native(const GDScriptParser::ClassNode *p_class, Vector<StringName> &p_path, Vector<NativeFunctionRef> &r_out) {
		for (const GDScriptParser::ClassNode::Member &member : p_class->members) {
			if (member.type == GDScriptParser::ClassNode::Member::FUNCTION && member.function && member.function->is_native_requested && member.function->identifier) {
				NativeFunctionRef ref;
				ref.class_path = p_path;
				ref.name = member.function->identifier->name;
				ref.line = member.function->start_line;
				r_out.push_back(ref);
			} else if (member.type == GDScriptParser::ClassNode::Member::CLASS && member.m_class && member.m_class->identifier) {
				p_path.push_back(member.m_class->identifier->name);
				collect_native(member.m_class, p_path, r_out);
				p_path.remove_at(p_path.size() - 1);
			}
		}
	}

	static void check_script(const GDScriptParser *p_parser, const String &p_path, Vector<GDScriptNative::Issue> &r_issues, Vector<GDScriptNative::LibraryFunction> *r_functions = nullptr, uint32_t p_hash = 0, int p_symbol_start = 0) {
		Vector<NativeFunctionRef> marked;
		Vector<StringName> class_path;
		collect_native(p_parser->get_tree(), class_path, marked);
		if (marked.is_empty()) {
			return;
		}

		// Builds the functions in a script that is not registered anywhere, the way the VM would run them.
		Ref<GDScript> script;
		script.instantiate();
		script->set_path_cache(p_path);
		GDScriptCompiler compiler;
		compiler.set_dry_run(true);
		if (compiler.compile(p_parser, script.ptr(), false) != OK) {
			return; // The real compile reports the error.
		}

		for (const NativeFunctionRef &ref : marked) {
			const GDScript *owner = script.ptr();
			for (const StringName &inner : ref.class_path) {
				HashMap<StringName, Ref<GDScript>>::ConstIterator it = owner->subclasses.find(inner);
				owner = it && it->value.is_valid() ? it->value.ptr() : nullptr;
				if (!owner) {
					break;
				}
			}
			if (!owner) {
				continue;
			}
			HashMap<StringName, GDScriptFunction *>::ConstIterator fn = owner->member_functions.find(ref.name);
			if (!fn) {
				continue;
			}
			String class_path_text;
			for (const StringName &inner : ref.class_path) {
				class_path_text += (class_path_text.is_empty() ? "" : "/") + String(inner);
			}
			const String symbol = "gdn_" + itos(p_symbol_start + (r_functions ? r_functions->size() : 0));
			const GDScriptNative::Result result = GDScriptNative::translate(owner, fn->value, symbol);
			if (result.ok && r_functions) {
				GDScriptNative::LibraryFunction lf;
				lf.script = p_path;
				lf.class_path = class_path_text;
				lf.name = String(ref.name);
				lf.hash = p_hash;
				lf.symbol = symbol;
				lf.code = result.code;
				lf.info = result.info;
				r_functions->push_back(lf);
			}
			if (!result.ok) {
				GDScriptNative::Issue issue;
				issue.line = result.line > 0 ? result.line : ref.line;
				issue.function = String(ref.name);
				issue.message = vformat("Function \"%s\" is marked @native but cannot be translated to native code: it %s. It runs in the VM as usual.", String(ref.name), result.reason);
				r_issues.push_back(issue);
			}
		}
	}

	// A reason a developer can act on. The common cases are named, the rest gives the name of the instruction.
	static String unsupported_reason(int p_op) {
		using F = GDScriptFunction;
		const String name = p_op >= 0 && p_op <= F::OPCODE_END ? String(OPCODE_NAMES[p_op]) : String("?");
		switch (p_op) {
			case F::OPCODE_CALL:
			case F::OPCODE_CALL_RETURN:
			case F::OPCODE_CALL_ASYNC:
			case F::OPCODE_CALL_METHOD_BIND:
			case F::OPCODE_CALL_METHOD_BIND_RET:
			case F::OPCODE_CALL_METHOD_BIND_VALIDATED_RETURN:
			case F::OPCODE_CALL_METHOD_BIND_VALIDATED_NO_RETURN:
			case F::OPCODE_CALL_NATIVE_STATIC:
			case F::OPCODE_CALL_NATIVE_STATIC_VALIDATED_RETURN:
			case F::OPCODE_CALL_NATIVE_STATIC_VALIDATED_NO_RETURN:
			case F::OPCODE_CALL_SELF_BASE:
				return "calls a function or an engine method (only math, Vector functions and typed members are translated)";
			case F::OPCODE_CALL_UTILITY:
				return "calls a utility function such as print(), str() or randi() (only math functions are translated)";
			case F::OPCODE_GET_NAMED:
			case F::OPCODE_SET_NAMED:
			case F::OPCODE_GET_MEMBER:
			case F::OPCODE_SET_MEMBER:
			case F::OPCODE_GET_KEYED:
			case F::OPCODE_SET_KEYED:
				return "reads or writes a property or element of a value whose type is not known to the script (use typed variables)";
			case F::OPCODE_CONSTRUCT_ARRAY:
			case F::OPCODE_CONSTRUCT_TYPED_ARRAY:
			case F::OPCODE_CONSTRUCT_DICTIONARY:
			case F::OPCODE_CONSTRUCT_TYPED_DICTIONARY:
				return "creates an Array or a Dictionary";
			case F::OPCODE_CONSTRUCT:
				return "constructs a value of a type that is not translated";
			case F::OPCODE_AWAIT:
			case F::OPCODE_AWAIT_RESUME:
				return "uses await";
			case F::OPCODE_CREATE_LAMBDA:
			case F::OPCODE_CREATE_SELF_LAMBDA:
				return "creates a lambda";
			case F::OPCODE_OPERATOR:
				return "uses an operator on values whose type is not known to the script (use typed variables)";
			case F::OPCODE_ITERATE_BEGIN:
			case F::OPCODE_ITERATE:
			case F::OPCODE_ITERATE_BEGIN_ARRAY:
				return "loops over a value that is not an int, a range or a supported packed array";
			case F::OPCODE_CAST_TO_BUILTIN:
			case F::OPCODE_CAST_TO_NATIVE:
			case F::OPCODE_CAST_TO_SCRIPT:
			case F::OPCODE_TYPE_TEST_BUILTIN:
			case F::OPCODE_TYPE_TEST_ARRAY:
			case F::OPCODE_TYPE_TEST_DICTIONARY:
			case F::OPCODE_TYPE_TEST_NATIVE:
			case F::OPCODE_TYPE_TEST_SCRIPT:
				return "casts or tests the type of a value";
			case F::OPCODE_GET_STATIC_VARIABLE:
			case F::OPCODE_SET_STATIC_VARIABLE:
				return "uses a static variable";
			case F::OPCODE_ASSERT:
				return "uses assert";
			default:
				return "uses an instruction that is not translated yet (" + name + ")";
		}
	}
};

void GDScriptNative::check(const GDScriptParser *p_parser, const String &p_path, Vector<Issue> &r_issues) {
	GDScriptNativeTranslator::check_script(p_parser, p_path, r_issues);
}

void GDScriptNative::translate_script(const GDScriptParser *p_parser, const String &p_path, uint32_t p_hash, int p_symbol_start, Vector<LibraryFunction> &r_functions, Vector<Issue> &r_issues) {
	GDScriptNativeTranslator::check_script(p_parser, p_path, r_issues, &r_functions, p_hash, p_symbol_start);
}

static String _int_array(const String &p_name, const Vector<int> &p_values) {
	String out = "static const int " + p_name + "[] = {";
	for (int i = 0; i < p_values.size(); i++) {
		out += itos(p_values[i]) + ",";
	}
	if (p_values.is_empty()) {
		out += "0";
	}
	return out + "};\n";
}

static String _c_string(const String &p_text) {
	String out = "\"";
	const CharString utf8 = p_text.utf8();
	for (int i = 0; i < utf8.length(); i++) {
		const unsigned char c = utf8[i];
		if (c == '\\' || c == '"') {
			out += String::chr('\\');
			out += String::chr(c);
		} else if (c < 32 || c > 126) {
			out += vformat("\\%03o", (int)c);
		} else {
			out += String::chr(c);
		}
	}
	return out + "\"";
}

String GDScriptNative::make_library_source(const Vector<LibraryFunction> &p_functions) {
	String out = get_prelude();
	out += "typedef struct { const char *script; const char *class_path; const char *name; uint32_t hash; int (*fn)(Val *, Val *, void **, Err *); int argc; const int *arg_types; int ret_type; int member_count; const int *member_indices; const int *member_types; int arg_writes; } Entry;\n";
	out += "typedef struct { int abi; int count; const Entry *entries; } Table;\n";
	for (const LibraryFunction &f : p_functions) {
		out += f.code + "\n";
	}
	for (int i = 0; i < p_functions.size(); i++) {
		const LibraryFunction &f = p_functions[i];
		Vector<int> arg_types;
		for (Variant::Type t : f.info.arg_types) {
			arg_types.push_back(t);
		}
		Vector<int> member_types;
		for (Variant::Type t : f.info.member_types) {
			member_types.push_back(t);
		}
		out += _int_array("at" + itos(i), arg_types);
		out += _int_array("mi" + itos(i), f.info.member_indices);
		out += _int_array("mt" + itos(i), member_types);
	}
	out += "static const Entry entries[] = {\n";
	for (int i = 0; i < p_functions.size(); i++) {
		const LibraryFunction &f = p_functions[i];
		out += vformat("\t{%s, %s, %s, %su, %s, %d, at%d, %d, %d, mi%d, mt%d, %d},\n", _c_string(f.script), _c_string(f.class_path), _c_string(f.name), String::num_int64(f.hash), f.symbol, f.info.arg_types.size(), i, (int)f.info.ret_type, f.info.member_indices.size(), i, i, f.info.arg_writes);
	}
	out += "\t{0}\n};\n";
	out += vformat("static const Table table = {%d, %d, entries};\n", GDScriptNativeRuntime::ABI, p_functions.size());
	out += "#if defined(_WIN32)\n__declspec(dllexport)\n#else\n__attribute__((visibility(\"default\")))\n#endif\nconst Table *gdscript_native_get(void) { return &table; }\n";
	return out;
}

String GDScriptNative::get_prelude() {
	return String(PRELUDE);
}

GDScriptNative::Result GDScriptNative::translate(const GDScript *p_script, const GDScriptFunction *p_function, const String &p_symbol) {
	return GDScriptNativeTranslator::translate_function(p_script, p_function, p_symbol);
}

#endif // TOOLS_ENABLED
