/**************************************************************************/
/*  dotcsv_io.cpp                                                         */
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
#include "dotcsv_parser.h"
#include "dotcsv_value.h"

#include "core/object/class_db.h"

namespace {

// Parses a whole text, or a whole file, into rows of strings. Errors are reported and give no rows.
Error _parse_text(const String &p_text, const String &p_delimiter, const Dictionary &p_options, Vector<PackedStringArray> &r_rows) {
	DotCSVParser parser;
	Error err = parser.set_delimiter(p_delimiter);
	if (err != OK) {
		ERR_PRINT(parser.get_message());
		return err;
	}
	parser.set_options(DotCSVParseOptions::from_dictionary(p_options));
	parser.set_string(p_text);
	String message;
	err = DotCSVValue::read_all_rows(parser, r_rows, message);
	if (err != OK) {
		ERR_PRINT(message);
	}
	return err;
}

Error _parse_file(const String &p_path, const String &p_delimiter, const Dictionary &p_options, Vector<PackedStringArray> &r_rows) {
	r_rows.clear();
	DotCSVParser parser;
	Error err = parser.set_delimiter(p_delimiter);
	if (err != OK) {
		ERR_PRINT(parser.get_message());
		return err;
	}
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
	if (file.is_null()) {
		ERR_PRINT(vformat("Cannot open '%s' for reading.", p_path));
		return err == OK ? ERR_CANT_OPEN : err;
	}
	parser.set_options(DotCSVParseOptions::from_dictionary(p_options));
	parser.set_file(file);
	String message;
	err = DotCSVValue::read_all_rows(parser, r_rows, message);
	if (err != OK) {
		ERR_PRINT(message);
	}
	return err;
}

Array _rows_to_array(const Vector<PackedStringArray> &p_rows) {
	Array out;
	for (const PackedStringArray &row : p_rows) {
		out.push_back(row);
	}
	return out;
}

// Rows of strings as text: every row as wide as the widest, one line break after each row.
String _write_rows(const Vector<PackedStringArray> &p_rows, char32_t p_delimiter) {
	int width = 0;
	for (const PackedStringArray &row : p_rows) {
		width = MAX(width, int(row.size()));
	}
	String out;
	for (const PackedStringArray &row : p_rows) {
		Vector<String> fields;
		for (const String &f : row) {
			fields.push_back(f);
		}
		while (fields.size() < width) {
			fields.push_back(String());
		}
		out += DotCSVValue::join_line(fields, p_delimiter);
	}
	return out;
}

bool _store_text(const String &p_path, const String &p_text) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		ERR_PRINT(vformat("Cannot open '%s' for writing.", p_path));
		return false;
	}
	file->store_string(p_text);
	return file->get_error() == OK;
}

bool _check_delimiter(const String &p_delimiter, char32_t &r_delimiter) {
	String message;
	if (!DotCSVParser::parse_delimiter(p_delimiter, r_delimiter, message)) {
		ERR_PRINT(message);
		return false;
	}
	return true;
}

Array _import_text(const String &p_text, const String &p_delimiter, bool p_headers, bool p_unify, const Dictionary &p_options) {
	Vector<PackedStringArray> rows;
	if (_parse_text(p_text, p_delimiter, p_options, rows) != OK) {
		return Array();
	}
	return DotCSVValue::convert_rows(rows, p_headers, p_unify, DotCSVValueOptions::from_dictionary(p_options));
}

Array _import_path(const String &p_path, const String &p_delimiter, bool p_headers, bool p_unify, const Dictionary &p_options) {
	Vector<PackedStringArray> rows;
	if (_parse_file(p_path, p_delimiter, p_options, rows) != OK) {
		return Array();
	}
	return DotCSVValue::convert_rows(rows, p_headers, p_unify, DotCSVValueOptions::from_dictionary(p_options));
}

// Header names (union of all keys in order of appearance) of dictionary rows.
PackedStringArray _dictionary_columns(const Array &p_rows) {
	PackedStringArray names;
	HashSet<String> seen;
	for (const Variant &row : p_rows) {
		if (row.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary d = row;
		for (const Variant &key : d.keys()) {
			const String name = String(key);
			if (!seen.has(name)) {
				seen.insert(name);
				names.push_back(name);
			}
		}
	}
	return names;
}

// The value of a column in a dictionary row, matched by the key text.
Variant _row_value(const Dictionary &p_row, const String &p_name) {
	if (p_row.has(p_name)) {
		return p_row[p_name];
	}
	for (const Variant &key : p_row.keys()) {
		if (String(key) == p_name) {
			return p_row[key];
		}
	}
	return Variant();
}

String _export_string(const Array &p_data, const String &p_delimiter, bool p_headers, bool p_hex, bool p_alpha) {
	char32_t delimiter;
	if (!_check_delimiter(p_delimiter, delimiter)) {
		return String();
	}
	Vector<PackedStringArray> lines;
	if (p_headers) {
		const PackedStringArray columns = _dictionary_columns(p_data);
		if (columns.is_empty()) {
			return String(); // no dictionary has a key: there is no table to write
		}
		lines.push_back(columns);
		for (const Variant &row : p_data) {
			PackedStringArray fields;
			for (const String &name : columns) {
				fields.push_back(row.get_type() == Variant::DICTIONARY ? DotCSVValue::stringify(_row_value(row, name), p_hex, p_alpha) : String());
			}
			lines.push_back(fields);
		}
	} else {
		for (const Variant &row : p_data) {
			lines.push_back(DotCSVValue::row_to_strings(row, p_hex, p_alpha));
		}
	}
	return _write_rows(lines, delimiter);
}

} // namespace

// ---- DSVImporter ----

Array DSVImporter::import_file(const String &p_file_path, const String &p_delimiter, const Dictionary &p_options) {
	Vector<PackedStringArray> rows;
	if (_parse_file(p_file_path, p_delimiter, p_options, rows) != OK) {
		return Array();
	}
	return _rows_to_array(rows);
}

