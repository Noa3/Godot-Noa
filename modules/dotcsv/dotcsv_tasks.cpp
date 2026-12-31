/**************************************************************************/
/*  dotcsv_tasks.cpp                                                      */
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

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"

namespace {

Ref<CSVDialect> _dialect_or_default(const Ref<CSVDialect> &p_dialect) {
	if (p_dialect.is_valid()) {
		return p_dialect;
	}
	return CSVDialect::from_profile("csv");
}

// Opens a file with the dialect's delimiter and options. The reader gives raw rows; the caller converts.
Error _open_reader(Ref<DSVReader> &r_reader, const String &p_path, const Ref<CSVDialect> &p_dialect) {
	r_reader.instantiate();
	return r_reader->open(p_path, p_dialect->get_delimiter(), p_dialect->get_options());
}

Variant _typed_row(const PackedStringArray &p_row, const PackedStringArray &p_names, const Ref<CSVDialect> &p_dialect) {
	Vector<PackedStringArray> rows;
	rows.push_back(p_row);
	const bool headers = p_dialect->get_headers();
	Array converted;
	if (headers) {
		Vector<PackedStringArray> with_names;
		with_names.push_back(p_names);
		with_names.push_back(p_row);
		converted = DotCSVValue::convert_rows(with_names, true, false, DotCSVValueOptions::from_dictionary(p_dialect->get_options()));
	} else {
		converted = DotCSVValue::convert_rows(rows, false, false, DotCSVValueOptions::from_dictionary(p_dialect->get_options()));
	}
	return converted.is_empty() ? Variant() : converted[0];
}

} // namespace

// ---- CSVChunkProcessor ----

Error CSVChunkProcessor::process_file(const String &p_path, const Callable &p_callable, int p_chunk_size, const Ref<CSVDialect> &p_dialect) {
	ERR_FAIL_COND_V_MSG(!p_callable.is_valid(), ERR_INVALID_PARAMETER, "process_file requires a valid Callable.");
	ERR_FAIL_COND_V_MSG(p_chunk_size <= 0, ERR_INVALID_PARAMETER, "chunk_size must be more than zero.");
	const Ref<CSVDialect> dialect = _dialect_or_default(p_dialect);
	Ref<DSVReader> reader;
	Error err = _open_reader(reader, p_path, dialect);
	if (err != OK) {
		ERR_PRINT(vformat("Cannot open '%s'.", p_path));
		return err;
	}
	PackedStringArray names;
	if (dialect->get_headers()) {
		names = reader->read_row();
	}
	Array chunk;
	int index = 0;
	while (true) {
		const PackedStringArray row = reader->read_row();
		if (row.is_empty()) {
			break;
		}
		chunk.push_back(dialect->get_cast_fields() ? _typed_row(row, names, dialect) : Variant(row));
		if (chunk.size() == p_chunk_size) {
			p_callable.call(chunk, index++);
			chunk = Array();
		}
	}
	if (!chunk.is_empty()) {
		p_callable.call(chunk, index++);
	}
	return reader->get_error();
}

Array CSVChunkProcessor::sample_file(const String &p_path, int p_count, const Ref<CSVDialect> &p_dialect) {
	Array rows;
	ERR_FAIL_COND_V_MSG(p_count < 0, rows, "count must be zero or more.");
	const Ref<CSVDialect> dialect = _dialect_or_default(p_dialect);
	Ref<DSVReader> reader;
	if (_open_reader(reader, p_path, dialect) != OK) {
		ERR_PRINT(vformat("Cannot open '%s'.", p_path));
		return rows;
	}
	PackedStringArray names;
	if (dialect->get_headers()) {
		names = reader->read_row();
	}
	while (rows.size() < p_count) {
		const PackedStringArray row = reader->read_row();
		if (row.is_empty()) {
			break;
		}
		rows.push_back(_typed_row(row, names, dialect));
	}
	return rows;
}

int CSVChunkProcessor::count_rows(const String &p_path, const Ref<CSVDialect> &p_dialect) {
	const Ref<CSVDialect> dialect = _dialect_or_default(p_dialect);
	Ref<DSVReader> reader;
	if (_open_reader(reader, p_path, dialect) != OK) {
		ERR_PRINT(vformat("Cannot open '%s'.", p_path));
		return -1;
	}
	int count = 0;
	bool first = true;
	while (!reader->read_row().is_empty()) {
		if (first && dialect->get_headers()) {
			first = false;
			continue;
		}
		first = false;
		count++;
	}
	return reader->get_error() == OK ? count : -1;
}

