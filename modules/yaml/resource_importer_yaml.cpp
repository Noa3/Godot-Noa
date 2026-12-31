/**************************************************************************/
/*  resource_importer_yaml.cpp                                            */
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

#include "resource_importer_yaml.h"

#include "yaml_parser.h"
#include "yaml_resource.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_saver.h"

const ResourceImporterYAML::ProjectSetting ResourceImporterYAML::PROJECT_SETTINGS[] = {
	{ "use_binary_resources", "storage" },
	{ "merge_keys", "merge_keys" },
	{ "godot_tags", "godot_tags" },
	{ "allow_duplicate_keys", "allow_duplicate_keys" },
	{ "unknown_tags", "unknown_tags" },
};
const int ResourceImporterYAML::PROJECT_SETTING_COUNT = sizeof(ResourceImporterYAML::PROJECT_SETTINGS) / sizeof(ResourceImporterYAML::PROJECT_SETTINGS[0]);

static const char *const PROJECT_DEFAULT = "project_default";

void ResourceImporterYAML::register_project_settings() {
	GLOBAL_DEF_BASIC("yaml/import/use_binary_resources", false);
	GLOBAL_DEF_BASIC("yaml/import/merge_keys", false);
	GLOBAL_DEF_BASIC("yaml/import/godot_tags", false);
	GLOBAL_DEF_BASIC("yaml/import/allow_duplicate_keys", true);
	GLOBAL_DEF_BASIC(PropertyInfo(Variant::STRING, "yaml/import/unknown_tags", PROPERTY_HINT_ENUM, "ignore,wrap,error"), "ignore");
}

Variant ResourceImporterYAML::get_project_setting(const String &p_name) {
	return GLOBAL_GET("yaml/import/" + p_name);
}

bool ResourceImporterYAML::project_uses_binary() {
	return (bool)get_project_setting("use_binary_resources");
}

bool ResourceImporterYAML::resolve_binary_storage(const String &p_storage) {
	if (p_storage == "binary") {
		return true;
	}
	if (p_storage == "text") {
		return false;
	}
	return project_uses_binary();
}

String ResourceImporterYAML::get_importer_name() const {
	return "yaml";
}

String ResourceImporterYAML::get_visible_name() const {
	return "YAML";
}

void ResourceImporterYAML::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("yaml");
	p_extensions->push_back("yml");
}

String ResourceImporterYAML::get_save_extension() const {
	return "res";
}

String ResourceImporterYAML::get_resource_type() const {
	return "YAMLResource";
}

int ResourceImporterYAML::get_import_order() const {
	return IMPORT_ORDER_DEFAULT;
}

int ResourceImporterYAML::get_format_version() const {
	return 10;
}

int ResourceImporterYAML::get_preset_count() const {
	return 1;
}

String ResourceImporterYAML::get_preset_name(int p_idx) const {
	return "Default";
}

void ResourceImporterYAML::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "schema", PROPERTY_HINT_ENUM, "core,json,failsafe"), "core"));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "multi_document", PROPERTY_HINT_ENUM, "first,all"), "first"));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "storage", PROPERTY_HINT_ENUM, "project_default,binary,text"), PROJECT_DEFAULT));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "merge_keys", PROPERTY_HINT_ENUM, "project_default,on,off"), PROJECT_DEFAULT));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "godot_tags", PROPERTY_HINT_ENUM, "project_default,on,off"), PROJECT_DEFAULT));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "allow_duplicate_keys", PROPERTY_HINT_ENUM, "project_default,on,off"), PROJECT_DEFAULT));
	r_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "unknown_tags", PROPERTY_HINT_ENUM, "project_default,ignore,wrap,error"), PROJECT_DEFAULT));
}

bool ResourceImporterYAML::get_option_visibility(const String &p_path, const String &p_option, const HashMap<StringName, Variant> &p_options) const {
	return true;
}

// The value an option gives a switch: "on" and "off" decide, anything else follows the project setting.
static bool resolve_switch(const String &p_value, const String &p_setting) {
	if (p_value == "on") {
		return true;
	}
	if (p_value == "off") {
		return false;
	}
	return (bool)ResourceImporterYAML::get_project_setting(p_setting);
}