Array DSVImporter::import_string(const String &p_string, const String &p_delimiter, const Dictionary &p_options) {
	Vector<PackedStringArray> rows;
	if (_parse_text(p_string, p_delimiter, p_options, rows) != OK) {
		return Array();
	}
	return _rows_to_array(rows);
}

void DSVImporter::_bind_methods() {
	ClassDB::bind_static_method("DSVImporter", D_METHOD("import", "file_path", "delimiter", "options"), &DSVImporter::import_file, DEFVAL(","), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("DSVImporter", D_METHOD("import_string", "string", "delimiter", "options"), &DSVImporter::import_string, DEFVAL(","), DEFVAL(Dictionary()));
}

// ---- DSVExporter ----

String DSVExporter::export_string(const Array &p_data, const String &p_delimiter) {
	char32_t delimiter;
	if (!_check_delimiter(p_delimiter, delimiter)) {
		return String();
	}
	Vector<PackedStringArray> lines;
	for (const Variant &row : p_data) {
		PackedStringArray fields;
		if (row.get_type() == Variant::PACKED_STRING_ARRAY) {
			fields = row;
		} else {
			fields = DotCSVValue::row_to_strings(row, false, false);
		}
		lines.push_back(fields);
	}
	return _write_rows(lines, delimiter);
}

bool DSVExporter::export_file(const Array &p_data, const String &p_file_path, const String &p_delimiter) {
	char32_t delimiter;
	if (!_check_delimiter(p_delimiter, delimiter)) {
		return false;
	}
	return _store_text(p_file_path, export_string(p_data, p_delimiter));
}

void DSVExporter::_bind_methods() {
	ClassDB::bind_static_method("DSVExporter", D_METHOD("export", "data", "file_path", "delimiter"), &DSVExporter::export_file, DEFVAL(","));
	ClassDB::bind_static_method("DSVExporter", D_METHOD("export_string", "data", "delimiter"), &DSVExporter::export_string, DEFVAL(","));
}

// ---- CSVImporter ----

Array CSVImporter::import_file(const String &p_file_path, const String &p_delimiter, bool p_cast_fields_to_same_type, const Dictionary &p_options) {
	return _import_path(p_file_path, p_delimiter, false, p_cast_fields_to_same_type, p_options);
}

Array CSVImporter::import_string(const String &p_string, const String &p_delimiter, bool p_cast_fields_to_same_type, const Dictionary &p_options) {
	return _import_text(p_string, p_delimiter, false, p_cast_fields_to_same_type, p_options);
}

Array CSVImporter::import_with_headers(const String &p_file_path, const String &p_delimiter, bool p_cast_fields_to_same_type, const Dictionary &p_options) {
	return _import_path(p_file_path, p_delimiter, true, p_cast_fields_to_same_type, p_options);
}

Array CSVImporter::import_string_with_headers(const String &p_string, const String &p_delimiter, bool p_cast_fields_to_same_type, const Dictionary &p_options) {
	return _import_text(p_string, p_delimiter, true, p_cast_fields_to_same_type, p_options);
}

Array CSVImporter::import_with_dialect(const String &p_file_path, const Ref<CSVDialect> &p_dialect) {
	ERR_FAIL_COND_V_MSG(p_dialect.is_null(), Array(), "import_with_dialect requires a valid CSVDialect.");
	return _import_path(p_file_path, p_dialect->get_delimiter(), p_dialect->get_headers(), p_dialect->get_cast_fields(), p_dialect->get_options());
}

Array CSVImporter::import_string_with_dialect(const String &p_string, const Ref<CSVDialect> &p_dialect) {
	ERR_FAIL_COND_V_MSG(p_dialect.is_null(), Array(), "import_string_with_dialect requires a valid CSVDialect.");
	return _import_text(p_string, p_dialect->get_delimiter(), p_dialect->get_headers(), p_dialect->get_cast_fields(), p_dialect->get_options());
}

Variant CSVImporter::parse_record(const String &p_record, const Dictionary &p_options) {
	// A field that is wrapped in quotes is text: the quotes go, an inner pair of quotes is one quote, nothing else is read.
	const String trimmed = p_record.strip_edges();
	if (trimmed.length() >= 2 && trimmed[0] == '"' && trimmed[trimmed.length() - 1] == '"') {
		return trimmed.substr(1, trimmed.length() - 2).replace("\"\"", "\"");
	}
	return DotCSVValue::parse(p_record, DotCSVValueOptions::from_dictionary(p_options));
}

void CSVImporter::_bind_methods() {
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import", "file_path", "delimiter", "cast_fields_to_same_type", "options"), &CSVImporter::import_file, DEFVAL(","), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import_string", "string", "delimiter", "cast_fields_to_same_type", "options"), &CSVImporter::import_string, DEFVAL(","), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import_with_headers", "file_path", "delimiter", "cast_fields_to_same_type", "options"), &CSVImporter::import_with_headers, DEFVAL(","), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import_string_with_headers", "string", "delimiter", "cast_fields_to_same_type", "options"), &CSVImporter::import_string_with_headers, DEFVAL(","), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import_with_dialect", "file_path", "dialect"), &CSVImporter::import_with_dialect);
	ClassDB::bind_static_method("CSVImporter", D_METHOD("import_string_with_dialect", "string", "dialect"), &CSVImporter::import_string_with_dialect);
	ClassDB::bind_static_method("CSVImporter", D_METHOD("parse_record", "record", "options"), &CSVImporter::parse_record, DEFVAL(Dictionary()));
}

// ---- CSVExporter ----

String CSVExporter::stringify(const Variant &p_value, bool p_color_as_hex, bool p_hex_include_alpha) {
	return DotCSVValue::stringify(p_value, p_color_as_hex, p_hex_include_alpha);
}

