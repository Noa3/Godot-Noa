/**************************************************************************/
/*  yaml_resource.cpp                                                     */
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

#include "yaml_resource.h"

#include "yaml.h"
#include "yaml_emitter.h"
#include "yaml_parser.h"

#include "core/io/file_access.h"
#include "core/object/class_db.h"

namespace {

bool is_yaml_extension(const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	return extension == "yaml" || extension == "yml";
}

} // namespace

void YAMLResource::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_data", "data"), &YAMLResource::set_data);
	ClassDB::bind_method(D_METHOD("get_data"), &YAMLResource::get_data);
	ClassDB::bind_method(D_METHOD("set_documents", "documents"), &YAMLResource::set_documents);
	ClassDB::bind_method(D_METHOD("get_documents"), &YAMLResource::get_documents);
	ClassDB::bind_method(D_METHOD("set_source_text", "source_text"), &YAMLResource::set_source_text);
	ClassDB::bind_method(D_METHOD("get_source_text"), &YAMLResource::get_source_text);
	ClassDB::bind_method(D_METHOD("set_parse_options", "parse_options"), &YAMLResource::set_parse_options);
	ClassDB::bind_method(D_METHOD("get_parse_options"), &YAMLResource::get_parse_options);
	ClassDB::bind_method(D_METHOD("is_text_storage"), &YAMLResource::is_text_storage);
	ClassDB::bind_method(D_METHOD("get_last_error"), &YAMLResource::get_last_error);
	ClassDB::bind_method(D_METHOD("parse_text", "text", "options"), &YAMLResource::parse_text, DEFVAL(Dictionary()));

	// The order matters when the resource is loaded: the options come before the text that is parsed with them.
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "parse_options"), "set_parse_options", "get_parse_options");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_text", PROPERTY_HINT_MULTILINE_TEXT), "set_source_text", "get_source_text");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT), "set_data", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "documents"), "set_documents", "get_documents");
}

void YAMLResource::_validate_property(PropertyInfo &p_property) const {
	if (is_text_storage()) {
		// The text is what is stored; the values are rebuilt from it.
		if (p_property.name == "data" || p_property.name == "documents") {
			p_property.usage &= ~PROPERTY_USAGE_STORAGE;
		}
	} else if (p_property.name == "source_text" || p_property.name == "parse_options") {
		p_property.usage &= ~PROPERTY_USAGE_STORAGE;
	}
}

Error YAMLResource::_parse_source() {
	YAMLImpl::ParseOptions options;
	String option_error;
	last_error = String();
	if (!options.from_dictionary(parse_options, option_error)) {
		last_error = "invalid YAML options: " + option_error;
		data = Variant();
		documents = Array();
		return ERR_PARSE_ERROR;
	}
	YAMLImpl::ParseOutput output;
	YAMLImpl::parse(source_text, options, output);
	if (!output.ok) {
		last_error = YAMLImpl::format_error(options.source_path, output.error_line, output.error_column, output.error_message);
		data = Variant();
		documents = Array();
		return ERR_PARSE_ERROR;
	}
	data = output.documents.is_empty() ? Variant() : output.documents[0];
	const bool keep_all = String(parse_options.get("multi_document", "first")) == "all";
	documents = keep_all ? output.documents : Array();
	return OK;
}

void YAMLResource::set_data(const Variant &p_data) {
	data = p_data;
	source_text = String();
	last_error = String();
	emit_changed();
}

void YAMLResource::set_documents(const Array &p_documents) {
	documents = p_documents;
	emit_changed();
}

void YAMLResource::set_source_text(const String &p_text) {
	source_text = p_text;
	if (!source_text.is_empty()) {
		_parse_source();
	} else {
		last_error = String();
	}
	emit_changed();
}

void YAMLResource::set_parse_options(const Dictionary &p_options) {
	parse_options = p_options;
	if (!source_text.is_empty()) {
		_parse_source();
	}
	emit_changed();
}

Error YAMLResource::parse_text(const String &p_text, const Dictionary &p_options) {
	parse_options = p_options;
	source_text = p_text;
	const Error err = p_text.is_empty() ? OK : _parse_source();
	if (p_text.is_empty()) {
		data = Variant();
		documents = Array();
		last_error = String();
	}
	emit_changed();
	return err;
}

void YAMLResource::set_imported(const Variant &p_data, const Array &p_documents, const String &p_source_text, const Dictionary &p_options) {
	data = p_data;
	documents = p_documents;
	source_text = p_source_text;
	parse_options = p_options;
	last_error = String();
	emit_changed();
}

// ---- loader ----

Ref<Resource> ResourceFormatLoaderYAML::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
	if (file.is_null()) {
		if (r_error) {
			*r_error = err == OK ? ERR_FILE_CANT_OPEN : err;
		}
		return Ref<Resource>();
	}
	const String text = file->get_as_text();
	file.unref();

	Ref<YAMLResource> resource;
	resource.instantiate();
	Dictionary options;
	options["multi_document"] = "all";
	options["source_path"] = p_original_path.is_empty() ? p_path : p_original_path;
	if (resource->parse_text(text, options) != OK) {
		ERR_PRINT(resource->get_last_error());
		if (r_error) {
			*r_error = ERR_PARSE_ERROR;
		}
		return Ref<Resource>();
	}
	if (r_error) {
		*r_error = OK;
	}
	return resource;
}

void ResourceFormatLoaderYAML::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("yaml");
	p_extensions->push_back("yml");
}

bool ResourceFormatLoaderYAML::recognize_path(const String &p_path, const String &p_for_type) const {
	return is_yaml_extension(p_path) && (p_for_type.is_empty() || handles_type(p_for_type));
}

bool ResourceFormatLoaderYAML::handles_type(const String &p_type) const {
	return p_type == "YAMLResource";
}

String ResourceFormatLoaderYAML::get_resource_type(const String &p_path) const {
	return is_yaml_extension(p_path) ? "YAMLResource" : String();
}

// ---- saver ----

Error ResourceFormatSaverYAML::save(const Ref<Resource> &p_resource, const String &p_path, uint32_t p_flags) {
	const YAMLResource *resource = Object::cast_to<YAMLResource>(p_resource.ptr());
	ERR_FAIL_NULL_V(resource, ERR_INVALID_PARAMETER);

	String text = resource->get_source_text();
	if (text.is_empty()) {
		const YAMLImpl::EmitOptions options;
		String error;
		const Array documents = resource->get_documents();
		const bool ok = documents.is_empty() ? YAMLImpl::emit(resource->get_data(), options, text, error) : YAMLImpl::emit_documents(documents, options, text, error);
		if (!ok) {
			ERR_PRINT(vformat("Can't save '%s' as YAML: %s", p_path, error));
			return ERR_INVALID_DATA;
		}
	}
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		return err == OK ? ERR_FILE_CANT_WRITE : err;
	}
	file->store_string(text);
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}
	return OK;
}

void ResourceFormatSaverYAML::get_recognized_extensions(const Ref<Resource> &p_resource, List<String> *p_extensions) const {
	if (Object::cast_to<YAMLResource>(p_resource.ptr())) {
		p_extensions->push_back("yaml");
		p_extensions->push_back("yml");
	}
}

bool ResourceFormatSaverYAML::recognize(const Ref<Resource> &p_resource) const {
	return Object::cast_to<YAMLResource>(p_resource.ptr()) != nullptr;
}
