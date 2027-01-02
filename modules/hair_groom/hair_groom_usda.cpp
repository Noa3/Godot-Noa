/**************************************************************************/
/*  hair_groom_usda.cpp                                                   */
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

#include "hair_groom_formats.h"

#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/templates/hash_map.h"

// Reads the curves of a USD file in its text form. This is a reader for what grooms need, not a USD library:
//  - BasisCurves prims with curveVertexCounts, points and widths (time samples: the first one is taken);
//  - the transforms of the prims above them (matrix, translate, scale, rotateXYZ and its permutations, rotateX/Y/Z, orient);
//  - upAxis and metersPerUnit of the layer.
// Not followed: references, payloads, variants, instancing. A curve that is only reachable through them is not found.
// The control points of a curve are the strand's points. That is exact for Catmull-Rom and linear curves (what Blender, Maya and
// Houdini write); for B-spline and Bezier curves the strand is a little rougher than the curve.

namespace {

template <typename T>
static Vector<T> to_vector(const LocalVector<T> &p_from) {
	Vector<T> r;
	r.resize(p_from.size());
	if (p_from.size() > 0) {
		memcpy(r.ptrw(), p_from.ptr(), sizeof(T) * p_from.size());
	}
	return r;
}

class UsdaParser {
	enum TokenType {
		TOKEN_END,
		TOKEN_IDENT,
		TOKEN_STRING,
		TOKEN_NUMBER,
		TOKEN_PUNCT,
		TOKEN_OTHER, // Asset paths and prim paths. Only skipped.
	};

	struct Token {
		TokenType type = TOKEN_END;
		int64_t start = 0; // For identifiers and strings: the text, without quotes.
		int64_t end = 0;
		char punct = 0;
		double number = 0.0;
		bool newline_before = false;
	};

	struct PrimData {
		String type;
		bool inactive = false;
		LocalVector<String> xform_order;
		HashMap<String, LocalVector<double>> xform_values;
		LocalVector<int> counts;
		LocalVector<float> points;
		LocalVector<float> widths;
	};

	static constexpr int MAX_DEPTH = 128;

	const uint8_t *buf = nullptr;
	int64_t len = 0;
	int64_t pos = 0;
	Token cur;
	int depth = 0;
	bool failed = false;
	String error;