String CSVExporter::export_string(const Array &p_data, const String &p_delimiter, bool p_color_as_hex, bool p_hex_include_alpha) {
	return _export_string(p_data, p_delimiter, false, p_color_as_hex, p_hex_include_alpha);
}

String CSVExporter::export_string_with_headers(const Array &p_data, const String &p_delimiter, bool p_color_as_hex, bool p_hex_include_alpha) {
	return _export_string(p_data, p_delimiter, true, p_color_as_hex, p_hex_include_alpha);
}

bool CSVExporter::export_file(const Array &p_data, const String &p_file_path, const String &p_delimiter, bool p_color_as_hex, bool p_hex_include_alpha) {
	char32_t delimiter;
	if (!_check_delimiter(p_delimiter, delimiter)) {
		return false;
	}
	return _store_text(p_file_path, export_string(p_data, p_delimiter, p_color_as_hex, p_hex_include_alpha));
}

bool CSVExporter::export_with_headers(const Array &p_data, const String &p_file_path, const String &p_delimiter, bool p_color_as_hex, bool p_hex_include_alpha) {
	char32_t delimiter;
	if (!_check_delimiter(p_delimiter, delimiter)) {
		return false;
	}
	return _store_text(p_file_path, export_string_with_headers(p_data, p_delimiter, p_color_as_hex, p_hex_include_alpha));
}

void CSVExporter::_bind_methods() {
	ClassDB::bind_static_method("CSVExporter", D_METHOD("export", "data", "file_path", "delimiter", "color_as_hex", "hex_include_alpha"), &CSVExporter::export_file, DEFVAL(","), DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("CSVExporter", D_METHOD("export_string", "data", "delimiter", "color_as_hex", "hex_include_alpha"), &CSVExporter::export_string, DEFVAL(","), DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("CSVExporter", D_METHOD("export_with_headers", "data", "file_path", "delimiter", "color_as_hex", "hex_include_alpha"), &CSVExporter::export_with_headers, DEFVAL(","), DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("CSVExporter", D_METHOD("export_string_with_headers", "data", "delimiter", "color_as_hex", "hex_include_alpha"), &CSVExporter::export_string_with_headers, DEFVAL(","), DEFVAL(false), DEFVAL(false));
	ClassDB::bind_static_method("CSVExporter", D_METHOD("stringify", "value", "color_as_hex", "hex_include_alpha"), &CSVExporter::stringify, DEFVAL(false), DEFVAL(false));
}

// ---- CSVDialect ----

Ref<CSVDialect> CSVDialect::from_profile(const String &p_name) {
	Ref<CSVDialect> dialect;
	dialect.instantiate();
	const String name = p_name.to_lower();
	if (name == "tsv") {
		dialect->delimiter = "\t";
	} else if (name == "pipes") {
		dialect->delimiter = "|";
	} else if (name == "excel") {
		dialect->headers = true;
		dialect->options["trim_fields"] = true;
		dialect->options["skip_empty_rows"] = true;
	} // "csv" and "rfc4180" are the defaults; an unknown name gives them too
	return dialect;
}

Ref<CSVDialect> CSVDialect::from_dictionary(const Dictionary &p_data) {
	Ref<CSVDialect> dialect;
	dialect.instantiate();
	if (p_data.has("delimiter")) {
		// A delimiter that cannot work is reported and the default stays.
		const String wanted = String(p_data["delimiter"]);
		char32_t parsed;
		String message;
		if (DotCSVParser::parse_delimiter(wanted, parsed, message)) {
			dialect->delimiter = wanted;
		} else {
			ERR_PRINT(message);
		}
	}
	if (p_data.has("headers")) {
		dialect->headers = p_data["headers"].booleanize();
	}
	if (p_data.has("cast_fields")) {
		dialect->cast_fields = p_data["cast_fields"].booleanize();
	}
	if (p_data.has("options") && p_data["options"].get_type() == Variant::DICTIONARY) {
		dialect->options = Dictionary(p_data["options"]).duplicate();
	}
	return dialect;
}

Ref<CSVDialect> CSVDialect::sniff(const String &p_sample, const Dictionary &p_options) {
	Ref<CSVDialect> dialect;
	dialect.instantiate();

	// Candidate delimiters: the given ones (single characters) or the usual four.
	Vector<char32_t> candidates;
	const StringName list_key = p_options.has("delimiters") ? StringName("delimiters") : StringName("candidates");
	if (p_options.has(list_key) && p_options[list_key].get_type() == Variant::ARRAY) {
		for (const Variant &d : Array(p_options[list_key])) {
			const String s = d;
			if (s.length() == 1 && s[0] != '"' && s[0] != '\n' && s[0] != '\r') {
				candidates.push_back(s[0]);
			}
		}
	}
	if (candidates.is_empty()) {
		candidates.push_back(',');
		candidates.push_back(';');
		candidates.push_back('\t');
		candidates.push_back('|');
	}

	// Look at the first lines. A delimiter fits when every line has the same number (at least two) of fields;
	// the one with the most fields wins, ties go to the earlier candidate.
	Vector<PackedStringArray> best_rows;
	int best_fields = 1;
	char32_t best_delimiter = ',';
	for (const char32_t candidate : candidates) {
		DotCSVParser parser;
		parser.set_delimiter(String::chr(candidate));
		DotCSVParseOptions parse_options;
		parse_options.row_length_mode = DotCSVOptions::ROW_LENGTH_STRICT;
		parser.set_options(parse_options);
		parser.set_string(p_sample);
		Vector<PackedStringArray> rows;
		PackedStringArray row;
		bool ok = true;
		while (rows.size() < 32) {
			const Error err = parser.read_row(row);
			if (err == ERR_FILE_EOF) {
				break;
			}
			if (err != OK) {
				ok = false;
				break;
			}
			rows.push_back(row);
		}
		if (ok && !rows.is_empty() && rows[0].size() > best_fields) {
			best_fields = rows[0].size();
			best_delimiter = candidate;
			best_rows = rows;
		}
	}
	dialect->delimiter = String::chr(best_delimiter);
	if (best_rows.is_empty()) {
		// No delimiter splits the text; judge the header row by the lines as they are.
		DotCSVParser parser;
		parser.set_delimiter(dialect->delimiter);
		parser.set_string(p_sample);
		PackedStringArray row;
		while (best_rows.size() < 32 && parser.read_row(row) == OK) {
			best_rows.push_back(row);
		}
	}

	// A header row: at least two rows, and no field of the first row is a number, bool, colour, empty or other value.
	if (best_rows.size() >= 2) {
		bool header_like = true;
		const DotCSVValueOptions value_options;
		for (const String &field : best_rows[0]) {
			if (field.strip_edges().is_empty() || DotCSVValue::parse(field, value_options).get_type() != Variant::STRING) {
				header_like = false;
				break;
			}
		}
		dialect->headers = header_like;
	}
	return dialect;
}

void CSVDialect::set_delimiter(const String &p_delimiter) {
	delimiter = p_delimiter;
}

String CSVDialect::get_delimiter() const {
	return delimiter;
}

void CSVDialect::set_headers(bool p_headers) {
	headers = p_headers;
}

bool CSVDialect::get_headers() const {
	return headers;
}

void CSVDialect::set_cast_fields(bool p_cast_fields) {
	cast_fields = p_cast_fields;
}

bool CSVDialect::get_cast_fields() const {
	return cast_fields;
}

void CSVDialect::set_options(const Dictionary &p_options) {
	options = p_options.duplicate();
}

Dictionary CSVDialect::get_options() const {
	return options.duplicate();
}

Dictionary CSVDialect::to_dictionary() const {
	Dictionary data;
	char32_t parsed;
	String message;
	data["delimiter"] = DotCSVParser::parse_delimiter(delimiter, parsed, message) ? delimiter : String(","); // a delimiter that cannot work is not written out
	data["headers"] = headers;
	data["cast_fields"] = cast_fields;
	data["options"] = options.duplicate();
	return data;
}

Array CSVDialect::import_string(const String &p_string) const {
	return _import_text(p_string, delimiter, headers, cast_fields, options);
}

Array CSVDialect::import_file(const String &p_path) const {
	return _import_path(p_path, delimiter, headers, cast_fields, options);
}

void CSVDialect::_bind_methods() {
	ClassDB::bind_static_method("CSVDialect", D_METHOD("from_profile", "name"), &CSVDialect::from_profile);
	ClassDB::bind_static_method("CSVDialect", D_METHOD("from_dictionary", "data"), &CSVDialect::from_dictionary);
	ClassDB::bind_static_method("CSVDialect", D_METHOD("sniff", "sample", "options"), &CSVDialect::sniff, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("set_delimiter", "delimiter"), &CSVDialect::set_delimiter);
	ClassDB::bind_method(D_METHOD("get_delimiter"), &CSVDialect::get_delimiter);
	ClassDB::bind_method(D_METHOD("set_headers", "headers"), &CSVDialect::set_headers);
	ClassDB::bind_method(D_METHOD("get_headers"), &CSVDialect::get_headers);
	ClassDB::bind_method(D_METHOD("set_cast_fields", "cast_fields"), &CSVDialect::set_cast_fields);
	ClassDB::bind_method(D_METHOD("get_cast_fields"), &CSVDialect::get_cast_fields);
	ClassDB::bind_method(D_METHOD("set_options", "options"), &CSVDialect::set_options);
	ClassDB::bind_method(D_METHOD("get_options"), &CSVDialect::get_options);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &CSVDialect::to_dictionary);
	ClassDB::bind_method(D_METHOD("import_string", "string"), &CSVDialect::import_string);
	ClassDB::bind_method(D_METHOD("import_file", "path"), &CSVDialect::import_file);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "delimiter"), "set_delimiter", "get_delimiter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "headers"), "set_headers", "get_headers");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cast_fields"), "set_cast_fields", "get_cast_fields");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "options"), "set_options", "get_options");
}

