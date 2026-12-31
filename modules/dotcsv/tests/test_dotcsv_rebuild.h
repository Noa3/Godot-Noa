/**************************************************************************/
/*  test_dotcsv_rebuild.h                                                 */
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

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/string/ustring.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

// Tests written with the rebuilt module: parser edge cases, value rules, bad input, and the classes around them.
namespace TestDotCSVRebuild {

static String _p(const String &p_name) {
	return TestUtils::get_temp_path("dotcsv_rebuild_" + p_name);
}

static void _write(const String &p_path, const String &p_text) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static Dictionary _opts(const String &p_key, const Variant &p_value) {
	Dictionary d;
	d[p_key] = p_value;
	return d;
}

// Each field of a line through parse_record.
static Array _parse(const String &p_line, const Dictionary &p_options = Dictionary()) {
	Array out;
	Array rows = DSVImporter::import_string(p_line, ",", Dictionary());
	if (rows.is_empty()) {
		return out;
	}
	for (const String &field : PackedStringArray(rows[0])) {
		out.push_back(CSVImporter::parse_record(field, p_options));
	}
	return out;
}

static int _chunk_rows = 0;
static int _chunk_calls = 0;
static void _count_chunk(const Array &p_rows, int p_index) {
	_chunk_rows += p_rows.size();
	_chunk_calls++;
}

// ---- parser ----

TEST_CASE("[DotCSVRebuild] Parser handles quotes, escapes and line endings") {
	Array rows = DSVImporter::import_string("a,\"b \"\"q\"\" c\",d\r\n\"x\ny\",,z\rlast,1,2");
	REQUIRE(rows.size() == 3);
	PackedStringArray r0 = rows[0];
	CHECK(r0[1] == "b \"q\" c");
	PackedStringArray r1 = rows[1];
	CHECK(r1[0] == "x\ny");
	CHECK(r1[1] == "");
	PackedStringArray r2 = rows[2];
	CHECK(r2[0] == "last");
	CHECK(r2[2] == "2");
}

TEST_CASE("[DotCSVRebuild] Parser keeps quotes that are not at the start of a field") {
	Array rows = DSVImporter::import_string("5\" pipe,ab\"cd,\"closed\"tail\n");
	REQUIRE(rows.size() == 1);
	PackedStringArray r = rows[0];
	CHECK(r[0] == "5\" pipe");
	CHECK(r[1] == "ab\"cd");
	CHECK(r[2] == "closedtail");
}

TEST_CASE("[DotCSVRebuild] Parser strips a byte order mark and reads other delimiters") {
	Array rows = DSVImporter::import_string(String::chr(0xFEFF) + "a;b\n1;2\n", ";");
	REQUIRE(rows.size() == 2);
	PackedStringArray r = rows[0];
	CHECK(r[0] == "a");
	Array tabs = DSVImporter::import_string("a\tb\n", "\t");
	REQUIRE(tabs.size() == 1);
	CHECK(PackedStringArray(tabs[0]).size() == 2);
}

TEST_CASE("[DotCSVRebuild] Parser rejects bad input without crashing") {
	ERR_PRINT_OFF;
	CHECK(DSVImporter::import_string("a,\"never closed\nb,c\n").is_empty());
	CHECK(DSVImporter::import_string("a,b\nc\n").is_empty()); // strict: width differs
	CHECK(DSVImporter::import_string("a,b\n", "").is_empty()); // no delimiter
	CHECK(DSVImporter::import_string("a,b\n", ",,").is_empty()); // two characters
	CHECK(DSVImporter::import_string("a,b\n", "\"").is_empty()); // quote as delimiter
	CHECK(DSVImporter::import_string("a,b\n", "\n").is_empty()); // line break as delimiter
	CHECK(DSVImporter::import_file(_p("missing.csv")).is_empty());
	ERR_PRINT_ON;
	CHECK(DSVImporter::import_string("").is_empty());
}

TEST_CASE("[DotCSVRebuild] Row length modes") {
	const String text = "a,b,c\n1,2\n1,2,3,4\n";
	Dictionary pad;
	pad["row_length_mode"] = DotCSVOptions::ROW_LENGTH_PAD_OR_TRUNCATE;
	Array rows = DSVImporter::import_string(text, ",", pad);
	REQUIRE(rows.size() == 3);
	CHECK(PackedStringArray(rows[1]).size() == 3);
	CHECK(PackedStringArray(rows[2]).size() == 3);
	CHECK(PackedStringArray(rows[1])[2] == "");

	Dictionary jagged;
	jagged["row_length_mode"] = DotCSVOptions::ROW_LENGTH_JAGGED;
	rows = DSVImporter::import_string(text, ",", jagged);
	REQUIRE(rows.size() == 3);
	CHECK(PackedStringArray(rows[1]).size() == 2);
	CHECK(PackedStringArray(rows[2]).size() == 4);

	Dictionary short_only;
	short_only["row_length_mode"] = DotCSVOptions::ROW_LENGTH_PAD_SHORT;
	ERR_PRINT_OFF;
	CHECK(DSVImporter::import_string(text, ",", short_only).is_empty()); // the long row is an error
	ERR_PRINT_ON;
	// An out-of-range mode is clamped instead of breaking.
	Dictionary silly;
	silly["row_length_mode"] = 99;
	CHECK(DSVImporter::import_string("a\nb\n", ",", silly).size() == 2);
}

TEST_CASE("[DotCSVRebuild] Comments, empty rows and trimming") {
	Dictionary o;
	o["trim_fields"] = true;
	o["skip_empty_rows"] = true;
	PackedStringArray prefixes;
	prefixes.push_back("#");
	prefixes.push_back("");
	o["comment_prefixes"] = prefixes; // the empty prefix must not turn every row into a comment
	Array rows = DSVImporter::import_string("# note\n a , b \n\n  \nc,d\n", ",", o);
	REQUIRE(rows.size() == 2);
	CHECK(PackedStringArray(rows[0])[0] == "a");
	CHECK(PackedStringArray(rows[0])[1] == "b");
	// Quoted fields keep their spaces.
	rows = DSVImporter::import_string("\" a \",b\n", ",", o);
	REQUIRE(rows.size() == 1);
	CHECK(PackedStringArray(rows[0])[0] == " a ");
}

// ---- values ----

TEST_CASE("[DotCSVRebuild] Numbers are read strictly") {
	Array a = _parse("42,-7,3.5,1e3,.5,12abc,1_000,5-,1e,0x10,+8");
	REQUIRE(a.size() == 11);
	CHECK(a[0].get_type() == Variant::INT);
	CHECK(int64_t(a[0]) == 42);
	CHECK(int64_t(a[1]) == -7);
	CHECK(a[2].get_type() == Variant::FLOAT);
	CHECK(double(a[3]) == doctest::Approx(1000.0));
	CHECK(a[4].get_type() == Variant::FLOAT);
	CHECK(a[5] == Variant("12abc"));
	CHECK(a[6] == Variant("1_000"));
	CHECK(a[7] == Variant("5-"));
	CHECK(a[8] == Variant("1e"));
	CHECK(a[9] == Variant("0x10"));
	CHECK(int64_t(a[10]) == 8);
}

TEST_CASE("[DotCSVRebuild] Huge integers become floats instead of wrapping") {
	Array a = _parse("99999999999999999999999,9223372036854775807");
	CHECK(a[0].get_type() == Variant::FLOAT);
	CHECK(a[1].get_type() == Variant::INT);
}

TEST_CASE("[DotCSVRebuild] Words, colours and containers") {
	Array a = _parse("true,False,null,nil,#ff0000,#abc,#12,#zzz");
	CHECK(a[0] == Variant(true));
	CHECK(a[1] == Variant(false));
	CHECK(a[2].get_type() == Variant::NIL);
	CHECK(a[3].get_type() == Variant::NIL);
	CHECK(a[4] == Variant(Color(1, 0, 0)));
	CHECK(a[5].get_type() == Variant::COLOR);
	CHECK(a[6] == Variant("#12"));
	CHECK(a[7] == Variant("#zzz")); // not a colour: stays text, no engine error
	CHECK(CSVImporter::parse_record("Vector2(1, 2)") == Variant(Vector2(1, 2)));
	Variant list = CSVImporter::parse_record("[1, 2, 3]");
	REQUIRE(list.get_type() == Variant::ARRAY);
	CHECK(Array(list).size() == 3);
	Variant dict = CSVImporter::parse_record("{\"k\": 1}");
	REQUIRE(dict.get_type() == Variant::DICTIONARY);
	CHECK(int64_t(Dictionary(dict)["k"]) == 1);
	CHECK(CSVImporter::parse_record("[1, 2").get_type() == Variant::STRING); // broken: stays text
	CHECK(CSVImporter::parse_record("{broken").get_type() == Variant::STRING);
}

TEST_CASE("[DotCSVRebuild] Texts that look like code are never evaluated") {
	Array a = _parse("Object(Node),Callable(1),RID(5)");
	CHECK(a[0].get_type() == Variant::STRING);
	CHECK(a[1].get_type() == Variant::STRING);
	CHECK(a[2].get_type() == Variant::STRING);
	// Containers must not smuggle an object in.
	CHECK(CSVImporter::parse_record("[Object(Node)]").get_type() == Variant::STRING);
	CHECK(CSVImporter::parse_record("{\"a\": Object(Node)}").get_type() == Variant::STRING);
}

TEST_CASE("[DotCSVRebuild] Custom null and boolean words replace the defaults") {
	Dictionary o;
	PackedStringArray nulls;
	nulls.push_back("N/A");
	o["null_values"] = nulls;
	PackedStringArray yes;
	yes.push_back("ja");
	o["true_values"] = yes;
	Array a = _parse("N/A,ja,nein,", o);
	CHECK(a[0].get_type() == Variant::NIL);
	CHECK(a[1] == Variant(true));
	CHECK(a[2] == Variant("nein"));
	CHECK(a[3] == Variant("")); // the empty text is no longer null: the list was replaced
}

TEST_CASE("[DotCSVRebuild] Columns that mix types are unified") {
	Array rows = CSVImporter::import_string("1,a\n2.5,b\n3,c\n");
	REQUIRE(rows.size() == 3);
	CHECK(Array(rows[0])[0].get_type() == Variant::FLOAT);
	CHECK(double(Array(rows[2])[0]) == doctest::Approx(3.0));
	rows = CSVImporter::import_string("1\nx\n3\n");
	CHECK(Array(rows[0])[0] == Variant("1")); // int + text: all text, as written
	CHECK(Array(rows[2])[0] == Variant("3"));
	rows = CSVImporter::import_string("1\n\n3\n", ",", true, _opts("skip_empty_rows", false));
	CHECK(rows.size() == 3);
	// Without unification each field stands alone.
	rows = CSVImporter::import_string("1\nx\n", ",", false);
	CHECK(Array(rows[0])[0].get_type() == Variant::INT);
}

TEST_CASE("[DotCSVRebuild] Headers give dictionaries and tolerate odd rows") {
	Dictionary jag;
	jag["row_length_mode"] = DotCSVOptions::ROW_LENGTH_JAGGED;
	Array rows = CSVImporter::import_string_with_headers("a,b,a\n1,2,3\n4\n5,6,7,8\n", ",", true, jag);
	REQUIRE(rows.size() == 3);
	Dictionary r0 = rows[0];
	CHECK(int64_t(r0["a"]) == 3); // the last duplicate wins
	CHECK(int64_t(r0["b"]) == 2);
	Dictionary r1 = rows[1];
	CHECK(r1.has("a"));
	CHECK(!r1.has("b")); // a short row has no value for it
	Dictionary r2 = rows[2];
	CHECK(r2.size() == 2); // extra fields are dropped
}

// ---- export ----

TEST_CASE("[DotCSVRebuild] Export quotes what needs it and reads back the same") {
	Array rows;
	Array r;
	r.push_back("plain");
	r.push_back("with,comma");
	r.push_back("with \"quote\"");
	r.push_back("line\nbreak");
	r.push_back(Variant());
	r.push_back(true);
	r.push_back(4);
	r.push_back(2.5);
	rows.push_back(r);
	const String text = CSVExporter::export_string(rows);
	CHECK(text.ends_with("\r\n"));
	Array back = DSVImporter::import_string(text);
	REQUIRE(back.size() == 1);
	PackedStringArray f = back[0];
	REQUIRE(f.size() == 8);
	CHECK(f[1] == "with,comma");
	CHECK(f[2] == "with \"quote\"");
	CHECK(f[3] == "line\nbreak");
	CHECK(f[4] == "");
	CHECK(f[5] == "true");
	CHECK(f[6] == "4");
	CHECK(f[7] == "2.5");
}

TEST_CASE("[DotCSVRebuild] Export of numbers and colours") {
	CHECK(CSVExporter::stringify(Variant(std::numeric_limits<double>::infinity())) == "inf");
	CHECK(CSVExporter::stringify(Variant(-std::numeric_limits<double>::infinity())) == "-inf");
	CHECK(CSVExporter::stringify(Variant(std::numeric_limits<double>::quiet_NaN())) == "nan");
	CHECK(CSVExporter::stringify(Variant(Color(1, 0, 0)), true) == "#ff0000");
	CHECK(CSVExporter::stringify(Variant(Color(1, 0, 0, 0.5)), true, true).length() == 9);
	// Those words come back as numbers.
	Array a = _parse("inf,-inf,nan");
	CHECK(Math::is_inf(double(a[0])));
	CHECK(double(a[1]) < 0.0);
	CHECK(Math::is_nan(double(a[2])));
}

TEST_CASE("[DotCSVRebuild] Export with headers uses all keys and pads short rows") {
	Array rows;
	Dictionary a;
	a["x"] = 1;
	Dictionary b;
	b["y"] = 2;
	b["x"] = 3;
	rows.push_back(a);
	rows.push_back(b);
	const String text = CSVExporter::export_string_with_headers(rows);
	Array back = DSVImporter::import_string(text);
	REQUIRE(back.size() == 3);
	CHECK(PackedStringArray(back[0])[0] == "x");
	CHECK(PackedStringArray(back[0])[1] == "y");
	CHECK(PackedStringArray(back[1])[1] == ""); // no value for y
	CHECK(PackedStringArray(back[2])[0] == "3");
	// Nothing to export is an empty text, not a crash.
	CHECK(CSVExporter::export_string_with_headers(Array()).is_empty());
	CHECK(CSVExporter::export_string(Array()).is_empty());
}

TEST_CASE("[DotCSVRebuild] Export refuses a bad delimiter and an unwritable path") {
	Array rows;
	rows.push_back(Array());
	ERR_PRINT_OFF;
	CHECK(CSVExporter::export_string(rows, "ab").is_empty());
	CHECK(!CSVExporter::export_file(rows, _p("no_such_dir/x.csv")));
	CHECK(!DSVExporter::export_file(rows, _p("no_such_dir/x.csv")));
	ERR_PRINT_ON;
}

// ---- streaming ----

TEST_CASE("[DotCSVRebuild] Readers handle files larger than one block") {
	String text = "id,name\n";
	const int count = 30000; // well over 64 KiB
	for (int i = 0; i < count; i++) {
		text += itos(i) + ",name " + itos(i) + "\n";
	}
	_write(_p("big.csv"), text);
	Ref<CSVReader> reader;
	reader.instantiate();
	REQUIRE(reader->open(_p("big.csv"), ",", true) == OK);
	CHECK(reader->get_header_names().size() == 2);
	CHECK(reader->get_header_names()[1] == "name");
	int seen = 0;
	while (!reader->is_eof()) {
		Variant row = reader->read_row();
		if (row.get_type() == Variant::NIL) {
			break;
		}
		Dictionary d = row;
		CHECK(int64_t(d["id"]) == seen);
		seen++;
	}
	CHECK(seen == count);
	CHECK(reader->get_error() == OK);
	reader->close();
	CHECK(reader->read_row().get_type() == Variant::NIL);
}

TEST_CASE("[DotCSVRebuild] Multi-byte text across block borders survives") {
	String text;
	for (int i = 0; i < 40000; i++) {
		text += String::chr(0x00E4) + String::chr(0x20AC) + String::chr(0x1F600) + "\n";
	}
	_write(_p("utf8.csv"), text);
	Array rows = DSVImporter::import_file(_p("utf8.csv"));
	REQUIRE(rows.size() == 40000);
	CHECK(PackedStringArray(rows[0])[0] == String::chr(0x00E4) + String::chr(0x20AC) + String::chr(0x1F600));
	CHECK(PackedStringArray(rows[39999])[0].length() == 3);
}

TEST_CASE("[DotCSVRebuild] Reader reports a broken file and stops") {
	_write(_p("bad.csv"), "a,b\n\"open,1\n");
	Ref<DSVReader> reader;
	reader.instantiate();
	REQUIRE(reader->open(_p("bad.csv")) == OK);
	CHECK(PackedStringArray(reader->read_row()).size() == 2);
	ERR_PRINT_OFF;
	CHECK(reader->read_row().is_empty());
	ERR_PRINT_ON;
	CHECK(reader->get_error() != OK);
	CHECK(reader->read_row().is_empty());
	ERR_PRINT_OFF;
	CHECK(reader->open(_p("missing_reader.csv")) != OK);
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVRebuild] Writers append and write the header once") {
	DirAccess::remove_absolute(_p("w.csv"));
	Dictionary row;
	row["a"] = 1;
	row["b"] = "x,y";
	{
		Ref<CSVWriter> w;
		w.instantiate();
		w->set_headers(true);
		REQUIRE(w->open(_p("w.csv")) == OK);
		CHECK(w->write_row(row));
		w->close();
	}
	{
		Ref<CSVWriter> w;
		w.instantiate();
		w->set_headers(true);
		REQUIRE(w->open(_p("w.csv"), ",", true) == OK);
		CHECK(w->write_row(row));
		w->close();
	}
	Array rows = CSVImporter::import_with_headers(_p("w.csv"));
	REQUIRE(rows.size() == 2);
	CHECK(String(Dictionary(rows[1])["b"]) == "x,y");

