/**************************************************************************/
/*  yaml.cpp                                                              */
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

#include "yaml.h"

#include "yaml_emitter.h"
#include "yaml_parser.h"
#include "yaml_resource.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"

namespace {

thread_local String last_error;

void remember_error(const String &p_text) {
	last_error = p_text;
}

} // namespace

// ---- YAMLParseResult ----

void YAMLParseResult::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_ok"), &YAMLParseResult::is_ok);
	ClassDB::bind_method(D_METHOD("get_data"), &YAMLParseResult::get_data);
	ClassDB::bind_method(D_METHOD("get_documents"), &YAMLParseResult::get_documents);
	ClassDB::bind_method(D_METHOD("get_error_message"), &YAMLParseResult::get_error_message);
	ClassDB::bind_method(D_METHOD("get_error_line"), &YAMLParseResult::get_error_line);
	ClassDB::bind_method(D_METHOD("get_error_column"), &YAMLParseResult::get_error_column);
	ClassDB::bind_method(D_METHOD("get_source_path"), &YAMLParseResult::get_source_path);
	ClassDB::bind_method(D_METHOD("get_error_string"), &YAMLParseResult::get_error_string);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ok"), "", "is_ok");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "documents"), "", "get_documents");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "error_message"), "", "get_error_message");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "error_line"), "", "get_error_line");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "error_column"), "", "get_error_column");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_path"), "", "get_source_path");
}

String YAMLParseResult::get_error_string() const {
	if (ok) {
		return String();
	}
	return YAMLImpl::format_error(source_path, error_line, error_column, error_message);
}

void YAMLParseResult::set_result(bool p_ok, const Array &p_documents, const String &p_error_message, int p_error_line, int p_error_column, const String &p_source_path) {
	ok = p_ok;
	documents = p_documents;
	data = p_documents.is_empty() ? Variant() : p_documents[0];
	error_message = p_error_message;
	error_line = p_error_line;
	error_column = p_error_column;
	source_path = p_source_path;
}

// ---- YAML ----

void YAML::_bind_methods() {
	ClassDB::bind_static_method("YAML", D_METHOD("parse", "text", "options"), &YAML::parse, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("parse_detailed", "text", "options"), &YAML::parse_detailed, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("parse_all", "text", "options"), &YAML::parse_all, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("load_file", "path", "options"), &YAML::load_file, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("load_file_detailed", "path", "options"), &YAML::load_file_detailed, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("stringify", "value", "options"), &YAML::stringify, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("stringify_all", "documents", "options"), &YAML::stringify_all, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("YAML", D_METHOD("get_last_error"), &YAML::get_last_error);
}

static Ref<YAMLParseResult> make_result(const String &p_text, const Dictionary &p_options, const String &p_default_path) {
	Ref<YAMLParseResult> result;
	result.instantiate();
	YAMLImpl::ParseOptions options;
	String option_error;
	if (!options.from_dictionary(p_options, option_error)) {
		const String message = "invalid YAML options: " + option_error;
		result->set_result(false, Array(), message, 0, 0, p_default_path);
		return result;
	}
	if (options.source_path.is_empty()) {
		options.source_path = p_default_path;
	}
	YAMLImpl::ParseOutput output;
	YAMLImpl::parse(p_text, options, output);
	result->set_result(output.ok, output.documents, output.error_message, output.error_line, output.error_column, options.source_path);
	return result;
}

Ref<YAMLParseResult> YAML::parse_detailed(const String &p_text, const Dictionary &p_options) {
	Ref<YAMLParseResult> result = make_result(p_text, p_options, String());
	remember_error(result->get_error_string());
	return result;
}

Variant YAML::parse(const String &p_text, const Dictionary &p_options) {
	Ref<YAMLParseResult> result = make_result(p_text, p_options, String());
	remember_error(result->get_error_string());
	if (!result->is_ok()) {
		ERR_PRINT(last_error);
		return Variant();
	}
	return result->get_data();
}

Array YAML::parse_all(const String &p_text, const Dictionary &p_options) {
	Ref<YAMLParseResult> result = make_result(p_text, p_options, String());
	remember_error(result->get_error_string());
	if (!result->is_ok()) {
		ERR_PRINT(last_error);
		return Array();
	}
	return result->get_documents();
}

Ref<YAMLParseResult> YAML::load_file_detailed(const String &p_path, const Dictionary &p_options) {
	Error err = OK;
	String text;
	bool have_text = false;
	{
		Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
		if (file.is_valid()) {
			text = file->get_as_text();
			have_text = true;
		}
	}
	if (!have_text) {
		// An exported game may hold only the imported resource and not the YAML text.
		if (p_path.begins_with("res://") && ResourceLoader::exists(p_path)) {
			Ref<YAMLResource> resource = ResourceLoader::load(p_path, "YAMLResource");
			if (resource.is_valid()) {
				Array documents = resource->get_documents();
				if (documents.is_empty() && resource->get_data().get_type() != Variant::NIL) {
					documents.push_back(resource->get_data());
				}
				Ref<YAMLParseResult> from_resource;
				from_resource.instantiate();
				from_resource->set_result(true, documents, String(), 0, 0, p_path);
				remember_error(String());
				return from_resource;
			}
		}
		Ref<YAMLParseResult> failed;
		failed.instantiate();
		const String message = vformat("could not open the file (%s)", error_names[err == OK ? ERR_FILE_CANT_OPEN : err]);
		failed->set_result(false, Array(), message, 0, 0, p_path);
		remember_error(failed->get_error_string());
		return failed;
	}
	Ref<YAMLParseResult> result = make_result(text, p_options, p_path);
	remember_error(result->get_error_string());
	return result;
}

Variant YAML::load_file(const String &p_path, const Dictionary &p_options) {
	Ref<YAMLParseResult> result = load_file_detailed(p_path, p_options);
	if (!result->is_ok()) {
		ERR_PRINT(last_error);
		return Variant();
	}
	return result->get_data();
}

String YAML::stringify(const Variant &p_value, const Dictionary &p_options) {
	YAMLImpl::EmitOptions options;
	String error;
	String text;
	if (!options.from_dictionary(p_options, error) || !YAMLImpl::emit(p_value, options, text, error)) {
		remember_error(error);
		ERR_PRINT("YAML.stringify: " + error);
		return String();
	}
	remember_error(String());
	return text;
}

String YAML::stringify_all(const Array &p_documents, const Dictionary &p_options) {
	YAMLImpl::EmitOptions options;
	String error;
	String text;
	if (!options.from_dictionary(p_options, error) || !YAMLImpl::emit_documents(p_documents, options, text, error)) {
		remember_error(error);
		ERR_PRINT("YAML.stringify_all: " + error);
		return String();
	}
	remember_error(String());
	return text;
}

String YAML::get_last_error() {
	return last_error;
}
