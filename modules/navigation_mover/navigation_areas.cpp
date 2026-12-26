/**************************************************************************/
/*  navigation_areas.cpp                                                  */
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

#ifndef NAVIGATION_3D_DISABLED

#include "navigation_areas.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

void NavigationAreas::register_settings() {
	for (int i = 1; i <= AREA_COUNT; i++) {
		GLOBAL_DEF(PropertyInfo(Variant::FLOAT, vformat("navigation/areas/layer_%d/cost", i), PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater"), 1.0);
	}
}

real_t NavigationAreas::get_area_cost(int p_area) {
	ERR_FAIL_COND_V_MSG(p_area < 1 || p_area > AREA_COUNT, 1.0, "Area number must be between 1 and 32 inclusive.");
	return GLOBAL_GET(vformat("navigation/areas/layer_%d/cost", p_area));
}

String NavigationAreas::get_area_name(int p_area) {
	ERR_FAIL_COND_V_MSG(p_area < 1 || p_area > AREA_COUNT, String(), "Area number must be between 1 and 32 inclusive.");
	const String setting = vformat("layer_names/3d_navigation/layer_%d", p_area);
	return ProjectSettings::get_singleton()->has_setting(setting) ? String(GLOBAL_GET(setting)) : String();
}

void NavigationAreas::_bind_methods() {
	ClassDB::bind_static_method("NavigationAreas", D_METHOD("get_area_cost", "area"), &NavigationAreas::get_area_cost);
	ClassDB::bind_static_method("NavigationAreas", D_METHOD("get_area_name", "area"), &NavigationAreas::get_area_name);
}

#endif // NAVIGATION_3D_DISABLED