// ---- DSVReader ----

Error DSVReader::open(const String &p_file_path, const String &p_delimiter, const Dictionary &p_options) {
	close();
	last_error = OK;
	ERR_FAIL_COND_V(p_file_path.is_empty(), (last_error = ERR_INVALID_PARAMETER));
	DotCSVParser *new_parser = memnew(DotCSVParser);
	Error err = new_parser->set_delimiter(p_delimiter);
	if (err != OK) {
		ERR_PRINT(new_parser->get_message());
		memdelete(new_parser);
		return last_error = err;
	}
	file = FileAccess::open(p_file_path, FileAccess::READ, &err);
	if (file.is_null()) {
		memdelete(new_parser);
		return last_error = (err == OK ? ERR_CANT_OPEN : err);
	}
	new_parser->set_options(DotCSVParseOptions::from_dictionary(p_options));
	new_parser->set_file(file);
	parser = new_parser;
	finished = false;
	return OK;
}

PackedStringArray DSVReader::read_row() {
	PackedStringArray row;
	if (parser == nullptr || finished) {
		return row;
	}
	const Error err = parser->read_row(row);
	if (err == ERR_FILE_EOF) {
		finished = true;
		return PackedStringArray();
	}
	if (err != OK) {
		ERR_PRINT(parser->get_message());
		last_error = err;
		finished = true;
		return PackedStringArray();
	}
	return row;
}

Array DSVReader::read_rows(int p_max_rows) {
	Array rows;
	ERR_FAIL_COND_V_MSG(p_max_rows < 0, rows, "max_rows must be zero or more.");
	while (p_max_rows == 0 || rows.size() < p_max_rows) {
		const PackedStringArray row = read_row();
		if (row.is_empty()) {
			break;
		}
		rows.push_back(row);
	}
	return rows;
}