	Ref<DSVWriter> d;
	d.instantiate();
	ERR_PRINT_OFF;
	CHECK(d->open(_p("w.csv"), "ab") == ERR_INVALID_PARAMETER);
	ERR_PRINT_ON;
	ERR_PRINT_OFF;
	CHECK(!d->write_row(PackedStringArray())); // not open
	ERR_PRINT_ON;
}

// ---- dialect ----

TEST_CASE("[DotCSVRebuild] Dialect profiles and sniffing") {
	Ref<CSVDialect> tsv = CSVDialect::from_profile("tsv");
	CHECK(tsv->get_delimiter() == "\t");
	Ref<CSVDialect> unknown = CSVDialect::from_profile("does not exist");
	CHECK(unknown->get_delimiter() == ",");
	Ref<CSVDialect> excel = CSVDialect::from_profile("excel");
	CHECK(excel->get_headers());

	Ref<CSVDialect> s = CSVDialect::sniff("name;score\nann;3\nbob;4\n");
	REQUIRE(s.is_valid());
	CHECK(s->get_delimiter() == ";");
	CHECK(s->get_headers());
	s = CSVDialect::sniff("a|b|c\n1|2|3\n");
	CHECK(s->get_delimiter() == "|");
	s = CSVDialect::sniff("");
	CHECK(s.is_valid()); // nothing to learn from: the default
	CHECK(s->get_delimiter() == ",");
	Ref<CSVDialect> round = CSVDialect::from_dictionary(s->to_dictionary());
	CHECK(round->get_delimiter() == s->get_delimiter());
}

