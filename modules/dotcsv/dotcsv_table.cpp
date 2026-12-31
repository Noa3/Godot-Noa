/**************************************************************************/
/*  dotcsv_table.cpp                                                      */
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

#include "dotcsv.h"
#include "dotcsv_value.h"

#include "core/object/class_db.h"
#include "core/templates/sort_array.h"
#include "core/variant/variant_parser.h"

namespace {

// ---- values in rows ----

// Is there a value under this column name? Keys that are not strings (numbered columns) match by their text.
bool _find_key(const Dictionary &p_row, const String &p_column, Variant &r_key) {
	if (p_row.has(p_column)) {
		r_key = p_column;
		return true;
	}
	for (const Variant &key : p_row.keys()) {
		if (key.get_type() != Variant::STRING && key.get_type() != Variant::STRING_NAME && String(key) == p_column) {
			r_key = key;
			return true;
		}
	}
	return false;
}

bool _has_column(const Dictionary &p_row, const String &p_column) {
	Variant key;
	return _find_key(p_row, p_column, key);
}

Variant _cell(const Variant &p_row, const String &p_column) {
	if (p_row.get_type() != Variant::DICTIONARY) {
		return Variant();
	}
	const Dictionary row = p_row;
	Variant key;
	return _find_key(row, p_column, key) ? row[key] : Variant();
}

// Order of values: null (and a missing value) first, then numbers, then strings, then everything else by its text.
int _rank(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::NIL:
			return 0;
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
			return 1;
		case Variant::STRING:
		case Variant::STRING_NAME:
			return 2;
		default:
			return 3;
	}
}

int _compare(const Variant &p_a, const Variant &p_b) {
	const int ra = _rank(p_a);
	const int rb = _rank(p_b);
	if (ra != rb) {
		return ra < rb ? -1 : 1;
	}
	switch (ra) {
		case 0:
			return 0;
		case 1: {
			const double a = p_a.get_type() == Variant::BOOL ? (bool(p_a) ? 1.0 : 0.0) : double(p_a);
			const double b = p_b.get_type() == Variant::BOOL ? (bool(p_b) ? 1.0 : 0.0) : double(p_b);
			if (Math::is_nan(a) || Math::is_nan(b)) {
				return Math::is_nan(a) == Math::is_nan(b) ? 0 : (Math::is_nan(a) ? 1 : -1);
			}
			return a < b ? -1 : (a > b ? 1 : 0);
		}
		case 2: {
			const String a = p_a;
			const String b = p_b;
			return a < b ? -1 : (a == b ? 0 : 1);
		}
		default: {
			const String a = DotCSVValue::key_text(p_a);
			const String b = DotCSVValue::key_text(p_b);
			return a < b ? -1 : (a == b ? 0 : 1);
		}
	}
}

struct RowOrder {
	const Vector<Vector<Variant>> *keys;
	bool ascending;
	bool operator()(int p_a, int p_b) const {
		const Vector<Variant> &a = (*keys)[p_a];
		const Vector<Variant> &b = (*keys)[p_b];
		for (int i = 0; i < a.size(); i++) {
			const int c = _compare(a[i], b[i]);
			if (c != 0) {
				return ascending ? c < 0 : c > 0;
			}
		}
		return p_a < p_b; // equal rows keep their order
	}
};

Array _sorted(const Array &p_rows, const Vector<String> &p_columns, bool p_ascending) {
	if (p_columns.is_empty()) {
		return p_rows.duplicate(false);
	}
	Vector<Vector<Variant>> keys;
	keys.resize(p_rows.size());
	Vector<int> order;
	order.resize(p_rows.size());
	for (int i = 0; i < p_rows.size(); i++) {
		Vector<Variant> row_keys;
		for (const String &column : p_columns) {
			row_keys.push_back(_cell(p_rows[i], column));
		}
		keys.write[i] = row_keys;
		order.write[i] = i;
	}
	SortArray<int, RowOrder> sorter;
	sorter.compare = RowOrder{ &keys, p_ascending };
	sorter.sort(order.ptrw(), order.size());
	Array out;
	for (int i : order) {
		out.push_back(p_rows[i]);
	}
	return out;
}

Ref<CSVTable> _table(const Array &p_rows) {
	return CSVTable::from_rows(p_rows);
}

Dictionary _row_dictionary(const Variant &p_row) {
	switch (p_row.get_type()) {
		case Variant::DICTIONARY:
			return p_row;
		case Variant::ARRAY: {
			Dictionary d;
			const Array a = p_row;
			for (int i = 0; i < a.size(); i++) {
				d[i] = a[i];
			}
			return d;
		}
		case Variant::PACKED_STRING_ARRAY: {
			Dictionary d;
			const PackedStringArray a = p_row;
			for (int i = 0; i < a.size(); i++) {
				d[i] = a[i];
			}
			return d;
		}
		default:
			return Dictionary();
	}
}

} // namespace

