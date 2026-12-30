/**************************************************************************/
/*  pinned_inspector.cpp                                                  */
/**************************************************************************/

#include "pinned_inspector.h"

#include "core/io/resource.h"
#include "core/object/callable_mp.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/label.h"
#include "scene/gui/margin_container.h"
#include "scene/gui/panel_container.h"
#include "scene/main/node.h"

void PinnedInspector::_bind_methods() {
	ADD_SIGNAL(MethodInfo("object_gone"));
}

void PinnedInspector::_object_gone() {
	object_id = ObjectID();
	inspector->edit(nullptr);
	emit_signal(SNAME("object_gone"));
}

void PinnedInspector::edit(Object *p_object) {
	Object *old = get_edited();
	if (Node *old_node = Object::cast_to<Node>(old)) {
		old_node->disconnect(SceneStringName(tree_exiting), callable_mp(this, &PinnedInspector::_object_gone));
	}
	keep_alive.unref();
	object_id = p_object ? p_object->get_instance_id() : ObjectID();

	if (Node *node = Object::cast_to<Node>(p_object)) {
		node->connect(SceneStringName(tree_exiting), callable_mp(this, &PinnedInspector::_object_gone), CONNECT_ONE_SHOT);
		title->set_text(vformat(TTR("Locked: %s"), node->get_name()));
	} else if (Resource *res = Object::cast_to<Resource>(p_object)) {
		keep_alive = Ref<RefCounted>(res);
		title->set_text(vformat(TTR("Locked: %s"), res->get_path().is_empty() ? res->get_class() : res->get_path().get_file()));
	} else if (p_object) {
		title->set_text(vformat(TTR("Locked: %s"), p_object->get_class()));
	} else {
		title->set_text(String());
	}
	inspector->edit(p_object);
}

Object *PinnedInspector::get_edited() const {
	return object_id.is_valid() ? ObjectDB::get_instance(object_id) : nullptr;
}

void PinnedInspector::set_title_visible(bool p_visible) {
	title->set_visible(p_visible);
}

PinnedInspector::PinnedInspector() {
	title = memnew(Label);
	title->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	add_child(title);

	inspector = EditorInspector::create_default_inspector();
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(inspector);
}

void InspectorWindow::_close() {
	queue_free();
}

void InspectorWindow::_notification(int p_what) {
	if (p_what == NOTIFICATION_POST_ENTER_TREE) {
		if (!is_connected("close_requested", callable_mp(this, &InspectorWindow::_close))) {
			connect("close_requested", callable_mp(this, &InspectorWindow::_close));
		}
	}
}

void InspectorWindow::edit(Object *p_object) {
	pinned->edit(p_object);
	if (Node *node = Object::cast_to<Node>(p_object)) {
		set_title(vformat(TTR("Inspector - %s"), node->get_name()));
	} else if (Resource *res = Object::cast_to<Resource>(p_object)) {
		set_title(vformat(TTR("Inspector - %s"), res->get_path().is_empty() ? res->get_class() : res->get_path().get_file()));
	} else {
		set_title(TTR("Inspector"));
	}
}

InspectorWindow::InspectorWindow() {
	set_title(TTR("Inspector"));
	set_wrap_controls(true);
	set_exclusive(false);

	PanelContainer *panel = memnew(PanelContainer);
	panel->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(panel);

	MarginContainer *mc = memnew(MarginContainer);
	panel->add_child(mc);

	pinned = memnew(PinnedInspector);
	pinned->set_title_visible(false);
	pinned->connect("object_gone", callable_mp(this, &InspectorWindow::_close));
	mc->add_child(pinned);
}