static String option_text(const HashMap<StringName, Variant> &p_options, const char *p_name, const String &p_default) {
	const HashMap<StringName, Variant>::ConstIterator it = p_options.find(p_name);
	if (it == p_options.end() || (it->value.get_type() != Variant::STRING && it->value.get_type() != Variant::STRING_NAME)) {
		return p_default;
	}
	return it->value;
}

Error ResourceImporterYAML::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	Error err = OK;
	const String text = FileAccess::get_file_as_string(p_source_file, &err);
	if (err != OK) {
		ERR_PRINT(vformat("YAML: can't read '%s'.", p_source_file));
		return err;
	}

	const String storage = option_text(p_options, "storage", PROJECT_DEFAULT);
	const String multi_document = option_text(p_options, "multi_document", "first");

	Dictionary parse_dictionary;
	parse_dictionary["schema"] = option_text(p_options, "schema", "core");
	parse_dictionary["merge_keys"] = resolve_switch(option_text(p_options, "merge_keys", PROJECT_DEFAULT), "merge_keys");
	parse_dictionary["godot_tags"] = resolve_switch(option_text(p_options, "godot_tags", PROJECT_DEFAULT), "godot_tags");
	parse_dictionary["allow_duplicate_keys"] = resolve_switch(option_text(p_options, "allow_duplicate_keys", PROJECT_DEFAULT), "allow_duplicate_keys");
	String unknown_tags = option_text(p_options, "unknown_tags", PROJECT_DEFAULT);
	if (unknown_tags == PROJECT_DEFAULT) {
		unknown_tags = String(get_project_setting("unknown_tags"));
	}
	parse_dictionary["unknown_tags"] = unknown_tags;
	parse_dictionary["source_path"] = p_source_file;

	YAMLImpl::ParseOptions options;
	String option_error;
	if (!options.from_dictionary(parse_dictionary, option_error)) {
		ERR_PRINT(vformat("YAML: %s: %s", p_source_file, option_error));
		return ERR_INVALID_PARAMETER;
	}
	YAMLImpl::ParseOutput output;
	YAMLImpl::parse(text, options, output);
	if (!output.ok) {
		ERR_PRINT(YAMLImpl::format_error(p_source_file, output.error_line, output.error_column, output.error_message));
		return ERR_PARSE_ERROR;
	}

	const bool keep_all = multi_document == "all";
	const Variant data = output.documents.is_empty() ? Variant() : output.documents[0];

	Ref<YAMLResource> resource;
	resource.instantiate();
	if (resolve_binary_storage(storage)) {
		resource->set_imported(data, keep_all ? output.documents : Array(), String(), Dictionary());
	} else {
		parse_dictionary["multi_document"] = keep_all ? "all" : "first";
		resource->set_imported(data, keep_all ? output.documents : Array(), text, parse_dictionary);
	}

	// Remember which project settings this file followed, so that a changed setting imports it again.
	if (r_metadata) {
		Dictionary followed;
		for (int i = 0; i < PROJECT_SETTING_COUNT; i++) {
			if (option_text(p_options, PROJECT_SETTINGS[i].option, PROJECT_DEFAULT) == PROJECT_DEFAULT) {
				followed[PROJECT_SETTINGS[i].setting] = get_project_setting(PROJECT_SETTINGS[i].setting);
			}
		}
		Dictionary meta;
		meta["followed_settings"] = followed;
		*r_metadata = meta;
	}

	return ResourceSaver::save(resource, p_save_path + ".res");
}

bool ResourceImporterYAML::are_import_settings_valid(const String &p_path, const Dictionary &p_meta) const {
	if (!p_meta.has("followed_settings")) {
		return true;
	}
	const Dictionary followed = p_meta["followed_settings"];
	const Array names = followed.keys();
	for (int i = 0; i < names.size(); i++) {
		if (get_project_setting(names[i]) != followed[names[i]]) {
			return false;
		}
	}
	return true;
}

String ResourceImporterYAML::get_import_settings_string() const {
	return String();
}