bool DSVReader::is_eof() const {
	return finished;
}

Error DSVReader::get_error() const {
	return last_error;
}

int DSVReader::get_line() const {
	return parser ? parser->get_line() : 0;
}

uint64_t DSVReader::get_position() const {
	return parser ? parser->get_position() : 0;
}

uint64_t DSVReader::get_length() const {
	return file.is_valid() ? file->get_length() : 0;
}

void DSVReader::close() {
	if (parser) {
		memdelete(parser);
		parser = nullptr;
	}
	file.unref();
	finished = true;
}

DSVReader::~DSVReader() {
	close();
}

void DSVReader::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open", "file_path", "delimiter", "options"), &DSVReader::open, DEFVAL(","), DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("read_row"), &DSVReader::read_row);
	ClassDB::bind_method(D_METHOD("read_rows", "max_rows"), &DSVReader::read_rows, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("is_eof"), &DSVReader::is_eof);
	ClassDB::bind_method(D_METHOD("get_error"), &DSVReader::get_error);
	ClassDB::bind_method(D_METHOD("get_line"), &DSVReader::get_line);
	ClassDB::bind_method(D_METHOD("get_position"), &DSVReader::get_position);
	ClassDB::bind_method(D_METHOD("get_length"), &DSVReader::get_length);
	ClassDB::bind_method(D_METHOD("close"), &DSVReader::close);
}

// ---- CSVReader ----

Variant CSVReader::_convert_row(const PackedStringArray &p_row) const {
	const DotCSVValueOptions value_options = DotCSVValueOptions::from_dictionary(options);
	Array values;
	for (const String &field : p_row) {
		values.push_back(cast_fields ? DotCSVValue::parse(field, value_options) : Variant(field));
	}
	if (!headers) {
		return values;
	}
	Dictionary row;
	for (int i = 0; i < header_names.size(); i++) {
		row[header_names[i]] = i < values.size() ? values[i] : Variant();
	}
	return row;
}

void CSVReader::set_headers(bool p_headers) {
	headers = p_headers;
}

bool CSVReader::get_headers() const {
	return headers;
}

void CSVReader::set_cast_fields(bool p_cast_fields) {
	cast_fields = p_cast_fields;
}

bool CSVReader::get_cast_fields() const {
	return cast_fields;
}

PackedStringArray CSVReader::get_header_names() const {
	return header_names;
}

Error CSVReader::open(const String &p_file_path, const String &p_delimiter, bool p_headers, bool p_cast_fields, const Dictionary &p_options) {
	headers = p_headers;
	cast_fields = p_cast_fields;
	options = p_options.duplicate();
	header_names.clear();
	if (reader.is_null()) {
		reader.instantiate();
	}
	const Error err = reader->open(p_file_path, p_delimiter, p_options);
	if (err != OK) {
		return err;
	}
	if (headers) {
		header_names = reader->read_row();
		if (header_names.is_empty()) {
			return reader->get_error(); // an empty file has no header row, which is not an error
		}
	}
	return OK;
}

Error CSVReader::open_with_dialect(const String &p_file_path, const Ref<CSVDialect> &p_dialect) {
	ERR_FAIL_COND_V_MSG(p_dialect.is_null(), ERR_INVALID_PARAMETER, "open_with_dialect requires a valid CSVDialect.");
	return open(p_file_path, p_dialect->get_delimiter(), p_dialect->get_headers(), p_dialect->get_cast_fields(), p_dialect->get_options());
}

Variant CSVReader::read_row() {
	if (reader.is_null()) {
		return Variant();
	}
	const PackedStringArray row = reader->read_row();
	if (row.is_empty()) {
		return Variant();
	}
	return _convert_row(row);
}

Array CSVReader::read_rows(int p_max_rows) {
	Array rows;
	ERR_FAIL_COND_V_MSG(p_max_rows < 0, rows, "max_rows must be zero or more.");
	while (p_max_rows == 0 || rows.size() < p_max_rows) {
		const Variant row = read_row();
		if (row.get_type() == Variant::NIL) {
			break;
		}
		rows.push_back(row);
	}
	return rows;
}

bool CSVReader::is_eof() const {
	return reader.is_null() || reader->is_eof();
}

Error CSVReader::get_error() const {
	return reader.is_null() ? OK : reader->get_error();
}

int CSVReader::get_line() const {
	return reader.is_null() ? 0 : reader->get_line();
}

uint64_t CSVReader::get_position() const {
	return reader.is_null() ? 0 : reader->get_position();
}

uint64_t CSVReader::get_length() const {
	return reader.is_null() ? 0 : reader->get_length();
}

void CSVReader::close() {
	if (reader.is_valid()) {
		reader->close();
	}
	header_names.clear();
}

void CSVReader::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_headers", "headers"), &CSVReader::set_headers);
	ClassDB::bind_method(D_METHOD("get_headers"), &CSVReader::get_headers);
	ClassDB::bind_method(D_METHOD("set_cast_fields", "cast_fields"), &CSVReader::set_cast_fields);
	ClassDB::bind_method(D_METHOD("get_cast_fields"), &CSVReader::get_cast_fields);
	ClassDB::bind_method(D_METHOD("get_header_names"), &CSVReader::get_header_names);
	ClassDB::bind_method(D_METHOD("open", "file_path", "delimiter", "headers", "cast_fields", "options"), &CSVReader::open, DEFVAL(","), DEFVAL(false), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("open_with_dialect", "file_path", "dialect"), &CSVReader::open_with_dialect);
	ClassDB::bind_method(D_METHOD("read_row"), &CSVReader::read_row);
	ClassDB::bind_method(D_METHOD("read_rows", "max_rows"), &CSVReader::read_rows, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("is_eof"), &CSVReader::is_eof);
	ClassDB::bind_method(D_METHOD("get_error"), &CSVReader::get_error);
	ClassDB::bind_method(D_METHOD("get_line"), &CSVReader::get_line);
	ClassDB::bind_method(D_METHOD("get_position"), &CSVReader::get_position);
	ClassDB::bind_method(D_METHOD("get_length"), &CSVReader::get_length);
	ClassDB::bind_method(D_METHOD("close"), &CSVReader::close);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "headers"), "set_headers", "get_headers");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cast_fields"), "set_cast_fields", "get_cast_fields");
}

