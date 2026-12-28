/**************************************************************************/
/*  ui_resource_loader.cpp                                                */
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

#include "ui_resource_loader.h"

#include "uss_sheet.h"
#include "visual_tree_asset.h"

#include "core/io/file_access.h"

Ref<Resource> ResourceFormatLoaderUIToolkit::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error err = OK;
	const String text = FileAccess::get_file_as_string(p_path, &err);
	if (err != OK) {
		if (r_error) {
			*r_error = err;
		}
		return Ref<Resource>();
	}
	const String ext = p_path.get_extension().to_lower();
	const String origin = p_original_path.is_empty() ? p_path : p_original_path;
	// With caching, the resource loader sets the path itself and registers the resource in its cache, so equal paths
	// give the same object. set_path_cache() here would stop it from doing so.
	const bool ignore_cache = p_cache_mode == CACHE_MODE_IGNORE || p_cache_mode == CACHE_MODE_IGNORE_DEEP;
	Ref<Resource> result;
	if (ext == "uss" || ext == "tss") {
		Ref<StyleSheet> sheet;
		sheet.instantiate();
		if (ignore_cache) {
			sheet->set_path_cache(origin);
		}
		err = sheet->parse(text, origin);
		result = sheet;
	} else {
		Ref<VisualTreeAsset> asset;
		asset.instantiate();
		if (ignore_cache) {
			asset->set_path_cache(origin);
		}
		err = asset->parse(text, origin);
		result = asset;
	}
	if (r_error) {
		*r_error = err;
	}
	return err == OK ? result : Ref<Resource>();
}

void ResourceFormatLoaderUIToolkit::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("uss");
	p_extensions->push_back("tss");
	p_extensions->push_back("uxml");
}

bool ResourceFormatLoaderUIToolkit::handles_type(const String &p_type) const {
	return p_type == "StyleSheet" || p_type == "VisualTreeAsset";
}

String ResourceFormatLoaderUIToolkit::get_resource_type(const String &p_path) const {
	const String ext = p_path.get_extension().to_lower();
	if (ext == "uss" || ext == "tss") {
		return "StyleSheet";
	}
	if (ext == "uxml") {
		return "VisualTreeAsset";
	}
	return String();
}
