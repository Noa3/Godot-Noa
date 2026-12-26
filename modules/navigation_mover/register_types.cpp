/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#ifndef NAVIGATION_2D_DISABLED
#include "navigation_mover_2d.h"
#endif // NAVIGATION_2D_DISABLED
#ifndef NAVIGATION_3D_DISABLED
#include "navigation_agent_types.h"
#include "navigation_areas.h"
#include "navigation_mover_3d.h"
#include "navigation_surface_3d.h"
#endif // NAVIGATION_3D_DISABLED

#include "core/object/class_db.h"

void initialize_navigation_mover_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
#ifndef NAVIGATION_2D_DISABLED
		GDREGISTER_CLASS(NavigationMover2D);
#endif // NAVIGATION_2D_DISABLED
#ifndef NAVIGATION_3D_DISABLED
		NavigationAgentTypes::register_settings();
		NavigationAreas::register_settings();
		GDREGISTER_ABSTRACT_CLASS(NavigationAreas);
		GDREGISTER_ABSTRACT_CLASS(NavigationAgentTypes);
		GDREGISTER_CLASS(NavigationMover3D);
		GDREGISTER_CLASS(NavigationSurface3D);
#endif // NAVIGATION_3D_DISABLED
	}
}

void uninitialize_navigation_mover_module(ModuleInitializationLevel p_level) {
#ifndef NAVIGATION_3D_DISABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		NavigationAgentTypes::free_all_maps();
	}
#endif // NAVIGATION_3D_DISABLED
}
