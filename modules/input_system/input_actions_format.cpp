/**************************************************************************/
/*  input_actions_format.cpp                                              */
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

#include "input_actions_format.h"

#include "input_actions.h"

#include "core/io/file_access.h"

Ref<Resource> ResourceFormatLoaderInputActions::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error err = OK;
	const String text = FileAccess::get_file_as_string(p_path, &err);
	if (err != OK) {
		if (r_error) {
			*r_error = err;
		}
		return Ref<Resource>();
	}
	Ref<InputActionSet> set = InputActionSet::from_json(text);
	if (set.is_null()) {
		if (r_error) {
			*r_error = ERR_PARSE_ERROR;
		}
		return Ref<Resource>();
	}
	if (r_error) {
		*r_error = OK;
	}
	return set;
}

void ResourceFormatLoaderInputActions::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("inputactions");
}

bool ResourceFormatLoaderInputActions::handles_type(const String &p_type) const {
	return p_type == "InputActionSet";
}

String ResourceFormatLoaderInputActions::get_resource_type(const String &p_path) const {
	return p_path.get_extension().to_lower() == "inputactions" ? "InputActionSet" : String();
}

Error ResourceFormatSaverInputActions::save(const Ref<Resource> &p_resource, const String &p_path, uint32_t p_flags) {
	Ref<InputActionSet> set = p_resource;
	ERR_FAIL_COND_V(set.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Cannot save input actions to '%s'.", p_path));
	file->store_string(set->to_json());
	return OK;
}

bool ResourceFormatSaverInputActions::recognize(const Ref<Resource> &p_resource) const {
	return Object::cast_to<InputActionSet>(p_resource.ptr()) != nullptr;
}

void ResourceFormatSaverInputActions::get_recognized_extensions(const Ref<Resource> &p_resource, List<String> *p_extensions) const {
	if (recognize(p_resource)) {
		p_extensions->push_back("inputactions");
	}
}