// ---- table ----

static Ref<CSVTable> _people() {
	Array rows;
	const char *names[] = { "ann", "bob", "cy", "dee" };
	const int ages[] = { 30, 25, 30, 41 };
	for (int i = 0; i < 4; i++) {
		Dictionary d;
		d["name"] = names[i];
		d["age"] = ages[i];
		d["team"] = i % 2 == 0 ? Variant("red") : Variant("blue");
		rows.push_back(d);
	}
	return CSVTable::from_rows(rows);
}

TEST_CASE("[DotCSVRebuild] Table filters are type strict") {
	Ref<CSVTable> t = _people();
	CHECK(t->where_equals("age", 30)->row_count() == 2);
	CHECK(t->where_equals("age", 30.0)->row_count() == 0);
	CHECK(t->where_equals("age", "30")->row_count() == 0);
	CHECK(t->where_equals("nothing", Variant())->row_count() == 0);
	Array in;
	in.push_back(25);
	in.push_back(41);
	CHECK(t->where_in("age", in)->row_count() == 2);
}

TEST_CASE("[DotCSVRebuild] Table sorting is stable and puts missing values first") {
	Array rows;
	for (int i = 0; i < 5; i++) {
		Dictionary d;
		d["i"] = i;
		if (i != 2) {
			d["k"] = i % 2 == 0 ? Variant(1) : Variant(2);
		}
		rows.push_back(d);
	}
	Dictionary text;
	text["i"] = 9;
	text["k"] = "abc";
	rows.push_back(text);
	Ref<CSVTable> sorted = CSVTable::from_rows(rows)->sort_by("k");
	Array out = sorted->get_rows();
	CHECK(int64_t(Dictionary(out[0])["i"]) == 2); // missing first
	CHECK(int64_t(Dictionary(out[1])["i"]) == 0); // equal keys keep their order
	CHECK(int64_t(Dictionary(out[2])["i"]) == 4);
	CHECK(int64_t(Dictionary(out[5])["i"]) == 9); // text last
	Array desc = CSVTable::from_rows(rows)->sort_by("k", false)->get_rows();
	CHECK(int64_t(Dictionary(desc[0])["i"]) == 9);
	CHECK(int64_t(Dictionary(desc[5])["i"]) == 2);
	// An empty table and an unknown column are fine.
	CHECK(CSVTable::from_rows(Array())->sort_by("x")->row_count() == 0);
	CHECK(sorted->sort_by("unknown")->row_count() == 6);
}