	_FORCE_INLINE_ bool is_digit(uint8_t c) const { return c >= '0' && c <= '9'; }
	_FORCE_INLINE_ bool is_ident_start(uint8_t c) const { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
	_FORCE_INLINE_ bool is_ident_char(uint8_t c) const { return is_ident_start(c) || is_digit(c) || c == ':' || c == '.' || c >= 0x80; }

	String text(const Token &p_token) const {
		return String::utf8((const char *)buf + p_token.start, (int)(p_token.end - p_token.start));
	}

	bool is_punct(char p_char) const { return cur.type == TOKEN_PUNCT && cur.punct == p_char; }
	bool is_open() const { return cur.type == TOKEN_PUNCT && (cur.punct == '[' || cur.punct == '(' || cur.punct == '{'); }
	bool is_close() const { return cur.type == TOKEN_PUNCT && (cur.punct == ']' || cur.punct == ')' || cur.punct == '}'); }
	bool is_word(const char *p_word) const {
		if (cur.type != TOKEN_IDENT) {
			return false;
		}
		const int64_t n = strlen(p_word);
		return cur.end - cur.start == n && memcmp(buf + cur.start, p_word, n) == 0;
	}

	void fail(const String &p_message) {
		if (!failed) {
			failed = true;
			error = p_message;
		}
	}

	bool starts_with_at(int64_t p_pos, const char *p_text) const {
		const int64_t n = strlen(p_text);
		return p_pos + n <= len && memcmp(buf + p_pos, p_text, n) == 0;
	}

	void lex_number() {
		int64_t p = pos;
		bool negative = false;
		if (buf[p] == '-') {
			negative = true;
			p++;
		} else if (buf[p] == '+') {
			p++;
		}
		cur.type = TOKEN_NUMBER;
		if (starts_with_at(p, "inf")) {
			cur.number = negative ? -INFINITY : INFINITY;
			pos = p + 3;
			return;
		}
		if (starts_with_at(p, "nan")) {
			cur.number = NAN;
			pos = p + 3;
			return;
		}
		uint64_t mantissa = 0;
		int digits = 0;
		int exponent = 0;
		while (p < len && is_digit(buf[p])) {
			const int d = buf[p] - '0';
			if (digits < 18) {
				mantissa = mantissa * 10 + d;
				if (mantissa != 0) {
					digits++;
				}
			} else {
				exponent++;
			}
			p++;
		}
		if (p < len && buf[p] == '.') {
			p++;
			while (p < len && is_digit(buf[p])) {
				const int d = buf[p] - '0';
				if (digits < 18) {
					mantissa = mantissa * 10 + d;
					if (mantissa != 0) {
						digits++;
					}
					exponent--;
				}
				p++;
			}
		}
		if (p < len && (buf[p] == 'e' || buf[p] == 'E')) {
			int64_t q = p + 1;
			bool exp_negative = false;
			if (q < len && (buf[q] == '-' || buf[q] == '+')) {
				exp_negative = buf[q] == '-';
				q++;
			}
			if (q < len && is_digit(buf[q])) {
				int e = 0;
				while (q < len && is_digit(buf[q])) {
					e = MIN(e * 10 + (buf[q] - '0'), 10000);
					q++;
				}
				exponent += exp_negative ? -e : e;
				p = q;
			}
		}
		double value = (double)mantissa;
		if (exponent != 0) {
			value *= Math::pow(10.0, (double)exponent);
		}
		cur.number = negative ? -value : value;
		pos = p;
	}

	void advance() {
		cur = Token();
		while (pos < len) {
			const uint8_t c = buf[pos];
			if (c == '\n') {
				cur.newline_before = true;
				pos++;
			} else if (c == ' ' || c == '\t' || c == '\r') {
				pos++;
			} else if (c == '#') {
				while (pos < len && buf[pos] != '\n') {
					pos++;
				}
			} else {
				break;
			}
		}
		if (pos >= len) {
			cur.type = TOKEN_END;
			return;
		}
		const uint8_t c = buf[pos];
		if (c == '"' || c == '\'') {
			cur.type = TOKEN_STRING;
			const bool triple = pos + 2 < len && buf[pos + 1] == c && buf[pos + 2] == c;
			if (triple) {
				pos += 3;
				cur.start = pos;
				while (pos + 2 < len && !(buf[pos] == c && buf[pos + 1] == c && buf[pos + 2] == c)) {
					pos++;
				}
				cur.end = MIN(pos, len);
				pos = MIN(pos + 3, len);
			} else {
				pos++;
				cur.start = pos;
				while (pos < len && buf[pos] != c && buf[pos] != '\n') {
					if (buf[pos] == '\\' && pos + 1 < len) {
						pos++;
					}
					pos++;
				}
				cur.end = pos;
				if (pos < len && buf[pos] == c) {
					pos++;
				}
			}
		} else if (c == '@') {
			cur.type = TOKEN_OTHER;
			const bool triple = starts_with_at(pos, "@@@");
			pos += triple ? 3 : 1;
			while (pos < len && !(triple ? starts_with_at(pos, "@@@") : buf[pos] == '@')) {
				pos++;
			}
			pos = MIN(pos + (triple ? 3 : 1), len);
		} else if (c == '<') {
			cur.type = TOKEN_OTHER;
			while (pos < len && buf[pos] != '>') {
				pos++;
			}
			pos = MIN(pos + 1, len);
		} else if (is_digit(c) || ((c == '-' || c == '+' || c == '.') && pos + 1 < len && is_digit(buf[pos + 1])) || ((c == '-' || c == '+') && pos + 2 < len && buf[pos + 1] == '.' && is_digit(buf[pos + 2])) || ((c == '-' || c == '+') && (starts_with_at(pos + 1, "inf") || starts_with_at(pos + 1, "nan")))) {
			lex_number();
		} else if (is_ident_start(c)) {
			cur.type = TOKEN_IDENT;
			cur.start = pos;
			while (pos < len && is_ident_char(buf[pos])) {
				pos++;
			}
			cur.end = pos;
		} else {
			cur.type = TOKEN_PUNCT;
			cur.punct = (char)c;
			pos++;
		}
	}

	// Skips one value: a number, a string, a word, or a whole bracketed block.
	void skip_value() {
		if (is_open()) {
			int level = 0;
			do {
				if (is_open()) {
					level++;
				} else if (is_close()) {
					level--;
				}
				advance();
			} while (level > 0 && cur.type != TOKEN_END);
		} else if (cur.type != TOKEN_END) {
			advance();
		}
	}

	// Reads all numbers of a value, however deeply nested: 5, [1, 2, 3], [(1, 2, 3), (4, 5, 6)].
	template <typename T>
	void read_numbers(LocalVector<T> &r_out) {
		if (cur.type == TOKEN_NUMBER) {
			r_out.push_back((T)cur.number);
			advance();
			return;
		}
		if (!is_open()) {
			skip_value();
			return;
		}
		int level = 0;
		do {
			if (is_open()) {
				level++;
			} else if (is_close()) {
				level--;
			} else if (cur.type == TOKEN_NUMBER) {
				r_out.push_back((T)cur.number);
			}
			advance();
		} while (level > 0 && cur.type != TOKEN_END);
	}

	// An attribute with time samples is a block { 0: value, 24: value }. A groom is read at its first sample.
	template <typename T>
	void read_attribute_numbers(bool p_time_samples, LocalVector<T> &r_out) {
		if (!p_time_samples) {
			read_numbers(r_out);
			return;
		}
		if (!is_punct('{')) {
			skip_value();
			return;
		}
		advance();
		if (cur.type == TOKEN_NUMBER) {
			advance();
			if (is_punct(':')) {
				advance();
			}
			read_numbers(r_out);
		}
		int level = 1;
		while (level > 0 && cur.type != TOKEN_END) {
			if (is_open()) {
				level++;
			} else if (is_close()) {
				level--;
			}
			advance();
		}
	}

	void read_strings(LocalVector<String> &r_out) {
		if (cur.type == TOKEN_STRING) {
			r_out.push_back(text(cur));
			advance();
			return;
		}
		if (!is_open()) {
			skip_value();
			return;
		}
		int level = 0;
		do {
			if (is_open()) {
				level++;
			} else if (is_close()) {
				level--;
			} else if (cur.type == TOKEN_STRING) {
				r_out.push_back(text(cur));
			}
			advance();
		} while (level > 0 && cur.type != TOKEN_END);
	}

	// ( key = value  key = value ... ) The simple values are kept, anything bigger is skipped.
	void parse_metadata(Dictionary &r_meta) {
		advance(); // '('
		while (cur.type != TOKEN_END && !is_punct(')')) {
			if (cur.type == TOKEN_STRING) {
				advance(); // A documentation string.
				continue;
			}
			String key;
			while (cur.type == TOKEN_IDENT) {
				key = text(cur); // The last word is the key: "prepend apiSchemas".
				advance();
			}
			if (is_punct('=')) {
				advance();
				if (cur.type == TOKEN_STRING || cur.type == TOKEN_IDENT) {
					r_meta[key] = text(cur);
					advance();
				} else if (cur.type == TOKEN_NUMBER) {
					r_meta[key] = cur.number;
					advance();
				} else {
					skip_value();
				}
			} else if (key.is_empty()) {
				advance();
			}
		}
		if (is_punct(')')) {
			advance();
		}
	}

	void parse_value(PrimData &p_prim, const String &p_name) {
		const bool time_samples = p_name.ends_with(".timeSamples");
		const String name = time_samples ? p_name.trim_suffix(".timeSamples") : p_name;
		if (p_prim.type == "BasisCurves" && name == "curveVertexCounts") {
			read_attribute_numbers(time_samples, p_prim.counts);
		} else if (p_prim.type == "BasisCurves" && name == "points") {
			read_attribute_numbers(time_samples, p_prim.points);
		} else if (p_prim.type == "BasisCurves" && name == "widths") {
			read_attribute_numbers(time_samples, p_prim.widths);
		} else if (name == "xformOpOrder") {
			read_strings(p_prim.xform_order);
		} else if (name.begins_with("xformOp:") && !time_samples) {
			read_numbers(p_prim.xform_values[name]);
		} else if (name.begins_with("xformOp:") && time_samples) {
			read_attribute_numbers(true, p_prim.xform_values[name]);
		} else {
			skip_value();
		}
	}

	// One line of a prim's body: [custom] [uniform] type[] name [= value] [( metadata )]
	void parse_statement(PrimData &p_prim) {
		LocalVector<String> words;
		while (cur.type != TOKEN_END && !is_punct('=') && !is_punct('}') && !is_punct('{') && !is_punct('(')) {
			if (!words.is_empty() && cur.newline_before && cur.type == TOKEN_IDENT) {
				break;
			}
			if (cur.type == TOKEN_IDENT) {
				words.push_back(text(cur));
			}
			advance();
		}
		const String name = words.is_empty() ? String() : words[words.size() - 1];
		if (is_punct('=')) {
			advance();
			parse_value(p_prim, name);
		} else if (words.is_empty() && !is_punct('}') && !is_punct('{') && !is_punct('(')) {
			advance();
			return;
		}
		if (is_punct('(')) {
			Dictionary ignored;
			parse_metadata(ignored);
		} else if (is_punct('{')) {
			skip_value();
		}
	}

	Transform3D op_transform(const String &p_op, const LocalVector<double> &p_values) {
		const String kind = p_op.get_slicec(':', 1);
		const int n = p_values.size();
		Transform3D t;
		if (kind == "transform" && n >= 16) {
			// USD stores the matrix for row vectors: the translation is in the last row.
			Basis basis;
			for (int r = 0; r < 3; r++) {
				for (int c = 0; c < 3; c++) {
					basis.rows[r][c] = p_values[c * 4 + r];
				}
			}
			t = Transform3D(basis, Vector3(p_values[12], p_values[13], p_values[14]));
		} else if (kind == "translate" && n >= 3) {
			t.origin = Vector3(p_values[0], p_values[1], p_values[2]);
		} else if (kind == "scale" && n >= 3) {
			t.basis.scale(Vector3(p_values[0], p_values[1], p_values[2]));
		} else if (kind == "orient" && n >= 4) {
			// The real part comes first.
			Quaternion q(p_values[1], p_values[2], p_values[3], p_values[0]);
			t.basis = Basis(q.normalized());
		} else if (kind.length() == 9 && kind.begins_with("rotate") && n >= 3) {
			// rotateXYZ: about x first, then y, then z, with the angles of the three axes in x, y, z order.
			for (int i = 0; i < 3; i++) {
				const char32_t axis_char = kind[6 + i];
				const int axis = axis_char == 'X' ? 0 : (axis_char == 'Y' ? 1 : 2);
				Vector3 a;
				a[axis] = 1.0;
				t.basis = Basis(a, Math::deg_to_rad(p_values[axis])) * t.basis;
			}
		} else if ((kind == "rotateX" || kind == "rotateY" || kind == "rotateZ") && n >= 1) {
			Vector3 a;
			a[kind[6] == 'X' ? 0 : (kind[6] == 'Y' ? 1 : 2)] = 1.0;
			t.basis = Basis(a, Math::deg_to_rad(p_values[0]));
		} else {
			WARN_PRINT(vformat("USD: transform operation '%s' is not supported and was ignored.", p_op));
		}
		return t;
	}

	Transform3D local_transform(const PrimData &p_prim) {
		Transform3D result;
		for (const String &entry : p_prim.xform_order) {
			const bool invert = entry.begins_with("!invert!");
			const String name = invert ? entry.trim_prefix("!invert!") : entry;
			const LocalVector<double> *values = p_prim.xform_values.getptr(name);
			if (!values) {
				continue;
			}
			Transform3D t = op_transform(name, *values);
			if (invert) {
				t = t.affine_inverse();
			}
			result = result * t;
		}
		return result;
	}

	void parse_prim(LocalVector<HairGroomFormats::CurveSet> &r_curves) {
		if (++depth > MAX_DEPTH) {
			fail("The prims are nested too deeply.");
			return;
		}
		const bool is_class = is_word("class");
		advance(); // def, over or class.
		PrimData prim;
		if (cur.type == TOKEN_IDENT) {
			prim.type = text(cur);
			advance();
		}
		if (cur.type != TOKEN_STRING) {
			fail("A prim has no name.");
			return;
		}
		advance();
		if (is_punct('(')) {
			Dictionary meta;
			parse_metadata(meta);
			prim.inactive = meta.has("active") && String(meta["active"]) == "false";
		}
		if (!is_punct('{')) {
			fail("A prim has no body.");
			return;
		}
		advance();
		const uint32_t first_curve = r_curves.size();
		while (!failed && cur.type != TOKEN_END && !is_punct('}')) {
			if (is_word("def") || is_word("over") || is_word("class")) {
				parse_prim(r_curves);
			} else {
				parse_statement(prim);
			}
		}
		if (failed) {
			return;
		}
		if (!is_punct('}')) {
			fail("A prim is not closed.");
			return;
		}
		advance();
		depth--;
		if (prim.inactive || is_class) {
			r_curves.resize(first_curve);
			return;
		}
		if (prim.type == "BasisCurves" && !prim.points.is_empty()) {
			const int point_count = prim.points.size() / 3;
			int64_t total = 0;
			for (const int c : prim.counts) {
				total += MAX(c, 0);
			}
			if (total != point_count) {
				WARN_PRINT(vformat("USD: a curves prim has %d points but its curve counts add up to %d. It was skipped.", point_count, total));
			} else {
				HairGroomFormats::CurveSet set;
				set.counts = to_vector(prim.counts);
				set.points.resize(point_count);
				Vector3 *dst = set.points.ptrw();
				for (int i = 0; i < point_count; i++) {
					dst[i] = Vector3(prim.points[i * 3], prim.points[i * 3 + 1], prim.points[i * 3 + 2]);
				}
				set.widths = HairGroomFormats::expand_widths(to_vector(prim.widths), set.counts, point_count);
				r_curves.push_back(set);
			}
		}
		const Transform3D local = local_transform(prim);
		for (uint32_t i = first_curve; i < r_curves.size(); i++) {
			r_curves[i].transform = local * r_curves[i].transform;
		}
	}

public:
	UsdaParser(const uint8_t *p_buffer, int64_t p_length) :
			buf(p_buffer), len(p_length) {}

	String get_error() const { return error; }

	Error parse(HairGroomFormats::Scene &r_scene) {
		// The file must start with "#usda".
		if (len >= 8 && memcmp(buf, "PXR-USDC", 8) == 0) {
			error = "This is a binary USD file (.usdc). Convert it to text first, for example with: usdcat in.usdc -o out.usda";
			return ERR_FILE_UNRECOGNIZED;
		}
		if (len >= 4 && buf[0] == 'P' && buf[1] == 'K') {
			error = "A .usdz package is not supported. Unpack it and convert the layer with: usdcat in.usdc -o out.usda";
			return ERR_FILE_UNRECOGNIZED;
		}
		pos = (len >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) ? 3 : 0;
		if (!starts_with_at(pos, "#usda")) {
			error = "This is not a USD text file (it does not start with '#usda').";
			return ERR_FILE_UNRECOGNIZED;
		}
		advance();
		if (is_punct('(')) {
			Dictionary meta;
			parse_metadata(meta);
			if (meta.has("upAxis")) {
				const String axis = meta["upAxis"];
				r_scene.up_axis = axis == "Z" ? 'Z' : 'Y';
			}
			if (meta.has("metersPerUnit")) {
				r_scene.meters_per_unit = meta["metersPerUnit"];
			}
		}
		while (!failed && cur.type != TOKEN_END) {
			if (is_word("def") || is_word("over") || is_word("class")) {
				parse_prim(r_scene.curves);
			} else {
				advance();
			}
		}
		if (failed) {
			return ERR_PARSE_ERROR;
		}
		return OK;
	}
};

} // namespace

Error HairGroomFormats::load_usda(const String &p_path, Scene &r_scene) {
	Error err;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path, &err);
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Cannot read '%s'.", p_path));
	UsdaParser parser(bytes.ptr(), bytes.size());
	err = parser.parse(r_scene);
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Cannot read the USD file '%s': %s", p_path, parser.get_error()));
	return OK;
}
