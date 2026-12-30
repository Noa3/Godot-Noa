/**************************************************************************/
/*  test_translucent_material.cpp                                         */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_translucent_material)

#include "modules/modules_enabled.gen.h" // For the module define.

#ifdef MODULE_MATERIAL_TYPES_ENABLED

#include "modules/material_types/material_types.h"

namespace TestTranslucentMaterial {

TEST_CASE("[SceneTree][TranslucentMaterial] An invalid preset is rejected") {
	// The preset indexed a table with PRESET_MAX entries without a range check.
	Ref<TranslucentMaterial> material;
	material.instantiate();
	material->set_preset(TranslucentMaterial::PRESET_MARBLE);

	ERR_PRINT_OFF;
	material->set_preset(TranslucentMaterial::Preset(64));
	material->set_preset(TranslucentMaterial::Preset(-1));
	ERR_PRINT_ON;

	CHECK(material->get_preset() == TranslucentMaterial::PRESET_MARBLE);
}

} // namespace TestTranslucentMaterial

#endif // MODULE_MATERIAL_TYPES_ENABLED
