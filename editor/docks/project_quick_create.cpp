/**************************************************************************/
/*  project_quick_create.cpp                                              */
/**************************************************************************/

#include "project_quick_create.h"

#include "core/io/dir_access.h"
#include "core/io/resource_saver.h"
#include "core/object/script_language.h"
#include "scene/main/node.h"
#include "scene/resources/animation.h"
#include "scene/resources/material.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/shader.h"

namespace ProjectQuickCreate {

static ScriptLanguage *_find_language(const String &p_name) {
	for (int i = 0; i < ScriptServer::get_language_count(); i++) {
		if (ScriptServer::get_language(i)->get_name() == p_name) {
			return ScriptServer::get_language(i);
		}
	}
	return nullptr;
}

const char *get_label(Kind p_kind) {
	switch (p_kind) {
		case KIND_FOLDER:
			return TTRC("Folder");
		case KIND_GDSCRIPT:
			return TTRC("GDScript");
		case KIND_CSHARP_SCRIPT:
			return TTRC("C# Script");
		case KIND_SCENE:
			return TTRC("Scene (Prefab)");
		case KIND_MATERIAL:
			return TTRC("Material");
		case KIND_SHADER:
			return TTRC("Shader");
		case KIND_ANIMATION:
			return TTRC("Animation");
		default:
			return "";
	}
}

const char *get_icon(Kind p_kind) {
	switch (p_kind) {
		case KIND_FOLDER:
			return "Folder";
		case KIND_GDSCRIPT:
		case KIND_CSHARP_SCRIPT:
			return "Script";
		case KIND_SCENE:
			return "PackedScene";
		case KIND_MATERIAL:
			return "StandardMaterial3D";
		case KIND_SHADER:
			return "Shader";
		case KIND_ANIMATION:
			return "Animation";
		default:
			return "Object";
	}
}

bool is_available(Kind p_kind) {
	switch (p_kind) {
		case KIND_GDSCRIPT:
			return _find_language("GDScript") != nullptr;
		case KIND_CSHARP_SCRIPT:
			return _find_language("C#") != nullptr;
		default:
			return true;
	}
}

static String _unique_path(const String &p_folder, const String &p_base, const String &p_extension) {
	Ref<DirAccess> da = DirAccess::create_for_path(p_folder);
	for (int i = 0;; i++) {
		String name = i == 0 ? p_base : vformat("%s %d", p_base, i);
		if (!p_extension.is_empty()) {
			name += "." + p_extension;
		}
		const String path = p_folder.path_join(name);
		if (!da->file_exists(path) && !da->dir_exists(path)) {
			return path;
		}
	}
}

static String _class_name_for(const String &p_path) {
	String base = p_path.get_file().get_basename().replace(" ", "");
	return base.is_valid_identifier() ? base : String("NewScript");
}

String create(Kind p_kind, const String &p_folder) {
	String folder = p_folder;
	if (!folder.ends_with("/")) {
		folder += "/";
	}
	Ref<Resource> res;
	String path;

	switch (p_kind) {
		case KIND_FOLDER: {
			path = _unique_path(folder, "New Folder", "");
			Ref<DirAccess> da = DirAccess::create_for_path(folder);
			if (da->make_dir(path) != OK) {
				return String();
			}
			return path + "/";
		}
		case KIND_GDSCRIPT:
		case KIND_CSHARP_SCRIPT: {
			ScriptLanguage *lang = _find_language(p_kind == KIND_GDSCRIPT ? "GDScript" : "C#");
			if (!lang) {
				return String();
			}
			path = _unique_path(folder, p_kind == KIND_GDSCRIPT ? "NewScript" : "NewBehaviourScript", lang->get_extension());
			Vector<ScriptLanguage::ScriptTemplate> templates = lang->get_built_in_templates("Node");
			String content;
			if (!templates.is_empty()) {
				content = templates[0].content;
			}
			res = lang->make_template(content, _class_name_for(path), "Node");
			if (res.is_null()) {
				return String();
			}
		} break;
		case KIND_SCENE: {
			path = _unique_path(folder, "New Scene", "tscn");
			Node *node = memnew(Node);
			node->set_name(_class_name_for(path));
			Ref<PackedScene> scene;
			scene.instantiate();
			scene->pack(node);
			memdelete(node);
			res = scene;
		} break;
		case KIND_MATERIAL: {
			path = _unique_path(folder, "New Material", "tres");
			Ref<StandardMaterial3D> mat;
			mat.instantiate();
			res = mat;
		} break;
		case KIND_SHADER: {
			path = _unique_path(folder, "New Shader", "gdshader");
			Ref<Shader> shader;
			shader.instantiate();
			shader->set_code("shader_type spatial;\n\nvoid fragment() {\n\t// Called for every pixel the material is visible on.\n}\n");
			res = shader;
		} break;
		case KIND_ANIMATION: {
			path = _unique_path(folder, "New Animation", "tres");
			Ref<Animation> anim;
			anim.instantiate();
			res = anim;
		} break;
		default:
			return String();
	}

	if (ResourceSaver::save(res, path) != OK) {
		return String();
	}
	return path;
}

} // namespace ProjectQuickCreate
