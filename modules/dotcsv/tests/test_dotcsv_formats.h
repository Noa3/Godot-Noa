/**************************************************************************/
/*  test_dotcsv_formats.h                                                 */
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

#include "../dotcsv.h"
#include "../resource_importer_csv.h"

#include "core/io/file_access.h"
#include "core/string/ustring.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

// File based and resource based paths of the delimiter-separated formats: the same rules as the string based
// tests, reached through files, the CSV resource and the asynchronous tasks.
namespace TestDotCSVFormats {

static String _file(const String &p_name) {
	return TestUtils::get_temp_path("dotcsv_formats_" + p_name);
}

static String _read(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	REQUIRE(f.is_valid());
	return f->get_as_text();
}

static PackedStringArray _row(std::initializer_list<const char *> p_fields) {
	PackedStringArray row;
	for (const char *field : p_fields) {
		row.push_back(String::utf8(field));
	}
	return row;
}

TEST_CASE("[DotCSVFormats] A file written with any delimiter reads back as the same rows") {
	Array rows;
	rows.push_back(_row({ "name", "note", "n" }));
	rows.push_back(_row({ "plain", "has, comma", "1" }));
	rows.push_back(_row({ "quote\"d", "two\nlines", "" }));
	rows.push_back(_row({ "tab\there", "semi;colon", "pipe|bar" }));
	rows.push_back(_row({ "gr\u00FC\u00DFe", "\u20AC", "\u65E5\u672C" }));

	for (const String delimiter : { String(","), String(";"), String("\t"), String("|"), String(":") }) {
		INFO("delimiter ", delimiter);
		const String path = _file("round.dsv");
		REQUIRE(DSVExporter::export_file(rows, path, delimiter));
		const Array back = DSVImporter::import_file(path, delimiter);
		REQUIRE(back.size() == rows.size());
		for (int i = 0; i < rows.size(); i++) {
			CHECK(PackedStringArray(back[i]) == PackedStringArray(rows[i]));
		}
		// the same text through the string functions
		CHECK(DSVExporter::export_string(rows, delimiter) == _read(path));
	}
}

TEST_CASE("[DotCSVFormats] Export quotes only the fields that need it") {
	Array rows;
	rows.push_back(_row({ "plain", "with space", "x" }));
	CHECK(DSVExporter::export_string(rows, ",").replace("\r\n", "\n") == "plain,with space,x\n");

	rows.clear();
	rows.push_back(_row({ "a,b", "say \"hi\"", "line\nbreak" }));
	CHECK(DSVExporter::export_string(rows, ",").replace("\r\n", "\n") == "\"a,b\",\"say \"\"hi\"\"\",\"line\nbreak\"\n");

	// a comma needs no quotes when the delimiter is something else
	rows.clear();
	rows.push_back(_row({ "a,b", "c;d" }));
	CHECK(DSVExporter::export_string(rows, ";").replace("\r\n", "\n") == "a,b;\"c;d\"\n");
}

TEST_CASE("[DotCSVFormats] Export and import refuse an unusable delimiter") {
	Array rows;
	rows.push_back(_row({ "a", "b" }));
	ERR_PRINT_OFF;
	CHECK(DSVExporter::export_string(rows, "").is_empty());
	CHECK(DSVExporter::export_string(rows, ",,").is_empty());
	CHECK_FALSE(DSVExporter::export_file(rows, _file("bad.dsv"), ""));
	CHECK(DSVImporter::import_string("a,b\n", "").is_empty());
	CHECK(DSVImporter::import_file(_file("does_not_exist.dsv"), ",").is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVFormats] Importer options apply to files as well") {
	Ref<FileAccess> f = FileAccess::open(_file("options.csv"), FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string("# comment\n a , b \n\n 1 , 2 \n");
	f.unref();

	Dictionary options;
	options["trim_fields"] = true;
	options["skip_empty_rows"] = true;
	PackedStringArray prefixes;
	prefixes.push_back("#");
	options["comment_prefixes"] = prefixes;
	const Array rows = DSVImporter::import_file(_file("options.csv"), ",", options);
	REQUIRE(rows.size() == 2);
	CHECK(PackedStringArray(rows[0]) == _row({ "a", "b" }));
	CHECK(PackedStringArray(rows[1]) == _row({ "1", "2" }));

	// without them every line is kept as written (rows of different widths need the jagged mode)
	Dictionary jagged;
	jagged["row_length_mode"] = DotCSVOptions::ROW_LENGTH_JAGGED;
	const Array raw = DSVImporter::import_file(_file("options.csv"), ",", jagged);
	CHECK(raw.size() == 4);
	CHECK(PackedStringArray(raw[1]) == _row({ " a ", " b " }));
}

TEST_CASE("[DotCSVFormats] The CSV resource uses its own parser properties") {
	Ref<CSV> csv;
	csv.instantiate();
	csv->set_delimiter(";");
	csv->set_headers(true);
	csv->set_trim_fields(true);
	csv->set_skip_empty_rows(true);
	PackedStringArray prefixes;
	prefixes.push_back("//");
	csv->set_comment_prefixes(prefixes);
	csv->set_row_length_mode(DotCSVOptions::ROW_LENGTH_PAD_SHORT);

	REQUIRE(csv->load_string("// skipped\nname ; qty\n\napple ; 3\npear\n") == OK);
	const Array rows = csv->get_rows();
	REQUIRE(rows.size() == 2);
	CHECK(Dictionary(rows[0])["name"] == Variant("apple"));
	CHECK(Dictionary(rows[0])["qty"] == Variant(int64_t(3)));
	CHECK(Dictionary(rows[1])["name"] == Variant("pear"));
	CHECK(Dictionary(rows[1]).has("qty"));

	const Dictionary options = csv->get_parser_options();
	CHECK((bool)options["trim_fields"]);
	CHECK((bool)options["skip_empty_rows"]);
}

TEST_CASE("[DotCSVFormats] The CSV resource turns custom words into values") {
	Ref<CSV> csv;
	csv.instantiate();
	PackedStringArray nulls;
	nulls.push_back("NA");
	csv->set_null_values(nulls);
	PackedStringArray yes;
	yes.push_back("oui");
	csv->set_true_values(yes);
	PackedStringArray no;
	no.push_back("non");
	csv->set_false_values(no);

	CHECK(csv->convert_to_variant("NA") == Variant());
	CHECK(csv->convert_to_variant("oui") == Variant(true));
	CHECK(csv->convert_to_variant("non") == Variant(false));
	CHECK(csv->convert_to_variant("12") == Variant(int64_t(12)));
	CHECK(csv->convert_to_variant("2.5") == Variant(2.5));
	CHECK(csv->convert_to_variant("text") == Variant("text"));
}

TEST_CASE("[DotCSVFormats] The CSV resource loads a file and saves text that loads again") {
	Ref<FileAccess> f = FileAccess::open(_file("resource.csv"), FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string("id,label\n1,one\n2,\"two, too\"\n");
	f.unref();

	Ref<CSV> csv;
	csv.instantiate();
	csv->set_headers(true);
	REQUIRE(csv->load_file(_file("resource.csv")) == OK);
	REQUIRE(csv->get_rows().size() == 2);
	CHECK(Dictionary(csv->get_rows()[1])["label"] == Variant("two, too"));

	Ref<CSV> again;
	again.instantiate();
	again->set_headers(true);
	REQUIRE(again->load_string(csv->save_to_string()) == OK);
	CHECK(again->get_rows() == csv->get_rows());
}

TEST_CASE("[DotCSVFormats] Async delimiter-separated tasks write and read rows") {
	Array rows;
	for (int i = 0; i < 200; i++) {
		rows.push_back(_row({ itos(i).utf8().get_data(), "a;b", "c" }));
	}
	Ref<CSVAsyncTask> save = CSVAsyncTask::save_dsv(_file("async.psv"), rows, "|");
	REQUIRE(save->start() == OK);
	save->wait_to_finish();
	CHECK(save->is_done());
	CHECK(save->get_error().is_empty());

	Ref<CSVAsyncTask> load = CSVAsyncTask::load_dsv(_file("async.psv"), "|");
	REQUIRE(load->start() == OK);
	load->wait_to_finish();
	CHECK(load->is_done());
	const Array back = load->get_rows();
	REQUIRE(back.size() == 200);
	CHECK(PackedStringArray(back[199]) == _row({ "199", "a;b", "c" }));

	// a file that is not there ends in an error, not in rows
	Ref<CSVAsyncTask> missing = CSVAsyncTask::load_dsv(_file("missing.psv"), "|");
	ERR_PRINT_OFF;
	missing->start();
	missing->wait_to_finish();
	ERR_PRINT_ON;
	CHECK_FALSE(missing->get_error().is_empty());
	CHECK(missing->get_rows().is_empty());
}

} // namespace TestDotCSVFormats