// ---- CSVIndex ----

void CSVIndex::build(const Array &p_rows, const StringName &p_column, bool p_unique) {
	column = p_column;
	unique = p_unique;
	index.clear();
	duplicate_key_names.clear();
	HashSet<String> reported;
	for (const Variant &row : p_rows) {
		const Variant value = _cell(row, p_column);
		const String key = DotCSVValue::key_text(value);
		Array &list = index[key];
		list.push_back(row);
		if (unique && list.size() == 2 && !reported.has(key)) {
			reported.insert(key);
			duplicate_key_names.push_back(DotCSVValue::stringify(value));
		}
	}
}

Variant CSVIndex::get_row(const Variant &p_value) const {
	const Array *list = index.getptr(DotCSVValue::key_text(p_value));
	return list && !list->is_empty() ? (*list)[0] : Variant();
}

Array CSVIndex::get_all(const Variant &p_value) const {
	const Array *list = index.getptr(DotCSVValue::key_text(p_value));
	return list ? list->duplicate(false) : Array();
}

bool CSVIndex::has(const Variant &p_value) const {
	return index.has(DotCSVValue::key_text(p_value));
}

bool CSVIndex::is_unique() const {
	return unique;
}

PackedStringArray CSVIndex::duplicate_keys() const {
	return duplicate_key_names;
}

StringName CSVIndex::get_column() const {
	return column;
}

void CSVIndex::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_row", "value"), &CSVIndex::get_row);
	ClassDB::bind_method(D_METHOD("get_all", "value"), &CSVIndex::get_all);
	ClassDB::bind_method(D_METHOD("has", "value"), &CSVIndex::has);
	ClassDB::bind_method(D_METHOD("is_unique"), &CSVIndex::is_unique);
	ClassDB::bind_method(D_METHOD("duplicate_keys"), &CSVIndex::duplicate_keys);
	ClassDB::bind_method(D_METHOD("get_column"), &CSVIndex::get_column);
}

// ---- CSVTable ----

Ref<CSVTable> CSVTable::_from_array(const Array &p_rows) {
	Ref<CSVTable> table;
	table.instantiate();
	Array converted;
	for (const Variant &row : p_rows) {
		converted.push_back(_row_dictionary(row));
	}
	table->rows = converted;
	return table;
}

Ref<CSVTable> CSVTable::from_rows(const Array &p_rows) {
	return _from_array(p_rows);
}

Ref<CSVTable> CSVTable::from_csv(const Ref<CSV> &p_csv) {
	ERR_FAIL_COND_V(p_csv.is_null(), Ref<CSVTable>());
	return _from_array(Array(p_csv->get_rows()));
}

Ref<CSVTable> CSVTable::from_file(const String &p_path, const String &p_delimiter, const Dictionary &p_options) {
	return _from_array(CSVImporter::import_with_headers(p_path, p_delimiter, true, p_options));
}

Ref<CSVTable> CSVTable::from_file_with_dialect(const String &p_path, const Ref<CSVDialect> &p_dialect) {
	ERR_FAIL_COND_V_MSG(p_dialect.is_null(), Ref<CSVTable>(), "from_file_with_dialect requires a valid CSVDialect.");
	return _from_array(CSVImporter::import_with_dialect(p_path, p_dialect));
}

void CSVTable::set_rows(const Array &p_rows) {
	rows = _from_array(p_rows)->rows;
}

Array CSVTable::get_rows() const {
	return rows.duplicate(true);
}

int CSVTable::row_count() const {
	return rows.size();
}

PackedStringArray CSVTable::column_names() const {
	PackedStringArray names;
	HashSet<String> seen;
	for (const Variant &row : rows) {
		const Dictionary d = row;
		for (const Variant &key : d.keys()) {
			const String name = key;
			if (!seen.has(name)) {
				seen.insert(name);
				names.push_back(name);
			}
		}
	}
	return names;
}