PackedStringArray CSVChunkProcessor::split_file(const String &p_path, const String &p_output_dir, int p_rows_per_file, const Ref<CSVDialect> &p_dialect, bool p_include_headers) {
	PackedStringArray parts;
	ERR_FAIL_COND_V_MSG(p_rows_per_file <= 0, parts, "rows_per_file must be more than zero.");
	const Ref<CSVDialect> dialect = _dialect_or_default(p_dialect);
	char32_t delimiter;
	String message;
	ERR_FAIL_COND_V_MSG(!DotCSVParser::parse_delimiter(dialect->get_delimiter(), delimiter, message), parts, message);
	Ref<DSVReader> reader;
	if (_open_reader(reader, p_path, dialect) != OK) {
		ERR_PRINT(vformat("Cannot open '%s'.", p_path));
		return parts;
	}
	if (DirAccess::make_dir_recursive_absolute(p_output_dir) != OK && !DirAccess::dir_exists_absolute(p_output_dir)) {
		ERR_PRINT(vformat("Cannot create the folder '%s'.", p_output_dir));
		return parts;
	}
	PackedStringArray header;
	if (dialect->get_headers()) {
		header = reader->read_row();
	}
	const String base = p_path.get_file().get_basename();
	const String extension = p_path.get_extension();
	Ref<FileAccess> out;
	int in_part = 0;
	while (true) {
		const PackedStringArray row = reader->read_row();
		if (row.is_empty()) {
			break;
		}
		if (out.is_null() || in_part >= p_rows_per_file) {
			const String name = p_output_dir.path_join(vformat("%s_part_%03d.%s", base, parts.size(), extension.is_empty() ? "csv" : extension));
			Error err;
			out = FileAccess::open(name, FileAccess::WRITE, &err);
			if (out.is_null()) {
				ERR_PRINT(vformat("Cannot open '%s' for writing.", name));
				return PackedStringArray();
			}
			parts.push_back(name);
			in_part = 0;
			if (p_include_headers && !header.is_empty()) {
				Vector<String> fields;
				for (const String &f : header) {
					fields.push_back(f);
				}
				out->store_string(DotCSVValue::join_line(fields, delimiter));
			}
		}
		Vector<String> fields;
		for (const String &f : row) {
			fields.push_back(f);
		}
		out->store_string(DotCSVValue::join_line(fields, delimiter));
		in_part++;
	}
	if (reader->get_error() != OK) {
		return PackedStringArray();
	}
	return parts;
}

Error CSVChunkProcessor::merge_files(const PackedStringArray &p_paths, const String &p_output_path, const Ref<CSVDialect> &p_dialect, bool p_include_headers) {
	ERR_FAIL_COND_V_MSG(p_paths.is_empty(), ERR_INVALID_PARAMETER, "merge_files needs at least one input file.");
	const Ref<CSVDialect> dialect = _dialect_or_default(p_dialect);
	char32_t delimiter;
	String message;
	ERR_FAIL_COND_V_MSG(!DotCSVParser::parse_delimiter(dialect->get_delimiter(), delimiter, message), ERR_INVALID_PARAMETER, message);
	Error err;
	Ref<FileAccess> out = FileAccess::open(p_output_path, FileAccess::WRITE, &err);
	if (out.is_null()) {
		ERR_PRINT(vformat("Cannot open '%s' for writing.", p_output_path));
		return err == OK ? ERR_CANT_OPEN : err;
	}
	bool header_written = false;
	for (const String &path : p_paths) {
		Ref<DSVReader> reader;
		err = _open_reader(reader, path, dialect);
		if (err != OK) {
			ERR_PRINT(vformat("Cannot open '%s'.", path));
			return err;
		}
		bool first = true;
		while (true) {
			const PackedStringArray row = reader->read_row();
			if (row.is_empty()) {
				break;
			}
			if (first && dialect->get_headers()) {
				first = false;
				if (p_include_headers && !header_written) {
					header_written = true; // one header row for the whole output
				} else {
					continue;
				}
			}
			first = false;
			Vector<String> fields;
			for (const String &f : row) {
				fields.push_back(f);
			}
			out->store_string(DotCSVValue::join_line(fields, delimiter));
		}
		if (reader->get_error() != OK) {
			return reader->get_error();
		}
	}
	return out->get_error();
}