// ---- DSVWriter ----

Error DSVWriter::open(const String &p_file_path, const String &p_delimiter, bool p_append) {
	close();
	last_error = OK;
	char32_t parsed;
	String message;
	if (!DotCSVParser::parse_delimiter(p_delimiter, parsed, message)) {
		ERR_PRINT(message);
		return last_error = ERR_INVALID_PARAMETER;
	}
	delimiter = p_delimiter;
	had_content_on_open = false;
	Error err = OK;
	if (p_append && FileAccess::exists(p_file_path)) {
		file = FileAccess::open(p_file_path, FileAccess::READ_WRITE, &err);
		if (file.is_valid()) {
			file->seek_end();
			had_content_on_open = file->get_length() > 0;
		}
	} else {
		file = FileAccess::open(p_file_path, FileAccess::WRITE, &err);
	}
	if (file.is_null()) {
		return last_error = (err == OK ? ERR_CANT_OPEN : err);
	}
	return OK;
}

bool DSVWriter::write_row(const Variant &p_row) {
	ERR_FAIL_COND_V_MSG(file.is_null(), false, "DSVWriter is not open.");
	const PackedStringArray fields = p_row.get_type() == Variant::PACKED_STRING_ARRAY ? PackedStringArray(p_row) : DotCSVValue::row_to_strings(p_row, false, false);
	Vector<String> list;
	for (const String &f : fields) {
		list.push_back(f);
	}
	file->store_string(DotCSVValue::join_line(list, delimiter[0]));
	if (file->get_error() != OK) {
		last_error = file->get_error();
		return false;
	}
	return true;
}

bool DSVWriter::write_rows(const Array &p_rows) {
	for (const Variant &row : p_rows) {
		if (!write_row(row)) {
			return false;
		}
	}
	return true;
}

Error DSVWriter::get_error() const {
	return last_error;
}

void DSVWriter::close() {
	file.unref();
}

void DSVWriter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open", "file_path", "delimiter", "append"), &DSVWriter::open, DEFVAL(","), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("write_row", "row"), &DSVWriter::write_row);
	ClassDB::bind_method(D_METHOD("write_rows", "rows"), &DSVWriter::write_rows);
	ClassDB::bind_method(D_METHOD("get_error"), &DSVWriter::get_error);
	ClassDB::bind_method(D_METHOD("close"), &DSVWriter::close);
}

// ---- CSVWriter ----

PackedStringArray CSVWriter::_row_to_strings(const Variant &p_row) {
	if (p_row.get_type() == Variant::DICTIONARY && headers) {
		const Dictionary d = p_row;
		if (header_names.is_empty()) {
			for (const Variant &key : d.keys()) {
				header_names.push_back(String(key));
			}
			names_inferred = true;
		}
		PackedStringArray out;
		for (const String &name : header_names) {
			out.push_back(DotCSVValue::stringify(_row_value(d, name), color_as_hex, hex_include_alpha));
		}
		return out;
	}
	return DotCSVValue::row_to_strings(p_row, color_as_hex, hex_include_alpha);
}

void CSVWriter::set_headers(bool p_headers) {
	headers = p_headers;
}

bool CSVWriter::get_headers() const {
	return headers;
}

void CSVWriter::set_header_names(const PackedStringArray &p_header_names) {
	header_names = p_header_names;
	names_inferred = false;
}

PackedStringArray CSVWriter::get_header_names() const {
	return header_names;
}

void CSVWriter::set_color_as_hex(bool p_color_as_hex) {
	color_as_hex = p_color_as_hex;
}

bool CSVWriter::get_color_as_hex() const {
	return color_as_hex;
}

void CSVWriter::set_hex_include_alpha(bool p_hex_include_alpha) {
	hex_include_alpha = p_hex_include_alpha;
}

bool CSVWriter::get_hex_include_alpha() const {
	return hex_include_alpha;
}

Error CSVWriter::open(const String &p_file_path, const String &p_delimiter, bool p_append) {
	if (writer.is_null()) {
		writer.instantiate();
	}
	if (names_inferred) {
		header_names.clear(); // names taken from an earlier file's first row do not carry over
		names_inferred = false;
	}
	const Error err = writer->open(p_file_path, p_delimiter, p_append);
	// Appending to a file that already has data: its header row is there.
	wrote_headers = err == OK && p_append && writer->had_content();
	return err;
}

bool CSVWriter::write_row(const Variant &p_row) {
	ERR_FAIL_COND_V_MSG(writer.is_null() || !writer->is_open(), false, "CSVWriter is not open.");
	const PackedStringArray fields = _row_to_strings(p_row);
	if (headers && !wrote_headers) {
		wrote_headers = true;
		if (!header_names.is_empty() && !writer->write_row(header_names)) {
			return false;
		}
	}
	return writer->write_row(fields);
}

bool CSVWriter::write_rows(const Array &p_rows) {
	for (const Variant &row : p_rows) {
		if (!write_row(row)) {
			return false;
		}
	}
	return true;
}

Error CSVWriter::get_error() const {
	return writer.is_null() ? OK : writer->get_error();
}

void CSVWriter::close() {
	if (writer.is_valid()) {
		writer->close();
	}
}