Ref<CSVTable> CSVTable::where_equals(const StringName &p_column, const Variant &p_value) const {
	const String wanted = DotCSVValue::key_text(p_value);
	Array out;
	for (const Variant &row : rows) {
		const Dictionary d = row;
		Variant key;
		if (_find_key(d, p_column, key) && DotCSVValue::key_text(d[key]) == wanted) {
			out.push_back(row);
		}
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::where_in(const StringName &p_column, const Array &p_values) const {
	HashSet<String> wanted;
	for (const Variant &v : p_values) {
		wanted.insert(DotCSVValue::key_text(v));
	}
	Array out;
	for (const Variant &row : rows) {
		const Dictionary d = row;
		Variant key;
		if (_find_key(d, p_column, key) && wanted.has(DotCSVValue::key_text(d[key]))) {
			out.push_back(row);
		}
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::filter_rows(const Callable &p_predicate) const {
	ERR_FAIL_COND_V_MSG(!p_predicate.is_valid(), Ref<CSVTable>(), "filter_rows requires a valid Callable.");
	Array out;
	for (int i = 0; i < rows.size(); i++) {
		Variant args[2] = { rows[i], i };
		const Variant *argp[2] = { &args[0], &args[1] };
		Variant result;
		Callable::CallError ce;
		p_predicate.callp(argp, 2, result, ce);
		if (ce.error == Callable::CallError::CALL_OK && result.booleanize()) {
			out.push_back(rows[i]);
		}
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::map_rows(const Callable &p_transform) const {
	ERR_FAIL_COND_V_MSG(!p_transform.is_valid(), Ref<CSVTable>(), "map_rows requires a valid Callable.");
	Array out;
	for (int i = 0; i < rows.size(); i++) {
		Variant args[2] = { rows[i], i };
		const Variant *argp[2] = { &args[0], &args[1] };
		Variant result;
		Callable::CallError ce;
		p_transform.callp(argp, 2, result, ce);
		out.push_back(ce.error == Callable::CallError::CALL_OK && result.get_type() == Variant::DICTIONARY ? result : Variant(Dictionary()));
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::sort_by(const StringName &p_column, bool p_ascending) const {
	Vector<String> columns;
	columns.push_back(p_column);
	return _table(_sorted(rows, columns, p_ascending));
}

Ref<CSVTable> CSVTable::sort_by_columns(const PackedStringArray &p_columns, bool p_ascending) const {
	Vector<String> columns;
	for (const String &c : p_columns) {
		columns.push_back(c);
	}
	return _table(_sorted(rows, columns, p_ascending));
}

Ref<CSVTable> CSVTable::limit(int p_count, int p_offset) const {
	ERR_FAIL_COND_V_MSG(p_count < 0, Ref<CSVTable>(), "limit count must be zero or more.");
	ERR_FAIL_COND_V_MSG(p_offset < 0, Ref<CSVTable>(), "limit offset must be zero or more.");
	Array out;
	for (int i = p_offset; i < rows.size() && out.size() < p_count; i++) {
		out.push_back(rows[i]);
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::distinct(const PackedStringArray &p_columns) const {
	HashSet<String> seen;
	Array out;
	for (const Variant &row : rows) {
		String key;
		if (p_columns.is_empty()) {
			// The whole row; the order of its columns does not matter.
			const Dictionary d = row;
			Vector<String> parts;
			for (const Variant &k : d.keys()) {
				parts.push_back(DotCSVValue::key_text(k) + "=" + DotCSVValue::key_text(d[k]));
			}
			parts.sort();
			key = String("\n").join(parts);
		} else {
			Vector<String> parts;
			for (const String &column : p_columns) {
				parts.push_back(DotCSVValue::key_text(_cell(row, column)));
			}
			key = String("\n").join(parts);
		}
		if (!seen.has(key)) {
			seen.insert(key);
			out.push_back(row);
		}
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::with_column(const StringName &p_column, const Variant &p_value_or_callable) const {
	Array out;
	for (int i = 0; i < rows.size(); i++) {
		Dictionary row = Dictionary(rows[i]).duplicate(false);
		Variant value = p_value_or_callable;
		if (p_value_or_callable.get_type() == Variant::CALLABLE) {
			const Callable callable = p_value_or_callable;
			Variant args[2] = { rows[i], i };
			const Variant *argp[2] = { &args[0], &args[1] };
			Callable::CallError ce;
			Variant result;
			callable.callp(argp, 2, result, ce);
			value = ce.error == Callable::CallError::CALL_OK ? result : Variant();
		}
		row[p_column] = value;
		out.push_back(row);
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::drop_columns(const PackedStringArray &p_columns) const {
	Array out;
	for (const Variant &source : rows) {
		const Dictionary d = source;
		Dictionary row;
		for (const Variant &key : d.keys()) {
			if (!p_columns.has(String(key))) {
				row[key] = d[key];
			}
		}
		out.push_back(row);
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::select_columns(const PackedStringArray &p_columns) const {
	Array out;
	for (const Variant &source : rows) {
		const Dictionary d = source;
		Dictionary row;
		for (const String &column : p_columns) {
			Variant key;
			if (_find_key(d, column, key)) {
				row[key] = d[key];
			}
		}
		out.push_back(row);
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::rename_columns(const Dictionary &p_map) const {
	Dictionary names; // text -> new name
	for (const Variant &k : p_map.keys()) {
		names[String(k)] = String(p_map[k]);
	}
	Array out;
	for (const Variant &source : rows) {
		const Dictionary d = source;
		Dictionary row;
		// Columns that keep their name first, so a renamed column never replaces an existing one.
		for (const Variant &key : d.keys()) {
			if (!names.has(String(key))) {
				row[key] = d[key];
			}
		}
		for (const Variant &key : d.keys()) {
			const String old_name = key;
			if (names.has(old_name)) {
				const String new_name = names[old_name];
				if (!_has_column(row, new_name)) {
					row[new_name] = d[key];
				}
			}
		}
		out.push_back(row);
	}
	return _table(out);
}

Ref<CSVTable> CSVTable::apply_model(const Ref<CSVRowModel> &p_model) const {
	ERR_FAIL_COND_V_MSG(p_model.is_null(), Ref<CSVTable>(), "apply_model requires a valid CSVRowModel.");
	return _table(p_model->cast_rows(rows));
}

Array CSVTable::validate_model(const Ref<CSVRowModel> &p_model) const {
	ERR_FAIL_COND_V_MSG(p_model.is_null(), Array(), "validate_model requires a valid CSVRowModel.");
	return p_model->validate_rows(rows);
}

Ref<CSVIndex> CSVTable::build_index(const StringName &p_column, bool p_unique) const {
	Ref<CSVIndex> index;
	index.instantiate();
	index->build(rows, p_column, p_unique);
	return index;
}

Dictionary CSVTable::group_by(const StringName &p_column) const {
	Dictionary groups;
	for (const Variant &row : rows) {
		const String key = DotCSVValue::stringify(_cell(row, p_column));
		if (!groups.has(key)) {
			groups[key] = Array();
		}
		Array list = groups[key];
		list.push_back(row);
	}
	return groups;
}

namespace {

Array _join(const Array &p_left, const Ref<CSVTable> &p_other, const String &p_left_column, const String &p_right_column, bool p_keep_unmatched) {
	const Array right_rows = p_other->get_rows();
	HashMap<String, Vector<int>> by_key;
	for (int i = 0; i < right_rows.size(); i++) {
		const Dictionary r = right_rows[i];
		Variant key;
		if (_find_key(r, p_right_column, key)) {
			by_key[DotCSVValue::key_text(r[key])].push_back(i);
		}
	}
	Array out;
	for (const Variant &left : p_left) {
		const Dictionary l = left;
		Variant left_key;
		const Vector<int> *matches = nullptr;
		if (_find_key(l, p_left_column, left_key)) {
			matches = by_key.getptr(DotCSVValue::key_text(l[left_key]));
		}
		if (matches == nullptr || matches->is_empty()) {
			if (p_keep_unmatched) {
				out.push_back(left);
			}
			continue;
		}
		for (const int i : *matches) {
			const Dictionary r = right_rows[i];
			Dictionary merged = l.duplicate(false);
			for (const Variant &key : r.keys()) {
				const String name = key;
				if (name == p_right_column && name == p_left_column) {
					continue; // the same column on both sides
				}
				if (_has_column(merged, name)) {
					merged["right." + name] = r[key];
				} else {
					merged[key] = r[key];
				}
			}
			out.push_back(merged);
		}
	}
	return out;
}

} // namespace

Ref<CSVTable> CSVTable::inner_join(const Ref<CSVTable> &p_other, const StringName &p_left_column, const StringName &p_right_column) const {
	ERR_FAIL_COND_V_MSG(p_other.is_null(), Ref<CSVTable>(), "inner_join requires a valid CSVTable.");
	return _table(_join(rows, p_other, p_left_column, p_right_column, false));
}

Ref<CSVTable> CSVTable::left_join(const Ref<CSVTable> &p_other, const StringName &p_left_column, const StringName &p_right_column) const {
	ERR_FAIL_COND_V_MSG(p_other.is_null(), Ref<CSVTable>(), "left_join requires a valid CSVTable.");
	return _table(_join(rows, p_other, p_left_column, p_right_column, true));
}

void CSVTable::_bind_methods() {
	ClassDB::bind_static_method("CSVTable", D_METHOD("from_rows", "rows"), &CSVTable::from_rows);
	ClassDB::bind_static_method("CSVTable", D_METHOD("from_csv", "csv"), &CSVTable::from_csv);
	ClassDB::bind_static_method("CSVTable", D_METHOD("from_file", "path", "delimiter", "options"), &CSVTable::from_file, DEFVAL(","), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVTable", D_METHOD("from_file_with_dialect", "path", "dialect"), &CSVTable::from_file_with_dialect);
	ClassDB::bind_method(D_METHOD("set_rows", "rows"), &CSVTable::set_rows);
	ClassDB::bind_method(D_METHOD("get_rows"), &CSVTable::get_rows);
	ClassDB::bind_method(D_METHOD("row_count"), &CSVTable::row_count);
	ClassDB::bind_method(D_METHOD("column_names"), &CSVTable::column_names);
	ClassDB::bind_method(D_METHOD("where_equals", "column", "value"), &CSVTable::where_equals);
	ClassDB::bind_method(D_METHOD("where_in", "column", "values"), &CSVTable::where_in);
	ClassDB::bind_method(D_METHOD("filter_rows", "predicate"), &CSVTable::filter_rows);
	ClassDB::bind_method(D_METHOD("map_rows", "transform"), &CSVTable::map_rows);
	ClassDB::bind_method(D_METHOD("sort_by", "column", "ascending"), &CSVTable::sort_by, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("sort_by_columns", "columns", "ascending"), &CSVTable::sort_by_columns, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("limit", "count", "offset"), &CSVTable::limit, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("distinct", "columns"), &CSVTable::distinct, DEFVAL(PackedStringArray()));
	ClassDB::bind_method(D_METHOD("with_column", "column", "value_or_callable"), &CSVTable::with_column);
	ClassDB::bind_method(D_METHOD("drop_columns", "columns"), &CSVTable::drop_columns);
	ClassDB::bind_method(D_METHOD("select_columns", "columns"), &CSVTable::select_columns);
	ClassDB::bind_method(D_METHOD("rename_columns", "map"), &CSVTable::rename_columns);
	ClassDB::bind_method(D_METHOD("apply_model", "model"), &CSVTable::apply_model);
	ClassDB::bind_method(D_METHOD("validate_model", "model"), &CSVTable::validate_model);
	ClassDB::bind_method(D_METHOD("build_index", "column", "unique"), &CSVTable::build_index, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("group_by", "column"), &CSVTable::group_by);
	ClassDB::bind_method(D_METHOD("inner_join", "other", "left_column", "right_column"), &CSVTable::inner_join);
	ClassDB::bind_method(D_METHOD("left_join", "other", "left_column", "right_column"), &CSVTable::left_join);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rows", PROPERTY_HINT_ARRAY_TYPE, "Dictionary", PROPERTY_USAGE_NONE), "set_rows", "get_rows");
}

// ---- CSVRowModel ----

namespace {

enum FieldType {
	TYPE_VARIANT,
	TYPE_INT,
	TYPE_FLOAT,
	TYPE_BOOL,
	TYPE_STRING,
	TYPE_COLOR,
};

FieldType _field_type(const Variant &p_definition) {
	if (p_definition.get_type() != Variant::DICTIONARY) {
		return TYPE_VARIANT;
	}
	const Dictionary d = p_definition;
	if (!d.has("type")) {
		return TYPE_VARIANT;
	}
	const String name = String(d["type"]).to_lower();
	if (name == "int") {
		return TYPE_INT;
	}
	if (name == "float") {
		return TYPE_FLOAT;
	}
	if (name == "bool") {
		return TYPE_BOOL;
	}
	if (name == "string") {
		return TYPE_STRING;
	}
	if (name == "color") {
		return TYPE_COLOR;
	}
	return TYPE_VARIANT;
}

const char *_type_name(FieldType p_type) {
	switch (p_type) {
		case TYPE_INT:
			return "int";
		case TYPE_FLOAT:
			return "float";
		case TYPE_BOOL:
			return "bool";
		case TYPE_STRING:
			return "string";
		case TYPE_COLOR:
			return "color";
		default:
			return "variant";
	}
}

bool _hex_color(const String &p_text, Color &r_color) {
	String t = p_text.strip_edges();
	if (t.begins_with("#")) {
		t = t.substr(1);
	}
	if (t.length() != 3 && t.length() != 4 && t.length() != 6 && t.length() != 8) {
		return false;
	}
	for (int i = 0; i < t.length(); i++) {
		const char32_t c = t[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	r_color = Color::html(t);
	return true;
}

// A value as the field's type. A value that does not fit stays as it was.
Variant _cast_value(const Variant &p_raw, FieldType p_type) {
	if (p_raw.get_type() == Variant::NIL || p_type == TYPE_VARIANT) {
		return p_raw;
	}
	// Text first becomes the value it means, so "12" is a number.
	Variant value = p_raw;
	if (value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME) {
		if (p_type == TYPE_STRING) {
			return String(value);
		}
		if (p_type == TYPE_COLOR) {
			Color c;
			return _hex_color(value, c) ? Variant(c) : p_raw;
		}
		if (p_type == TYPE_BOOL) {
			bool b;
			return DotCSVValue::lenient_bool(value, b) ? Variant(b) : p_raw;
		}
		value = DotCSVValue::parse(value, DotCSVValueOptions());
	}
	switch (p_type) {
		case TYPE_INT:
			if (value.get_type() == Variant::INT) {
				return value;
			}
			if (value.get_type() == Variant::FLOAT) {
				const double d = value;
				if (Math::is_finite(d) && d > -9.2e18 && d < 9.2e18) {
					return int64_t(d);
				}
			}
			return p_raw;
		case TYPE_FLOAT:
			if (value.get_type() == Variant::INT || value.get_type() == Variant::FLOAT) {
				return double(value);
			}
			return p_raw;
		case TYPE_BOOL: {
			bool b;
			if ((value.get_type() == Variant::BOOL || value.get_type() == Variant::INT) && DotCSVValue::lenient_bool(value, b)) {
				return b;
			}
			return p_raw;
		}
		case TYPE_STRING:
			return DotCSVValue::stringify(value, true, true);
		case TYPE_COLOR:
			return value.get_type() == Variant::COLOR ? value : p_raw;
		default:
			return p_raw;
	}
}

bool _fits(const Variant &p_value, FieldType p_type) {
	switch (p_type) {
		case TYPE_INT:
			return p_value.get_type() == Variant::INT;
		case TYPE_FLOAT:
			return p_value.get_type() == Variant::FLOAT;
		case TYPE_BOOL:
			return p_value.get_type() == Variant::BOOL;
		case TYPE_STRING:
			return p_value.get_type() == Variant::STRING;
		case TYPE_COLOR:
			return p_value.get_type() == Variant::COLOR;
		default:
			return true;
	}
}

bool _in_enum(const Variant &p_value, const Array &p_values) {
	const bool number = p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT;
	for (const Variant &v : p_values) {
		if (number && (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT)) {
			if (double(v) == double(p_value)) {
				return true;
			}
		} else if (DotCSVValue::key_text(v) == DotCSVValue::key_text(p_value)) {
			return true;
		}
	}
	return false;
}

// The raw value of a field in a row given as dictionary or array; false when the row has none.
bool _raw_value(const Variant &p_row, const Variant &p_field, int p_position, Variant &r_value) {
	if (p_row.get_type() == Variant::DICTIONARY) {
		const Dictionary d = p_row;
		if (d.has(p_field)) {
			r_value = d[p_field];
			return true;
		}
		Variant key;
		if (_find_key(d, String(p_field), key)) {
			r_value = d[key];
			return true;
		}
		return false;
	}
	if (p_row.get_type() == Variant::ARRAY || p_row.get_type() == Variant::PACKED_STRING_ARRAY) {
		Array a;
		if (p_row.get_type() == Variant::ARRAY) {
			a = p_row;
		} else {
			for (const String &item : PackedStringArray(p_row)) {
				a.push_back(item);
			}
		}
		if (p_position < a.size()) {
			r_value = a[p_position];
			return true;
		}
	}
	return false;
}

} // namespace

Ref<CSVRowModel> CSVRowModel::from_schema(const Dictionary &p_schema) {
	Ref<CSVRowModel> model;
	model.instantiate();
	model->set_schema(p_schema);
	return model;
}

Ref<CSVRowModel> CSVRowModel::from_file(const String &p_path) {
	Ref<CSVRowModel> model;
	model.instantiate();
	ERR_FAIL_COND_V(model->load_schema(p_path) != OK, Ref<CSVRowModel>());
	return model;
}

Ref<CSVRowModel> CSVRowModel::infer_from_rows(const Array &p_rows, const Dictionary &p_options) {
	const bool required_by_default = p_options.has("required_by_default") && p_options["required_by_default"].booleanize();

	struct Column {
		Variant key;
		int present = 0; // rows with a value that is not empty
		bool any_int = false, any_float = false, any_bool = false, any_string = false, any_color = false, any_other = false;
	};
	Vector<Column> columns;
	HashMap<String, int> position;
	int row_count = 0;
	const DotCSVValueOptions value_options;
	for (const Variant &source : p_rows) {
		if (source.get_type() != Variant::DICTIONARY && source.get_type() != Variant::ARRAY) {
			continue;
		}
		row_count++;
		const Dictionary row = _row_dictionary(source);
		for (const Variant &key : row.keys()) {
			const String key_name = DotCSVValue::key_text(key);
			if (!position.has(key_name)) {
				position[key_name] = columns.size();
				Column c;
				c.key = key;
				columns.push_back(c);
			}
			Column &column = columns.write[position[key_name]];
			Variant value = row[key];
			if (value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME) {
				value = DotCSVValue::parse(value, value_options);
			}
			switch (value.get_type()) {
				case Variant::NIL:
					continue; // empty: no type information
				case Variant::INT:
					column.any_int = true;
					break;
				case Variant::FLOAT:
					column.any_float = true;
					break;
				case Variant::BOOL:
					column.any_bool = true;
					break;
				case Variant::STRING:
				case Variant::STRING_NAME:
					column.any_string = true;
					break;
				case Variant::COLOR:
					column.any_color = true;
					break;
				default:
					column.any_other = true;
					break;
			}
			column.present++;
		}
	}

	Dictionary schema;
	for (const Column &column : columns) {
		const int kinds = int(column.any_int || column.any_float) + int(column.any_bool) + int(column.any_string) + int(column.any_color) + int(column.any_other);
		const char *type = "variant";
		if (kinds == 1) {
			if (column.any_float) {
				type = "float";
			} else if (column.any_int) {
				type = "int";
			} else if (column.any_bool) {
				type = "bool";
			} else if (column.any_string) {
				type = "string";
			} else if (column.any_color) {
				type = "color";
			}
		}
		Dictionary definition;
		definition["type"] = type;
		definition["required"] = required_by_default || (row_count > 0 && column.present == row_count);
		schema[column.key] = definition;
	}
	return from_schema(schema);
}

Ref<CSVRowModel> CSVRowModel::infer_from_table(const Ref<CSVTable> &p_table, const Dictionary &p_options) {
	ERR_FAIL_COND_V_MSG(p_table.is_null(), Ref<CSVRowModel>(), "infer_from_table requires a valid CSVTable.");
	return infer_from_rows(p_table->get_rows(), p_options);
}

void CSVRowModel::set_schema(const Dictionary &p_schema) {
	schema = p_schema.duplicate(true);
}

Dictionary CSVRowModel::get_schema() const {
	return schema.duplicate(true);
}

Error CSVRowModel::save_schema(const String &p_path) const {
	Error err;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		ERR_PRINT(vformat("Cannot open '%s' for writing.", p_path));
		return err == OK ? ERR_CANT_OPEN : err;
	}
	// Written by hand so the fields keep their order (the generic dictionary writer sorts the keys).
	String text = "{\n";
	const Array keys = schema.keys();
	for (int i = 0; i < keys.size(); i++) {
		String key_text;
		String value_text;
		VariantWriter::write_to_string(keys[i], key_text);
		VariantWriter::write_to_string(schema[keys[i]], value_text);
		text += key_text + ": " + value_text + (i + 1 < keys.size() ? ",\n" : "\n");
	}
	text += "}\n";
	file->store_string(text);
	return file->get_error();
}

Error CSVRowModel::load_schema(const String &p_path) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
	if (file.is_null()) {
		ERR_PRINT(vformat("Cannot open '%s' for reading.", p_path));
		return err == OK ? ERR_CANT_OPEN : err;
	}
	VariantParser::StreamString stream;
	stream.s = file->get_as_text();
	String errors;
	int line = 0;
	Variant value;
	if (VariantParser::parse(&stream, value, errors, line) != OK || value.get_type() != Variant::DICTIONARY) {
		ERR_PRINT(vformat("'%s' does not hold a schema.", p_path));
		return ERR_PARSE_ERROR;
	}
	set_schema(value);
	return OK;
}

PackedStringArray CSVRowModel::get_field_names() const {
	PackedStringArray names;
	for (const Variant &key : schema.keys()) {
		names.push_back(String(key));
	}
	return names;
}

Dictionary CSVRowModel::cast_row(const Variant &p_row) const {
	Dictionary out;
	int position = 0;
	for (const Variant &field : schema.keys()) {
		const Variant definition = schema[field];
		Variant raw;
		if (_raw_value(p_row, field, position, raw)) {
			out[field] = _cast_value(raw, _field_type(definition));
		} else if (definition.get_type() == Variant::DICTIONARY && Dictionary(definition).has("default")) {
			out[field] = Dictionary(definition)["default"];
		} else {
			out[field] = Variant();
		}
		position++;
	}
	return out;
}

Array CSVRowModel::cast_rows(const Array &p_rows) const {
	Array out;
	for (const Variant &row : p_rows) {
		out.push_back(cast_row(row));
	}
	return out;
}

Dictionary CSVRowModel::validate_row(const Variant &p_row) const {
	Dictionary report;
	Array errors;
	int position = 0;
	for (const Variant &field : schema.keys()) {
		const Variant definition = schema[field];
		const Dictionary d = definition.get_type() == Variant::DICTIONARY ? Dictionary(definition) : Dictionary();
		const FieldType type = _field_type(definition);
		Variant raw;
		const bool present = _raw_value(p_row, field, position, raw) && raw.get_type() != Variant::NIL;
		position++;
		auto add_error = [&](const String &p_message) {
			Dictionary e;
			e["field"] = String(field);
			e["message"] = p_message;
			errors.push_back(e);
		};
		if (!present) {
			if (d.has("required") && d["required"].booleanize()) {
				add_error("Missing required field.");
			}
			continue;
		}
		const Variant value = _cast_value(raw, type);
		if (!_fits(value, type)) {
			add_error(vformat("Value cannot be converted to %s.", _type_name(type)));
			continue;
		}
		if (d.has("enum") && d["enum"].get_type() == Variant::ARRAY && !_in_enum(value, d["enum"])) {
			add_error("Value is not in enum.");
		}
	}
	report["ok"] = errors.is_empty();
	report["errors"] = errors;
	report["row"] = cast_row(p_row);
	return report;
}

Array CSVRowModel::validate_rows(const Array &p_rows) const {
	Array out;
	for (int i = 0; i < p_rows.size(); i++) {
		Dictionary report = validate_row(p_rows[i]);
		report["index"] = i;
		out.push_back(report);
	}
	return out;
}

Dictionary CSVRowModel::serialize_row(const Variant &p_row, bool p_include_defaults) const {
	Dictionary cast = cast_row(p_row);
	if (p_include_defaults) {
		return cast;
	}
	Dictionary out;
	int position = 0;
	for (const Variant &field : schema.keys()) {
		const Variant definition = schema[field];
		Variant raw;
		const bool given = _raw_value(p_row, field, position, raw);
		position++;
		const bool has_default = definition.get_type() == Variant::DICTIONARY && Dictionary(definition).has("default");
		if (!given && has_default) {
			continue; // left out: the file does not need to repeat the default
		}
		out[field] = cast[field];
	}
	return out;
}

Array CSVRowModel::serialize_rows(const Array &p_rows, bool p_include_defaults) const {
	Array out;
	for (const Variant &row : p_rows) {
		out.push_back(serialize_row(row, p_include_defaults));
	}
	return out;
}

void CSVRowModel::_bind_methods() {
	ClassDB::bind_static_method("CSVRowModel", D_METHOD("from_schema", "schema"), &CSVRowModel::from_schema);
	ClassDB::bind_static_method("CSVRowModel", D_METHOD("from_file", "path"), &CSVRowModel::from_file);
	ClassDB::bind_static_method("CSVRowModel", D_METHOD("infer_from_rows", "rows", "options"), &CSVRowModel::infer_from_rows, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVRowModel", D_METHOD("infer_from_table", "table", "options"), &CSVRowModel::infer_from_table, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("set_schema", "schema"), &CSVRowModel::set_schema);
	ClassDB::bind_method(D_METHOD("get_schema"), &CSVRowModel::get_schema);
	ClassDB::bind_method(D_METHOD("save_schema", "path"), &CSVRowModel::save_schema);
	ClassDB::bind_method(D_METHOD("load_schema", "path"), &CSVRowModel::load_schema);
	ClassDB::bind_method(D_METHOD("get_field_names"), &CSVRowModel::get_field_names);
	ClassDB::bind_method(D_METHOD("cast_row", "row"), &CSVRowModel::cast_row);
	ClassDB::bind_method(D_METHOD("cast_rows", "rows"), &CSVRowModel::cast_rows);
	ClassDB::bind_method(D_METHOD("validate_row", "row"), &CSVRowModel::validate_row);
	ClassDB::bind_method(D_METHOD("validate_rows", "rows"), &CSVRowModel::validate_rows);
	ClassDB::bind_method(D_METHOD("serialize_row", "row", "include_defaults"), &CSVRowModel::serialize_row, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("serialize_rows", "rows", "include_defaults"), &CSVRowModel::serialize_rows, DEFVAL(true));
}