void CSVChunkProcessor::_bind_methods() {
	ClassDB::bind_static_method("CSVChunkProcessor", D_METHOD("process_file", "path", "callable", "chunk_size", "dialect"), &CSVChunkProcessor::process_file, DEFVAL(1000), DEFVAL(Ref<CSVDialect>()));
	ClassDB::bind_static_method("CSVChunkProcessor", D_METHOD("sample_file", "path", "count", "dialect"), &CSVChunkProcessor::sample_file, DEFVAL(10), DEFVAL(Ref<CSVDialect>()));
	ClassDB::bind_static_method("CSVChunkProcessor", D_METHOD("split_file", "path", "output_dir", "rows_per_file", "dialect", "include_headers"), &CSVChunkProcessor::split_file, DEFVAL(Ref<CSVDialect>()), DEFVAL(true));
	ClassDB::bind_static_method("CSVChunkProcessor", D_METHOD("merge_files", "paths", "output_path", "dialect", "include_headers"), &CSVChunkProcessor::merge_files, DEFVAL(Ref<CSVDialect>()), DEFVAL(true));
	ClassDB::bind_static_method("CSVChunkProcessor", D_METHOD("count_rows", "path", "dialect"), &CSVChunkProcessor::count_rows, DEFVAL(Ref<CSVDialect>()));
}

// ---- CSVAsyncTask ----

namespace {

enum FinishKind {
	FINISH_COMPLETED,
	FINISH_FAILED,
	FINISH_CANCELLED,
};

} // namespace

Ref<CSVAsyncTask> CSVAsyncTask::load_csv(const String &p_path, const String &p_delimiter, bool p_headers, bool p_cast_fields, const Dictionary &p_options) {
	Ref<CSVAsyncTask> task;
	task.instantiate();
	task->operation = OP_LOAD_CSV;
	task->path = p_path;
	task->delimiter = p_delimiter;
	task->headers = p_headers;
	task->cast_fields = p_cast_fields;
	task->options = p_options.duplicate();
	return task;
}

Ref<CSVAsyncTask> CSVAsyncTask::load_dsv(const String &p_path, const String &p_delimiter, const Dictionary &p_options) {
	Ref<CSVAsyncTask> task;
	task.instantiate();
	task->operation = OP_LOAD_DSV;
	task->path = p_path;
	task->delimiter = p_delimiter;
	task->options = p_options.duplicate();
	return task;
}

Ref<CSVAsyncTask> CSVAsyncTask::save_csv(const String &p_path, const Array &p_rows, const String &p_delimiter, bool p_headers, const Dictionary &p_options) {
	Ref<CSVAsyncTask> task;
	task.instantiate();
	task->operation = OP_SAVE_CSV;
	task->path = p_path;
	task->delimiter = p_delimiter;
	task->headers = p_headers;
	task->options = p_options.duplicate();
	task->input_rows = p_rows.duplicate(true);
	return task;
}

Ref<CSVAsyncTask> CSVAsyncTask::save_dsv(const String &p_path, const Array &p_rows, const String &p_delimiter) {
	Ref<CSVAsyncTask> task;
	task.instantiate();
	task->operation = OP_SAVE_DSV;
	task->path = p_path;
	task->delimiter = p_delimiter;
	task->input_rows = p_rows.duplicate(true);
	return task;
}

void CSVAsyncTask::_thread_func(void *p_userdata) {
	static_cast<CSVAsyncTask *>(p_userdata)->_run();
}

bool CSVAsyncTask::_cancel_requested() const {
	MutexLock lock(mutex);
	return cancel_requested;
}

void CSVAsyncTask::_set_progress(double p_progress) {
	{
		MutexLock lock(mutex);
		progress = p_progress;
	}
	callable_mp(this, &CSVAsyncTask::_emit_progress).call_deferred(p_progress);
}

void CSVAsyncTask::_emit_progress(double p_progress) {
	emit_signal(SNAME("progress_changed"), p_progress);
}