TEST_CASE("[DotCSVRebuild] Table limit, distinct and columns") {
	Ref<CSVTable> t = _people();
	CHECK(t->limit(2, 1)->row_count() == 2);
	CHECK(t->limit(10, 3)->row_count() == 1);
	CHECK(t->limit(0)->row_count() == 0);
	ERR_PRINT_OFF;
	CHECK(t->limit(-1).is_null());
	CHECK(t->limit(1, -1).is_null());
	ERR_PRINT_ON;
	PackedStringArray cols;
	cols.push_back("age");
	CHECK(t->distinct(cols)->row_count() == 3);
	CHECK(t->distinct()->row_count() == 4);
	PackedStringArray pick;
	pick.push_back("team");
	pick.push_back("missing");
	pick.push_back("name");
	Array first = t->select_columns(pick)->get_rows();
	CHECK(Dictionary(first[0]).size() == 2);
	CHECK(Dictionary(first[0]).keys()[0] == Variant("team"));
	PackedStringArray drop;
	drop.push_back("team");
	CHECK(!Dictionary(t->drop_columns(drop)->get_rows()[0]).has("team"));
	CHECK(t->column_names().size() == 3);
}

TEST_CASE("[DotCSVRebuild] Renames happen at once and never overwrite") {
	Array rows;
	Dictionary d;
	d["a"] = 1;
	d["b"] = 2;
	rows.push_back(d);
	Dictionary map;
	map["a"] = "b";
	map["b"] = "a";
	Dictionary swapped = CSVTable::from_rows(rows)->rename_columns(map)->get_rows()[0];
	CHECK(int64_t(swapped["a"]) == 2);
	CHECK(int64_t(swapped["b"]) == 1);
	Dictionary onto;
	onto["a"] = "c";
	onto["c"] = "b"; // c does not exist, so nothing happens to b
	Dictionary result = CSVTable::from_rows(rows)->rename_columns(onto)->get_rows()[0];
	CHECK(int64_t(result["c"]) == 1);
	CHECK(int64_t(result["b"]) == 2);
	Dictionary clash;
	clash["a"] = "b";
	Dictionary kept = CSVTable::from_rows(rows)->rename_columns(clash)->get_rows()[0];
	CHECK(int64_t(kept["b"]) == 2); // the existing column is kept
}

