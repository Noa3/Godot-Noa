/**************************************************************************/
/*  pinned_inspector.h                                                    */
/**************************************************************************/

#pragma once

#include "core/object/ref_counted.h"
#include "scene/gui/box_container.h"
#include "scene/main/window.h"

class EditorInspector;
class Label;

// An inspector that stays on one object, independent of the current selection. Used for the lock button of the
// Inspector and for additional inspector windows (like Unity's locked and extra Inspector windows).
class PinnedInspector : public VBoxContainer {
	GDCLASS(PinnedInspector, VBoxContainer);

	Label *title = nullptr;
	EditorInspector *inspector = nullptr;
	ObjectID object_id;
	Ref<RefCounted> keep_alive; // Keeps a resource alive while it is shown.

	void _object_gone();

protected:
	static void _bind_methods();

public:
	void edit(Object *p_object);
	Object *get_edited() const;
	void set_title_visible(bool p_visible);

	PinnedInspector();
};

// A window with its own PinnedInspector.
class InspectorWindow : public Window {
	GDCLASS(InspectorWindow, Window);

	PinnedInspector *pinned = nullptr;

	void _close();

protected:
	void _notification(int p_what);

public:
	void edit(Object *p_object);

	InspectorWindow();
};