void CSVAsyncTask::_emit_finished(int p_kind, const String &p_error) {
	switch (p_kind) {
		case FINISH_COMPLETED:
			emit_signal(SNAME("completed"));
			break;
		case FINISH_FAILED:
			emit_signal(SNAME("failed"), p_error);
			break;
		default:
			emit_signal(SNAME("cancelled"));
			break;
	}
}

void CSVAsyncTask::_finish(const String &p_error, bool p_cancelled, const Array &p_rows) {
	int kind = FINISH_COMPLETED;
	{
		MutexLock lock(mutex);
		error = p_error;
		cancelled = p_cancelled;
		result_rows = p_rows;
		if (p_error.is_empty() && !p_cancelled) {
			progress = 1.0;
		}
		running = false;
		done = true;
		kind = p_cancelled ? FINISH_CANCELLED : (p_error.is_empty() ? FINISH_COMPLETED : FINISH_FAILED);
	}
	callable_mp(this, &CSVAsyncTask::_emit_finished).call_deferred(kind, p_error);
}

void CSVAsyncTask::_run() {
	if (_cancel_requested()) {
		_finish(String(), true, Array());
		return;
	}
	if (operation == OP_LOAD_CSV || operation == OP_LOAD_DSV) {
		DotCSVParser parser;
		if (parser.set_delimiter(delimiter) != OK) {
			_finish(parser.get_message(), false, Array());
			return;
		}
		Error err;
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ, &err);
		if (file.is_null()) {
			_finish(vformat("Cannot open '%s' for reading.", path), false, Array());
			return;
		}
		parser.set_options(DotCSVParseOptions::from_dictionary(options));
		parser.set_file(file);
		const double length = MAX(1.0, double(file->get_length()));
		Vector<PackedStringArray> rows;
		PackedStringArray row;
		int counter = 0;
		while (true) {
			if (_cancel_requested()) {
				_finish(String(), true, Array());
				return;
			}
			err = parser.read_row(row);
			if (err == ERR_FILE_EOF) {
				break;
			}
			if (err != OK) {
				_finish(parser.get_message(), false, Array());
				return;
			}
			rows.push_back(row);
			if (++counter % 256 == 0) {
				_set_progress(MIN(0.99, double(parser.get_position()) / length));
			}
		}
		Array result;
		if (operation == OP_LOAD_DSV) {
			for (const PackedStringArray &r : rows) {
				result.push_back(r);
			}
		} else {
			result = DotCSVValue::convert_rows(rows, headers, cast_fields, DotCSVValueOptions::from_dictionary(options));
		}
		_finish(String(), false, result);
		return;
	}

	// Saving.
	Error err;
	char32_t parsed;
	String message;
	if (!DotCSVParser::parse_delimiter(delimiter, parsed, message)) {
		_finish(message, false, Array());
		return;
	}
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		_finish(vformat("Unable to open CSV file for writing: %s", path), false, Array());
		return;
	}
	Ref<CSVWriter> csv_writer;
	if (operation == OP_SAVE_CSV) {
		csv_writer.instantiate();
		file.unref(); // the writer opens the file itself
		csv_writer->set_headers(headers);
		if (options.has("header_names")) {
			csv_writer->set_header_names(options["header_names"]);
		}
		csv_writer->set_color_as_hex(options.has("color_as_hex") && options["color_as_hex"].booleanize());
		csv_writer->set_hex_include_alpha(options.has("hex_include_alpha") && options["hex_include_alpha"].booleanize());
		err = csv_writer->open(path, delimiter, false);
		if (err != OK) {
			_finish(vformat("Unable to open CSV file for writing: %s", path), false, Array());
			return;
		}
	}
	const int total = input_rows.size();
	for (int i = 0; i < total; i++) {
		if (_cancel_requested()) {
			if (csv_writer.is_valid()) {
				csv_writer->close();
			}
			_finish(String(), true, Array());
			return;
		}
		if (operation == OP_SAVE_CSV) {
			if (!csv_writer->write_row(input_rows[i])) {
				_finish(vformat("Writing '%s' failed.", path), false, Array());
				return;
			}
		} else {
			const Variant &r = input_rows[i];
			PackedStringArray fields = r.get_type() == Variant::PACKED_STRING_ARRAY ? PackedStringArray(r) : DotCSVValue::row_to_strings(r, false, false);
			Vector<String> list;
			for (const String &f : fields) {
				list.push_back(f);
			}
			file->store_string(DotCSVValue::join_line(list, parsed));
		}
		if ((i + 1) % 256 == 0) {
			_set_progress(MIN(0.99, double(i + 1) / double(total)));
		}
	}
	if (csv_writer.is_valid()) {
		csv_writer->close();
	}
	_finish(String(), false, Array());
}