TEST_CASE("[DotCSVRebuild] Table joins keep left order and name clashes") {
	Array l;
	for (int i = 0; i < 3; i++) {
		Dictionary d;
		d["id"] = i;
		d["v"] = "L" + itos(i);
		l.push_back(d);
	}
	Array r;
	for (int i = 0; i < 2; i++) {
		Dictionary d;
		d["rid"] = 1;
		d["v"] = "R" + itos(i);
		r.push_back(d);
	}
	Ref<CSVTable> left = CSVTable::from_rows(l);
	Ref<CSVTable> right = CSVTable::from_rows(r);
	Array inner = left->inner_join(right, "id", "rid")->get_rows();
	REQUIRE(inner.size() == 2);
	CHECK(String(Dictionary(inner[0])["v"]) == "L1");
	CHECK(String(Dictionary(inner[0])["right.v"]) == "R0");
	CHECK(String(Dictionary(inner[1])["right.v"]) == "R1");
	CHECK(left->left_join(right, "id", "rid")->row_count() == 4);
	CHECK(left->inner_join(right, "nope", "rid")->row_count() == 0);
	ERR_PRINT_OFF;
	CHECK(left->inner_join(Ref<CSVTable>(), "id", "rid").is_null());
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVRebuild] Table callables") {
	Ref<CSVTable> t = _people();
	ERR_PRINT_OFF;
	CHECK(t->filter_rows(Callable()).is_null());
	CHECK(t->map_rows(Callable()).is_null());
	ERR_PRINT_ON;
	Ref<CSVTable> numbered = t->with_column("n", 7);
	CHECK(int64_t(Dictionary(numbered->get_rows()[3])["n"]) == 7);
	// A table keeps its own copy of the rows.
	Array rows = t->get_rows();
	Dictionary first = rows[0];
	first["name"] = "changed";
	CHECK(String(Dictionary(t->get_rows()[0])["name"]) == "ann");
}

