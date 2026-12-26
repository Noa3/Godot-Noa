/**************************************************************************/
/*  prefab_breadcrumb.h                                                   */
/**************************************************************************/

#pragma once

#include "core/templates/hash_map.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"

class Button;

// Unity-style prefab navigation at the top of the Hierarchy. When a scene is opened from an instance in another
// scene ("Open in Editor"), the origin is remembered. The bar then shows the path "Scene > Prefab" with a back
// arrow, so one click returns to the scene that was edited before.
class PrefabBreadcrumb : public HBoxContainer {
	GDCLASS(PrefabBreadcrumb, HBoxContainer);

	inline static HashMap<String, String> origin_of; // Opened scene path -> scene path it was opened from.

	Button *back_button = nullptr;
	HBoxContainer *path_box = nullptr;

	void _update();
	void _open(const String &p_path);
	void _back_pressed();
	Vector<String> _get_chain() const; // From the outermost origin to the current scene.

protected:
	void _notification(int p_what);

public:
	// Called before a scene is opened from the Hierarchy: p_from is the currently edited scene.
	static void remember_origin(const String &p_from, const String &p_opened);

	PrefabBreadcrumb();
};

// Icon button next to the Hierarchy filter: opens the Overrides dialog for the selected prefab instance.
// It is always there (no show/hide with the selection), so the layout of the Hierarchy stays the same.
class PrefabOverridesButton : public Button {
	GDCLASS(PrefabOverridesButton, Button);

	void _pressed();

protected:
	void _notification(int p_what);

public:
	PrefabOverridesButton();
};