Error CSVAsyncTask::start() {
	{
		MutexLock lock(mutex);
		if (running) {
			return ERR_BUSY;
		}
	}
	if (thread_started) {
		thread.wait_to_finish();
		thread_started = false;
		MutexLock lock(mutex);
		if (done) { // started again after a finished run: a fresh run
			done = false;
			cancelled = false;
			cancel_requested = false;
			progress = 0.0;
			error = String();
			result_rows = Array();
		}
	}
	{
		MutexLock lock(mutex);
		running = true;
		done = false;
	}
	thread.start(&CSVAsyncTask::_thread_func, this);
	thread_started = true;
	return OK;
}

void CSVAsyncTask::cancel() {
	MutexLock lock(mutex);
	cancel_requested = true;
}

bool CSVAsyncTask::is_running() const {
	MutexLock lock(mutex);
	return running;
}

bool CSVAsyncTask::is_done() const {
	MutexLock lock(mutex);
	return done;
}

bool CSVAsyncTask::is_cancelled() const {
	MutexLock lock(mutex);
	return cancelled;
}

String CSVAsyncTask::get_error() const {
	MutexLock lock(mutex);
	return error;
}

double CSVAsyncTask::get_progress() const {
	MutexLock lock(mutex);
	return progress;
}

Array CSVAsyncTask::get_rows() const {
	MutexLock lock(mutex);
	return result_rows.duplicate(false);
}

Ref<CSVTable> CSVAsyncTask::get_table() const {
	return CSVTable::from_rows(get_rows());
}

void CSVAsyncTask::wait_to_finish() {
	if (thread_started) {
		thread.wait_to_finish();
		thread_started = false;
	}
}

CSVAsyncTask::~CSVAsyncTask() {
	cancel();
	wait_to_finish();
}

void CSVAsyncTask::_bind_methods() {
	ClassDB::bind_static_method("CSVAsyncTask", D_METHOD("load_csv", "path", "delimiter", "headers", "cast_fields", "options"), &CSVAsyncTask::load_csv, DEFVAL(","), DEFVAL(false), DEFVAL(true), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVAsyncTask", D_METHOD("load_dsv", "path", "delimiter", "options"), &CSVAsyncTask::load_dsv, DEFVAL(","), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVAsyncTask", D_METHOD("save_csv", "path", "rows", "delimiter", "headers", "options"), &CSVAsyncTask::save_csv, DEFVAL(","), DEFVAL(false), DEFVAL(Dictionary()));
	ClassDB::bind_static_method("CSVAsyncTask", D_METHOD("save_dsv", "path", "rows", "delimiter"), &CSVAsyncTask::save_dsv, DEFVAL(","));
	ClassDB::bind_method(D_METHOD("start"), &CSVAsyncTask::start);
	ClassDB::bind_method(D_METHOD("cancel"), &CSVAsyncTask::cancel);
	ClassDB::bind_method(D_METHOD("is_running"), &CSVAsyncTask::is_running);
	ClassDB::bind_method(D_METHOD("is_done"), &CSVAsyncTask::is_done);
	ClassDB::bind_method(D_METHOD("is_cancelled"), &CSVAsyncTask::is_cancelled);
	ClassDB::bind_method(D_METHOD("get_error"), &CSVAsyncTask::get_error);
	ClassDB::bind_method(D_METHOD("get_progress"), &CSVAsyncTask::get_progress);
	ClassDB::bind_method(D_METHOD("get_rows"), &CSVAsyncTask::get_rows);
	ClassDB::bind_method(D_METHOD("get_table"), &CSVAsyncTask::get_table);
	ClassDB::bind_method(D_METHOD("wait_to_finish"), &CSVAsyncTask::wait_to_finish);

	ADD_SIGNAL(MethodInfo("completed"));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "error")));
	ADD_SIGNAL(MethodInfo("cancelled"));
	ADD_SIGNAL(MethodInfo("progress_changed", PropertyInfo(Variant::FLOAT, "progress")));
}