void CSVWriter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_headers", "headers"), &CSVWriter::set_headers);
	ClassDB::bind_method(D_METHOD("get_headers"), &CSVWriter::get_headers);
	ClassDB::bind_method(D_METHOD("set_header_names", "header_names"), &CSVWriter::set_header_names);
	ClassDB::bind_method(D_METHOD("get_header_names"), &CSVWriter::get_header_names);
	ClassDB::bind_method(D_METHOD("set_color_as_hex", "color_as_hex"), &CSVWriter::set_color_as_hex);
	ClassDB::bind_method(D_METHOD("get_color_as_hex"), &CSVWriter::get_color_as_hex);
	ClassDB::bind_method(D_METHOD("set_hex_include_alpha", "hex_include_alpha"), &CSVWriter::set_hex_include_alpha);
	ClassDB::bind_method(D_METHOD("get_hex_include_alpha"), &CSVWriter::get_hex_include_alpha);
	ClassDB::bind_method(D_METHOD("open", "file_path", "delimiter", "append"), &CSVWriter::open, DEFVAL(","), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("write_row", "row"), &CSVWriter::write_row);
	ClassDB::bind_method(D_METHOD("write_rows", "rows"), &CSVWriter::write_rows);
	ClassDB::bind_method(D_METHOD("get_error"), &CSVWriter::get_error);
	ClassDB::bind_method(D_METHOD("close"), &CSVWriter::close);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "headers"), "set_headers", "get_headers");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "header_names"), "set_header_names", "get_header_names");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "color_as_hex"), "set_color_as_hex", "get_color_as_hex");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hex_include_alpha"), "set_hex_include_alpha", "get_hex_include_alpha");
}

// ---- CSV resource ----

CSV::CSV() {
	null_values.push_back(String());
	true_values.push_back("true");
	true_values.push_back("True");
	true_values.push_back("TRUE");
	false_values.push_back("false");
	false_values.push_back("False");
	false_values.push_back("FALSE");
}

void CSV::set_headers(bool p_headers) {
	headers = p_headers;
}

bool CSV::get_headers() const {
	return headers;
}

void CSV::set_delimiter(const String &p_delimiter) {
	delimiter = p_delimiter;
}

String CSV::get_delimiter() const {
	return delimiter;
}

void CSV::set_trim_fields(bool p_trim_fields) {
	trim_fields = p_trim_fields;
}

bool CSV::get_trim_fields() const {
	return trim_fields;
}

void CSV::set_skip_empty_rows(bool p_skip_empty_rows) {
	skip_empty_rows = p_skip_empty_rows;
}

bool CSV::get_skip_empty_rows() const {
	return skip_empty_rows;
}

void CSV::set_comment_prefixes(const PackedStringArray &p_comment_prefixes) {
	comment_prefixes = p_comment_prefixes;
}

PackedStringArray CSV::get_comment_prefixes() const {
	return comment_prefixes;
}

void CSV::set_row_length_mode(int p_row_length_mode) {
	row_length_mode = CLAMP(p_row_length_mode, int(DotCSVOptions::ROW_LENGTH_STRICT), int(DotCSVOptions::ROW_LENGTH_JAGGED));
}

int CSV::get_row_length_mode() const {
	return row_length_mode;
}

void CSV::set_null_values(const PackedStringArray &p_null_values) {
	null_values = p_null_values;
}

PackedStringArray CSV::get_null_values() const {
	return null_values;
}

void CSV::set_true_values(const PackedStringArray &p_true_values) {
	true_values = p_true_values;
}

PackedStringArray CSV::get_true_values() const {
	return true_values;
}

void CSV::set_false_values(const PackedStringArray &p_false_values) {
	false_values = p_false_values;
}

PackedStringArray CSV::get_false_values() const {
	return false_values;
}

void CSV::set_rows(const TypedArray<Dictionary> &p_rows) {
	rows = p_rows;
}

TypedArray<Dictionary> CSV::get_rows() const {
	return rows;
}

Dictionary CSV::get_parser_options() const {
	Dictionary options;
	options["trim_fields"] = trim_fields;
	options["skip_empty_rows"] = skip_empty_rows;
	options["comment_prefixes"] = comment_prefixes;
	options["row_length_mode"] = row_length_mode;
	options["null_values"] = null_values;
	options["true_values"] = true_values;
	options["false_values"] = false_values;
	return options;
}

Variant CSV::convert_to_variant(const String &p_text) const {
	return CSVImporter::parse_record(p_text, get_parser_options());
}

Error CSV::_load_text(const String &p_text) {
	rows.clear();
	Vector<PackedStringArray> parsed;
	const Dictionary options = get_parser_options();
	const Error err = _parse_text(p_text, delimiter, options, parsed);
	if (err != OK) {
		return err == ERR_PARSE_ERROR ? err : ERR_PARSE_ERROR;
	}
	const Array converted = DotCSVValue::convert_rows(parsed, headers, true, DotCSVValueOptions::from_dictionary(options));
	for (const Variant &row : converted) {
		if (row.get_type() == Variant::DICTIONARY) {
			rows.push_back(row);
		} else {
			Dictionary numbered; // without headers the columns are numbered
			const Array values = row;
			for (int i = 0; i < values.size(); i++) {
				numbered[i] = values[i];
			}
			rows.push_back(numbered);
		}
	}
	return OK;
}

Error CSV::load_string(const String &p_string) {
	return _load_text(p_string);
}

Error CSV::load_file(const String &p_path) {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
	if (file.is_null()) {
		ERR_PRINT(vformat("Cannot open CSV file '%s'.", p_path));
		return err == OK ? ERR_CANT_OPEN : err;
	}
	rows.clear();
	Vector<PackedStringArray> parsed;
	DotCSVParser parser;
	const Dictionary options = get_parser_options();
	err = parser.set_delimiter(delimiter);
	if (err != OK) {
		ERR_PRINT(parser.get_message());
		return err;
	}
	parser.set_options(DotCSVParseOptions::from_dictionary(options));
	parser.set_file(file);
	String message;
	if (DotCSVValue::read_all_rows(parser, parsed, message) != OK) {
		ERR_PRINT(message);
		return ERR_PARSE_ERROR;
	}
	const Array converted = DotCSVValue::convert_rows(parsed, headers, true, DotCSVValueOptions::from_dictionary(options));
	for (const Variant &row : converted) {
		if (row.get_type() == Variant::DICTIONARY) {
			rows.push_back(row);
		} else {
			Dictionary numbered;
			const Array values = row;
			for (int i = 0; i < values.size(); i++) {
				numbered[i] = values[i];
			}
			rows.push_back(numbered);
		}
	}
	return OK;
}