TEST_CASE("[DotCSVRebuild] Index looks up rows and reports duplicates") {
	Ref<CSVTable> t = _people();
	Ref<CSVIndex> by_age = t->build_index("age", true);
	CHECK(by_age->has(30));
	CHECK(!by_age->has("30"));
	CHECK(by_age->get_all(30).size() == 2);
	CHECK(String(Dictionary(by_age->get_row(30))["name"]) == "ann");
	CHECK(by_age->get_row(99).get_type() == Variant::NIL);
	CHECK(by_age->duplicate_keys().size() == 1);
	CHECK(by_age->get_column() == StringName("age"));
	Ref<CSVIndex> loose = t->build_index("age", false);
	CHECK(loose->duplicate_keys().is_empty());
}

TEST_CASE("[DotCSVRebuild] Table groups by text of the value") {
	Dictionary g = _people()->group_by("team");
	CHECK(g.size() == 2);
	CHECK(Array(g["red"]).size() == 2);
	Dictionary missing = _people()->group_by("nothing");
	CHECK(missing.size() == 1);
	CHECK(missing.has(""));
}

// ---- row model ----

TEST_CASE("[DotCSVRebuild] Row model casts, keeps unfit values and fills defaults") {
	Dictionary schema;
	Dictionary i;
	i["type"] = "int";
	i["required"] = true;
	schema["n"] = i;
	Dictionary f;
	f["type"] = "FLOAT";
	schema["x"] = f;
	Dictionary b;
	b["type"] = "bool";
	schema["ok"] = b;
	Dictionary s;
	s["type"] = "string";
	schema["s"] = s;
	Dictionary c;
	c["type"] = "color";
	schema["c"] = c;
	Dictionary dflt;
	dflt["type"] = "int";
	dflt["default"] = 5;
	schema["d"] = dflt;
	Dictionary any;
	any["type"] = "nonsense";
	schema["v"] = any;
	Ref<CSVRowModel> model = CSVRowModel::from_schema(schema);

	Dictionary raw;
	raw["n"] = "12";
	raw["x"] = "2.5";
	raw["ok"] = "YES";
	raw["s"] = "007";
	raw["c"] = "#ff0000";
	raw["v"] = "1";
	raw["extra"] = "dropped";
	Dictionary out = model->cast_row(raw);
	CHECK(out["n"] == Variant(int64_t(12)));
	CHECK(double(out["x"]) == doctest::Approx(2.5));
	CHECK(out["ok"] == Variant(true));
	CHECK(out["s"] == Variant("007")); // text stays as written
	CHECK(out["c"] == Variant(Color(1, 0, 0)));
	CHECK(out["d"] == Variant(int64_t(5)));
	CHECK(out["v"] == Variant("1"));
	CHECK(!out.has("extra"));

	Dictionary bad;
	bad["n"] = "twelve";
	bad["ok"] = "maybe";
	Dictionary cast = model->cast_row(bad);
	CHECK(cast["n"] == Variant("twelve")); // kept
	CHECK(cast["ok"] == Variant("maybe"));
	CHECK(model->cast_row(Variant()).has("d")); // not a row: defaults only
	CHECK(model->get_field_names()[0] == "n");
}

TEST_CASE("[DotCSVRebuild] Row model validation names every problem") {
	Dictionary schema;
	Dictionary i;
	i["type"] = "int";
	i["required"] = true;
	schema["n"] = i;
	Dictionary e;
	e["type"] = "string";
	Array allowed;
	allowed.push_back("a");
	allowed.push_back("b");
	e["enum"] = allowed;
	schema["kind"] = e;
	Ref<CSVRowModel> model = CSVRowModel::from_schema(schema);

	Dictionary row;
	row["n"] = "x";
	row["kind"] = "z";
	Dictionary report = model->validate_row(row);
	CHECK(!bool(report["ok"]));
	CHECK(Array(report["errors"]).size() == 2);
	CHECK(String(Dictionary(Array(report["errors"])[0])["message"]) == "Value cannot be converted to int.");
	CHECK(String(Dictionary(Array(report["errors"])[1])["message"]) == "Value is not in enum.");

	Dictionary missing = model->validate_row(Dictionary());
	CHECK(String(Dictionary(Array(missing["errors"])[0])["message"]) == "Missing required field.");
	Dictionary fine;
	fine["n"] = 3;
	fine["kind"] = "a";
	CHECK(bool(model->validate_row(fine)["ok"]));
	Array many = model->validate_rows(Array({ fine, row }));
	CHECK(int(Dictionary(many[1])["index"]) == 1);
}

