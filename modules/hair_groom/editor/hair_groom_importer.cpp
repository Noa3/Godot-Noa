/**************************************************************************/
/*  hair_groom_importer.cpp                                               */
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

#include "hair_groom_importer.h"

#include "../hair_groom.h"

#include "core/io/resource_saver.h"

String ResourceImporterHairGroom::get_importer_name() const {
	return "hair_groom";
}

String ResourceImporterHairGroom::get_visible_name() const {
	return "Hair Groom";
}

void ResourceImporterHairGroom::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("abc");
	p_extensions->push_back("usda");
}

String ResourceImporterHairGroom::get_save_extension() const {
	return "res";
}

String ResourceImporterHairGroom::get_resource_type() const {
	return "HairGroom";
}

void ResourceImporterHairGroom::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
	r_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "scale", PROPERTY_HINT_RANGE, "0.0001,1000,0.0001,or_greater"), 1.0));
	r_options->push_back(ImportOption(PropertyInfo(Variant::INT, "up_axis", PROPERTY_HINT_ENUM, "Auto,Y,Z"), (int)HairGroom::UP_AXIS_AUTO));
	r_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "apply_units"), true));
	r_options->push_back(ImportOption(PropertyInfo(Variant::INT, "max_strands", PROPERTY_HINT_RANGE, "0,10000000,1,or_greater"), 0));
	r_options->push_back(ImportOption(PropertyInfo(Variant::INT, "points_per_strand", PROPERTY_HINT_RANGE, "0,256,1,or_greater"), 0));
}

Error ResourceImporterHairGroom::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	HairGroom::LoadOptions options;
	options.scale = p_options["scale"];
	options.up_axis = (HairGroom::UpAxis)(int)p_options["up_axis"];
	options.apply_units = p_options["apply_units"];

	Error err = OK;
	Ref<HairGroom> groom = HairGroom::load_from_file_with(p_source_file, options, &err);
	if (groom.is_null()) {
		return err != OK ? err : ERR_FILE_CORRUPT;
	}

	const int max_strands = p_options["max_strands"];
	if (max_strands > 0 && max_strands < groom->get_strand_count()) {
		groom = groom->get_thinned(max_strands);
	}
	const int points_per_strand = p_options["points_per_strand"];
	if (points_per_strand >= 2) {
		groom = groom->get_resampled(points_per_strand);
	}
	ERR_FAIL_COND_V(groom.is_null(), ERR_BUG);

	return ResourceSaver::save(groom, p_save_path + ".res");
}
