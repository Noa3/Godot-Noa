/**************************************************************************/
/*  project_quick_create.h                                                */
/**************************************************************************/

#pragma once

#include "core/string/ustring.h"

// Unity-style "Create" entries of the Project window: the file is created at once with a default name
// and the Project window then starts renaming it in place.
namespace ProjectQuickCreate {

enum Kind {
	KIND_FOLDER,
	KIND_GDSCRIPT,
	KIND_CSHARP_SCRIPT,
	KIND_SCENE,
	KIND_MATERIAL,
	KIND_SHADER,
	KIND_ANIMATION,
	KIND_MAX,
};

const char *get_label(Kind p_kind);
const char *get_icon(Kind p_kind);
bool is_available(Kind p_kind);

// Creates the file or folder in p_folder (res://...). Returns its path (folders end with "/"), or "" on failure.
String create(Kind p_kind, const String &p_folder);

} // namespace ProjectQuickCreate