TEST_CASE("[DotCSVRebuild] Row model inference and schema files") {
	Array rows;
	for (int k = 0; k < 3; k++) {
		Dictionary d;
		d["i"] = k;
		d["f"] = k % 2 == 0 ? Variant(1) : Variant(1.5);
		d["t"] = "x" + itos(k);
		d["opt"] = k == 1 ? Variant("") : Variant(k);
		d["flag"] = true;
		rows.push_back(d);
	}
	Ref<CSVRowModel> model = CSVRowModel::infer_from_rows(rows);
	Dictionary schema = model->get_schema();
	CHECK(String(Dictionary(schema["i"])["type"]) == "int");
	CHECK(String(Dictionary(schema["f"])["type"]) == "float");
	CHECK(String(Dictionary(schema["t"])["type"]) == "string");
	CHECK(String(Dictionary(schema["flag"])["type"]) == "bool");
	CHECK(bool(Dictionary(schema["i"])["required"]));
	CHECK(!bool(Dictionary(schema["opt"])["required"])); // an empty value counts as missing

	CHECK(model->save_schema(_p("schema.txt")) == OK);
	Ref<CSVRowModel> loaded = CSVRowModel::from_file(_p("schema.txt"));
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_field_names() == model->get_field_names());

	_write(_p("notschema.txt"), "not a schema at all");
	ERR_PRINT_OFF;
	CHECK(CSVRowModel::from_file(_p("notschema.txt")).is_null());
	CHECK(CSVRowModel::from_file(_p("nofile.txt")).is_null());
	CHECK(model->load_schema(_p("nofile.txt")) == ERR_FILE_NOT_FOUND);
	CHECK(CSVRowModel::infer_from_table(Ref<CSVTable>()).is_null());
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVRebuild] Row model serializes without repeating defaults") {
	Dictionary schema;
	Dictionary a;
	a["type"] = "int";
	a["default"] = 1;
	schema["a"] = a;
	Dictionary b;
	b["type"] = "string";
	schema["b"] = b;
	Ref<CSVRowModel> model = CSVRowModel::from_schema(schema);
	Dictionary row;
	row["b"] = "x";
	CHECK(!model->serialize_row(row, false).has("a"));
	CHECK(model->serialize_row(row, true).has("a"));
	Array positional;
	positional.push_back("5");
	positional.push_back("t");
	Dictionary cast = model->cast_row(positional);
	CHECK(cast["a"] == Variant(int64_t(5)));
	CHECK(cast["b"] == Variant("t"));
}

// ---- chunks and async ----

TEST_CASE("[DotCSVRebuild] Chunk processor works through a file in pieces") {
	String text = "v\n";
	for (int i = 0; i < 25; i++) {
		text += itos(i) + "\n";
	}
	_write(_p("chunk.csv"), text);
	Ref<CSVDialect> dialect = CSVDialect::from_profile("excel");
	_chunk_rows = 0;
	_chunk_calls = 0;
	CHECK(CSVChunkProcessor::process_file(_p("chunk.csv"), callable_mp_static(&_count_chunk), 10, dialect) == OK);
	CHECK(_chunk_rows == 25);
	CHECK(_chunk_calls == 3);
	CHECK(CSVChunkProcessor::count_rows(_p("chunk.csv"), dialect) == 25);
	CHECK(CSVChunkProcessor::sample_file(_p("chunk.csv"), 2, dialect).size() == 2);
	ERR_PRINT_OFF;
	CHECK(CSVChunkProcessor::process_file(_p("chunk.csv"), callable_mp_static(&_count_chunk), 0, dialect) == ERR_INVALID_PARAMETER);
	CHECK(CSVChunkProcessor::process_file(_p("chunk.csv"), Callable(), 5, dialect) == ERR_INVALID_PARAMETER);
	CHECK(CSVChunkProcessor::process_file(_p("nofile.csv"), callable_mp_static(&_count_chunk), 5, dialect) == ERR_FILE_NOT_FOUND);
	CHECK(CSVChunkProcessor::sample_file(_p("chunk.csv"), -1).is_empty());
	CHECK(CSVChunkProcessor::split_file(_p("chunk.csv"), _p("parts"), 0).is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVRebuild] Chunk processor splits and merges with one header") {
	Ref<CSVDialect> dialect = CSVDialect::from_profile("excel");
	PackedStringArray parts = CSVChunkProcessor::split_file(_p("chunk.csv"), _p("parts") + "/deep", 10, dialect, true);
	REQUIRE(parts.size() == 3);
	CHECK(parts[0].ends_with("dotcsv_rebuild_chunk_part_000.csv"));
	CHECK(CSVChunkProcessor::count_rows(parts[2], dialect) == 5);
	CHECK(CSVChunkProcessor::merge_files(parts, _p("merged.csv"), dialect, true) == OK);
	CHECK(CSVChunkProcessor::count_rows(_p("merged.csv"), dialect) == 25);
	Array head = DSVImporter::import_file(_p("merged.csv"));
	CHECK(head.size() == 26); // one header row, not three
	ERR_PRINT_OFF;
	CHECK(CSVChunkProcessor::merge_files(PackedStringArray(), _p("merged.csv"), dialect) == ERR_INVALID_PARAMETER);
	PackedStringArray gone;
	gone.push_back(_p("nofile.csv"));
	CHECK(CSVChunkProcessor::merge_files(gone, _p("merged2.csv"), dialect) != OK);
	ERR_PRINT_ON;
}

