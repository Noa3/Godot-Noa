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

#include "ui_binding.h"
#include "ui_document.h"
#include "ui_elements.h"
#include "ui_list_view.h"
#include "ui_min_max_slider.h"
#include "ui_resource_loader.h"
#include "ui_style.h"
#include "ui_style_engine.h"
#include "ui_transitions.h"
#include "ui_tree_view.h"
#include "uss_sheet.h"
#include "visual_element.h"
#include "visual_tree_asset.h"

#include "core/io/resource_loader.h"
#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/plugins/editor_plugin.h"
#include "editor/ui_builder_dock.h"
#endif

static Ref<ResourceFormatLoaderUIToolkit> ui_toolkit_loader;

void initialize_ui_toolkit_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		UIBuilderPlugin::register_classes();
		EditorPlugins::add_by_type<UIBuilderPlugin>();
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_INTERNAL_CLASS(UITK::UIComputedStyle);
	GDREGISTER_CLASS(StyleSheet);
	GDREGISTER_CLASS(VisualTreeAsset);
	GDREGISTER_CLASS(PanelSettings);
	GDREGISTER_CLASS(VisualElement);
	GDREGISTER_CLASS(ListView);
	GDREGISTER_CLASS(MinMaxSlider);
	GDREGISTER_CLASS(TreeView);
	GDREGISTER_INTERNAL_CLASS(TreeViewToggle);
	GDREGISTER_CLASS(UIDocument);
	GDREGISTER_ABSTRACT_CLASS(UIElements);
	GDREGISTER_ABSTRACT_CLASS(UIBinding);

	ui_toolkit_loader.instantiate();
	ResourceLoader::add_resource_format_loader(ui_toolkit_loader);
}

void uninitialize_ui_toolkit_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	UITK::Binding::cleanup();
	UITK::Transitions::cleanup();
	UIDocument::cleanup();
	VisualElement::cleanup();
	UITK::clear_runtime_data();
	if (ui_toolkit_loader.is_valid()) {
		ResourceLoader::remove_resource_format_loader(ui_toolkit_loader);
		ui_toolkit_loader.unref();
	}
}