String CSV::save_to_string() const {
	char32_t parsed_delimiter;
	if (!_check_delimiter(delimiter, parsed_delimiter)) {
		return String();
	}
	// Columns in order of first appearance; the header row is written only when headers are on.
	Vector<Variant> columns;
	HashSet<String> seen;
	for (const Variant &row : rows) {
		const Dictionary d = row;
		for (const Variant &key : d.keys()) {
			const String column_name = DotCSVValue::key_text(key);
			if (!seen.has(column_name)) {
				seen.insert(column_name);
				columns.push_back(key);
			}
		}
	}
	Vector<PackedStringArray> lines;
	if (headers) {
		PackedStringArray names;
		for (const Variant &key : columns) {
			names.push_back(String(key));
		}
		lines.push_back(names);
	}
	for (const Variant &row : rows) {
		const Dictionary d = row;
		PackedStringArray fields;
		for (const Variant &key : columns) {
			fields.push_back(d.has(key) ? DotCSVValue::stringify(d[key]) : String());
		}
		lines.push_back(fields);
	}
	return _write_rows(lines, parsed_delimiter);
}

void CSV::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_headers", "headers"), &CSV::set_headers);
	ClassDB::bind_method(D_METHOD("get_headers"), &CSV::get_headers);
	ClassDB::bind_method(D_METHOD("set_delimiter", "delimiter"), &CSV::set_delimiter);
	ClassDB::bind_method(D_METHOD("get_delimiter"), &CSV::get_delimiter);
	ClassDB::bind_method(D_METHOD("set_trim_fields", "trim_fields"), &CSV::set_trim_fields);
	ClassDB::bind_method(D_METHOD("get_trim_fields"), &CSV::get_trim_fields);
	ClassDB::bind_method(D_METHOD("set_skip_empty_rows", "skip_empty_rows"), &CSV::set_skip_empty_rows);
	ClassDB::bind_method(D_METHOD("get_skip_empty_rows"), &CSV::get_skip_empty_rows);
	ClassDB::bind_method(D_METHOD("set_comment_prefixes", "comment_prefixes"), &CSV::set_comment_prefixes);
	ClassDB::bind_method(D_METHOD("get_comment_prefixes"), &CSV::get_comment_prefixes);
	ClassDB::bind_method(D_METHOD("set_row_length_mode", "row_length_mode"), &CSV::set_row_length_mode);
	ClassDB::bind_method(D_METHOD("get_row_length_mode"), &CSV::get_row_length_mode);
	ClassDB::bind_method(D_METHOD("set_null_values", "null_values"), &CSV::set_null_values);
	ClassDB::bind_method(D_METHOD("get_null_values"), &CSV::get_null_values);
	ClassDB::bind_method(D_METHOD("set_true_values", "true_values"), &CSV::set_true_values);
	ClassDB::bind_method(D_METHOD("get_true_values"), &CSV::get_true_values);
	ClassDB::bind_method(D_METHOD("set_false_values", "false_values"), &CSV::set_false_values);
	ClassDB::bind_method(D_METHOD("get_false_values"), &CSV::get_false_values);
	ClassDB::bind_method(D_METHOD("set_rows", "rows"), &CSV::set_rows);
	ClassDB::bind_method(D_METHOD("get_rows"), &CSV::get_rows);
	ClassDB::bind_method(D_METHOD("get_parser_options"), &CSV::get_parser_options);
	ClassDB::bind_method(D_METHOD("convert_to_variant", "text"), &CSV::convert_to_variant);
	ClassDB::bind_method(D_METHOD("load_file", "path"), &CSV::load_file);
	ClassDB::bind_method(D_METHOD("load_string", "string"), &CSV::load_string);
	ClassDB::bind_method(D_METHOD("save_to_string"), &CSV::save_to_string);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "headers"), "set_headers", "get_headers");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "delimiter"), "set_delimiter", "get_delimiter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "trim_fields"), "set_trim_fields", "get_trim_fields");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "skip_empty_rows"), "set_skip_empty_rows", "get_skip_empty_rows");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "comment_prefixes"), "set_comment_prefixes", "get_comment_prefixes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "row_length_mode", PROPERTY_HINT_ENUM, "Strict,Pad Short,Pad or Truncate,Jagged"), "set_row_length_mode", "get_row_length_mode");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "null_values"), "set_null_values", "get_null_values");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "true_values"), "set_true_values", "get_true_values");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "false_values"), "set_false_values", "get_false_values");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rows", PROPERTY_HINT_ARRAY_TYPE, "Dictionary"), "set_rows", "get_rows");

	ClassDB::bind_integer_constant(get_class_static(), "RowLengthMode", "ROW_LENGTH_STRICT", DotCSVOptions::ROW_LENGTH_STRICT);
	ClassDB::bind_integer_constant(get_class_static(), "RowLengthMode", "ROW_LENGTH_PAD_SHORT", DotCSVOptions::ROW_LENGTH_PAD_SHORT);
	ClassDB::bind_integer_constant(get_class_static(), "RowLengthMode", "ROW_LENGTH_PAD_OR_TRUNCATE", DotCSVOptions::ROW_LENGTH_PAD_OR_TRUNCATE);
	ClassDB::bind_integer_constant(get_class_static(), "RowLengthMode", "ROW_LENGTH_JAGGED", DotCSVOptions::ROW_LENGTH_JAGGED);
}
