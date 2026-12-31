/**************************************************************************/
/*  resource_importer_csv.cpp                                             */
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

#include "resource_importer_csv.h"

#include "dotcsv.h"

#include "core/io/resource_saver.h"

String ResourceImporterCSV::get_importer_name() const {
	return "dotcsv";
}

String ResourceImporterCSV::get_visible_name() const {
	return "CSV";
}

void ResourceImporterCSV::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("csv");
	p_extensions->push_back("tsv");
	p_extensions->push_back("psv");
}

String ResourceImporterCSV::get_save_extension() const {
	return "res";
}

String ResourceImporterCSV::get_resource_type() const {
	return "CSV";
}

int ResourceImporterCSV::get_preset_count() const {
	return 1;
}

String ResourceImporterCSV::get_preset_name(int p_idx) const {
	return "Default";
}

void ResourceImporterCSV::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
	r_options->push_back(ImportOption(PropertyInfo(Variant::INT, "delimiter", PROPERTY_HINT_ENUM, "Comma,Semicolon,Tab,Pipe"), DELIMITER_COMMA));
	r_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "headers"), true));
	r_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "trim_fields"), false));
	r_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "skip_empty_rows"), false));
	r_options->push_back(ImportOption(PropertyInfo(Variant::INT, "row_length_mode", PROPERTY_HINT_ENUM, "Strict,Pad Short,Pad or Truncate,Jagged"), DotCSVOptions::ROW_LENGTH_STRICT));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "comment_prefixes"), "#,//"));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "null_values"), "NULL,nil"));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "true_values"), "yes,on,1"));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "false_values"), "no,off,0"));
}

bool ResourceImporterCSV::get_option_visibility(const String &p_path, const String &p_option, const HashMap<StringName, Variant> &p_options) const {
	return true;
}

// "a, b,,c" -> ["a", "b", "c"]
static PackedStringArray _split_list(const Variant &p_text) {
	PackedStringArray out;
	for (const String &part : String(p_text).split(",", false)) {
		const String item = part.strip_edges();
		if (!item.is_empty()) {
			out.push_back(item);
		}
	}
	return out;
}

static String _delimiter_text(int p_delimiter) {
	switch (p_delimiter) {
		case ResourceImporterCSV::DELIMITER_SEMICOLON:
			return ";";
		case ResourceImporterCSV::DELIMITER_TAB:
			return "\t";
		case ResourceImporterCSV::DELIMITER_PIPE:
			return "|";
		default:
			return ",";
	}
}

Error ResourceImporterCSV::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	const auto option = [&](const StringName &p_name, const Variant &p_default) {
		const HashMap<StringName, Variant>::ConstIterator it = p_options.find(p_name);
		return it ? it->value : p_default;
	};

	Ref<CSV> csv;
	csv.instantiate();
	csv->set_delimiter(_delimiter_text(option("delimiter", DELIMITER_COMMA)));
	csv->set_headers(option("headers", true));
	csv->set_trim_fields(option("trim_fields", false));
	csv->set_skip_empty_rows(option("skip_empty_rows", false));
	csv->set_row_length_mode(option("row_length_mode", DotCSVOptions::ROW_LENGTH_STRICT));
	csv->set_comment_prefixes(_split_list(option("comment_prefixes", "#,//")));
	csv->set_null_values(_split_list(option("null_values", "NULL,nil")));
	csv->set_true_values(_split_list(option("true_values", "yes,on,1")));
	csv->set_false_values(_split_list(option("false_values", "no,off,0")));

	ERR_FAIL_COND_V_MSG(csv->load_file(p_source_file) != OK, ERR_CANT_OPEN, vformat("Failed to load CSV from path '%s'.", p_source_file));

	const Error err = ResourceSaver::save(csv, p_save_path + ".res");
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Failed to save CSV to path '%s'.", p_save_path + ".res"));
	return OK;
}