TEST_CASE("[DotCSVRebuild] Async task loads, saves and can run again") {
	Array rows;
	for (int i = 0; i < 1000; i++) {
		Dictionary d;
		d["id"] = i;
		d["s"] = "row " + itos(i);
		rows.push_back(d);
	}
	Ref<CSVAsyncTask> save = CSVAsyncTask::save_csv(_p("async.csv"), rows, ",", true);
	CHECK(save->get_progress() == 0.0);
	REQUIRE(save->start() == OK);
	save->wait_to_finish();
	CHECK(save->is_done());
	CHECK(save->get_error().is_empty());
	CHECK(save->get_progress() == 1.0);

	Ref<CSVAsyncTask> load = CSVAsyncTask::load_csv(_p("async.csv"), ",", true);
	REQUIRE(load->start() == OK);
	load->wait_to_finish();
	CHECK(load->get_rows().size() == 1000);
	CHECK(load->get_table()->row_count() == 1000);
	// A second run starts afresh.
	REQUIRE(load->start() == OK);
	load->wait_to_finish();
	CHECK(load->get_rows().size() == 1000);
	// wait_to_finish without start is harmless.
	Ref<CSVAsyncTask> idle = CSVAsyncTask::load_dsv(_p("async.csv"));
	idle->wait_to_finish();
	CHECK(!idle->is_done());
}

TEST_CASE("[DotCSVRebuild] Async task failure and cancel") {
	Ref<CSVAsyncTask> missing = CSVAsyncTask::load_csv(_p("nofile.csv"));
	REQUIRE(missing->start() == OK);
	missing->wait_to_finish();
	CHECK(missing->is_done());
	CHECK(!missing->is_cancelled());
	CHECK(!missing->get_error().is_empty());

	Ref<CSVAsyncTask> bad_delimiter = CSVAsyncTask::load_dsv(_p("async.csv"), "::");
	REQUIRE(bad_delimiter->start() == OK);
	bad_delimiter->wait_to_finish();
	CHECK(!bad_delimiter->get_error().is_empty());

	Ref<CSVAsyncTask> unwritable = CSVAsyncTask::save_dsv(_p("no_such_dir/x.csv"), Array());
	REQUIRE(unwritable->start() == OK);
	unwritable->wait_to_finish();
	CHECK(unwritable->get_error().begins_with("Unable to open CSV file for writing"));

	Ref<CSVAsyncTask> cancelled = CSVAsyncTask::load_dsv(_p("async.csv"));
	cancelled->cancel();
	REQUIRE(cancelled->start() == OK);
	cancelled->wait_to_finish();
	CHECK(cancelled->is_cancelled());
	CHECK(cancelled->get_error().is_empty());
	CHECK(cancelled->get_rows().is_empty());
	// A task that is freed while it runs must not crash.
	{
		Ref<CSVAsyncTask> dropped = CSVAsyncTask::load_dsv(_p("big.csv"));
		CHECK(dropped->start() == OK);
	}
}

// ---- CSV resource ----

TEST_CASE("[DotCSVRebuild] CSV resource round trip and bad input") {
	Ref<CSV> csv;
	csv.instantiate();
	csv->set_headers(true);
	CHECK(csv->load_string("a,b\n1,x\n2,y\n") == OK);
	CHECK(csv->get_rows().size() == 2);
	const String saved = csv->save_to_string();
	Ref<CSV> again;
	again.instantiate();
	again->set_headers(true);
	CHECK(again->load_string(saved) == OK);
	CHECK(again->get_rows().size() == 2);
	ERR_PRINT_OFF;
	CHECK(again->load_string("a,b\n1\n") == ERR_PARSE_ERROR);
	CHECK(again->load_file(_p("nofile.csv")) != OK);
	ERR_PRINT_ON;
	Ref<CSV> plain;
	plain.instantiate();
	CHECK(plain->load_string("5,6\n") == OK);
	CHECK(Dictionary(plain->get_rows()[0]).has(0)); // numbered columns
	CHECK(plain->convert_to_variant("42") == Variant(int64_t(42)));
}

TEST_CASE("[DotCSVRebuild] Editor importer saves a CSV resource") {
	Ref<ResourceImporterCSV> importer;
	importer.instantiate();
	CHECK(importer->get_importer_name() == "dotcsv");
	CHECK(importer->get_resource_type() == "CSV");
	CHECK(importer->get_save_extension() == "res");
	List<String> extensions;
	importer->get_recognized_extensions(&extensions);
	CHECK(extensions.size() == 3);
	List<ResourceImporter::ImportOption> options;
	importer->get_import_options("", &options);
	CHECK(options.size() == 9);

	_write(_p("import_source.psv"), "# comment\nname|score\nann|NULL\nbob|yes\n");
	HashMap<StringName, Variant> chosen;
	chosen["delimiter"] = ResourceImporterCSV::DELIMITER_PIPE;
	chosen["headers"] = true;
	chosen["comment_prefixes"] = "#,//";
	chosen["null_values"] = "NULL,nil";
	chosen["true_values"] = "yes,on,1";
	CHECK(importer->import(ResourceUID::INVALID_ID, _p("import_source.psv"), _p("imported"), chosen, nullptr) == OK);
	Ref<CSV> loaded = ResourceLoader::load(_p("imported.res"));
	REQUIRE(loaded.is_valid());
	REQUIRE(loaded->get_rows().size() == 2);
	CHECK(Dictionary(loaded->get_rows()[0])["score"].get_type() == Variant::NIL);
	CHECK(Dictionary(loaded->get_rows()[1])["score"] == Variant(true));

	ERR_PRINT_OFF;
	CHECK(importer->import(ResourceUID::INVALID_ID, _p("import_missing.csv"), _p("imported2"), chosen, nullptr) != OK);
	ERR_PRINT_ON;
}

} // namespace TestDotCSVRebuild
