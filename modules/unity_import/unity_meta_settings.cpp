/**************************************************************************/
/*  unity_meta_settings.cpp                                               */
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

#include "unity_meta_settings.h"

#include "unity_import_report.h"
#include "unity_project.h"
#include "unity_script_builder.h"
#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "core/io/image.h"

namespace {

Dictionary sub(const Dictionary &p_dict, const char *p_key) {
	Variant v = p_dict.get(p_key, Variant());
	return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
}

// The importer section of a .meta file is the one named "<Something>Importer".
Dictionary importer_section(const Dictionary &p_meta, const String &p_name) {
	return sub(p_meta, p_name.utf8().get_data());
}

} // namespace

// Size of the source image of a texture (Unity's sprite rects are in these pixels). PNG headers are read directly, other formats are
// loaded; the result is remembered.
Vector2i UnityMetaSettings::source_image_size(const String &p_path) {
	static HashMap<String, Vector2i> cache;
	if (const Vector2i *c = cache.getptr(p_path)) {
		return *c;
	}
	Vector2i size;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_valid() && f->get_length() >= 24) {
		uint8_t head[24];
		f->get_buffer(head, 24);
		static const uint8_t PNG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
		if (memcmp(head, PNG, 8) == 0) {
			size.x = (head[16] << 24) | (head[17] << 16) | (head[18] << 8) | head[19];
			size.y = (head[20] << 24) | (head[21] << 16) | (head[22] << 8) | head[23];
		}
	}
	if (size == Vector2i() && f.is_valid() && !p_path.has_extension("png")) {
		f.unref();
		Ref<Image> img;
		img.instantiate();
		if (img->load(p_path) == OK) {
			size = Vector2i(img->get_width(), img->get_height());
		}
	}
	cache[p_path] = size;
	return size;
}

int64_t UnityMetaSettings::effective_max_texture_size(const Dictionary &p_importer) {
	int64_t limit = UnityYAML::to_int(p_importer.get("maxTextureSize", 0));
	Variant platforms = p_importer.get("platformSettings", Variant());
	if (platforms.get_type() == Variant::ARRAY) {
		for (const Variant &v : Array(platforms)) {
			if (v.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary d = v;
			const String target = d.get("buildTarget", "");
			if (target == "Standalone" && UnityYAML::to_int(d.get("overridden", 0)) != 0 && UnityYAML::to_int(d.get("maxTextureSize", 0)) > 0) {
				return UnityYAML::to_int(d["maxTextureSize"]);
			}
		}
	}
	return limit;
}

void UnityMetaSettings::map_texture(const Dictionary &p_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes) {
	const int type = (int)UnityYAML::to_int(p_importer.get("textureType", 0));
	const Dictionary mipmaps = sub(p_importer, "mipmaps");
	const Dictionary settings = sub(p_importer, "textureSettings");

	// Texture type: normal maps are flagged, sprites and GUI textures are 2D images (lossless, no mipmaps).
	if (type == 1) {
		r_params["compress/normal_map"] = 1; // Enable.
	}
	const bool is_2d = type == 8 || type == 2;
	if (is_2d) {
		r_params["compress/mode"] = 0;
		r_params["mipmaps/generate"] = false;
	} else if (mipmaps.has("enableMipMap")) {
		r_params["mipmaps/generate"] = UnityYAML::to_int(mipmaps["enableMipMap"], 1) != 0;
	}
	if (is_2d && UnityYAML::to_int(mipmaps.get("enableMipMap", 0)) != 0) {
		r_notes.push_back("Mipmaps were enabled in Unity but are off for a sprite/GUI texture here (switch on in the import dock if needed).");
	}

	const int64_t max_size = effective_max_texture_size(p_importer);
	if (max_size > 0) {
		r_params["process/size_limit"] = max_size;
	}
	if (p_importer.has("alphaIsTransparency")) {
		r_params["process/fix_alpha_border"] = UnityYAML::to_int(p_importer["alphaIsTransparency"]) != 0;
	}

	// Settings that Godot keeps on the user of the texture, not on the texture itself.
	if (settings.has("filterMode")) {
		const int filter = (int)UnityYAML::to_int(settings["filterMode"], 1);
		if (filter == 0) {
			r_notes.push_back("Filter mode is Point in Unity. Godot sets the filter on the node or material, not on the texture: sprites, tiles and UI images of the converted scenes get texture_filter = Nearest, other users of the texture must set it themselves.");
		}
	}
	if (settings.has("wrapU") && UnityYAML::to_int(settings["wrapU"]) != 0) {
		r_notes.push_back("Wrap mode is not Repeat in Unity. Godot sets repeat on the node or material, not on the texture.");
	}
	if (UnityYAML::to_int(p_importer.get("spriteMode", 0)) == 2) {
		r_notes.push_back("Sprite slices (Multiple mode): every sprite of the sheet is used with its own rectangle by the converted scenes; the texture file itself stays one image.");
	}
	if (type == 8) {
		const double ppu = UnityYAML::to_float(p_importer.get("spritePixelsToUnits", 100.0), 100.0);
		if (ppu != 100.0) {
			r_notes.push_back(vformat("Pixels Per Unit is %s in Unity; Godot sprites use pixels, so scale 3D/physics units accordingly.", String::num(ppu)));
		}
		const Dictionary border = sub(p_importer, "spriteBorder");
		if (UnityYAML::to_float(border.get("x", 0.0)) != 0 || UnityYAML::to_float(border.get("y", 0.0)) != 0 || UnityYAML::to_float(border.get("z", 0.0)) != 0 || UnityYAML::to_float(border.get("w", 0.0)) != 0) {
			r_notes.push_back("A 9-slice border is set in Unity; sprites and UI images of the converted scenes use it, the texture file itself has no border.");
		}
	}
	if (UnityYAML::to_int(p_importer.get("convertToNormalMap", 0)) != 0) {
		r_notes.push_back("'Create from Grayscale' (height to normal map) has no Godot counterpart.");
	}
	if (mipmaps.has("sRGBTexture") && UnityYAML::to_int(mipmaps["sRGBTexture"], 1) == 0 && type != 1) {
		r_notes.push_back("sRGB is off in Unity; Godot decides sRGB from how the texture is used (e.g. normal map or roughness slots).");
	}
}

void UnityMetaSettings::map_audio(const Dictionary &p_importer, const String &p_godot_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes) {
	const bool mono = UnityYAML::to_int(p_importer.get("forceToMono", 0)) != 0;
	if (mono) {
		if (p_godot_importer == "wav") {
			r_params["force/mono"] = true;
		} else {
			r_notes.push_back("Force To Mono has no import option for this audio format in Godot.");
		}
	}
	const Dictionary defaults = sub(p_importer, "defaultSettings");
	const int format = (int)UnityYAML::to_int(defaults.get("compressionFormat", 1), 1); // 0 PCM, 1 Vorbis, 2 ADPCM
	if (p_godot_importer == "wav") {
		if (format == 0) {
			r_params["compress/mode"] = 0;
		} else if (format == 2) {
			r_params["compress/mode"] = 1;
		}
	}
	const int load_type = (int)UnityYAML::to_int(defaults.get("loadType", 0)); // 0 decompress on load, 1 compressed in memory, 2 streaming
	if (load_type == 2) {
		r_notes.push_back("Load Type is Streaming in Unity; in Godot long music is streamed by using an OGG/MP3 stream (this file keeps Godot's default).");
	}
}

void UnityMetaSettings::map_model(const Dictionary &p_importer, HashMap<StringName, Variant> &r_params, Vector<String> &r_notes) {
	const Dictionary meshes = sub(p_importer, "meshes");
	const double scale = UnityYAML::to_float(meshes.get("globalScale", 1.0), 1.0);
	if (scale > 0.0 && scale != 1.0) {
		r_params["nodes/root_scale"] = scale;
	}
	if (meshes.has("useFileScale") && UnityYAML::to_int(meshes["useFileScale"], 1) == 0) {
		r_notes.push_back("'Convert Units' is off in Unity (file units are ignored); Godot applies the file's units.");
	}
	const int anim_type = (int)UnityYAML::to_int(p_importer.get("animationType", 2), 2); // 0 none, 1 legacy, 2 generic, 3 humanoid
	if (anim_type == 0) {
		r_params["animation/import"] = false;
	} else if (anim_type == 3) {
		// The avatar's bone assignment is turned into a Bone Map while the model imports (unity_humanoid.cpp).
		r_notes.push_back("Rig type is Humanoid in Unity; the avatar bone assignment becomes a Bone Map (muscle limits, foot IK and root motion settings are not imported).");
	}
	const Dictionary animations = sub(p_importer, "animations");
	Variant clips = animations.get("clipAnimations", Variant());
	if (clips.get_type() == Variant::ARRAY && !Array(clips).is_empty()) {
		r_notes.push_back(vformat("%d animation clip range(s) with loop settings are not applied yet.", Array(clips).size()));
	}
	if (p_importer.has("materials") && UnityYAML::to_int(sub(p_importer, "materials").get("materialImportMode", 1), 1) == 0) {
		r_notes.push_back("Materials are not imported from the model in Unity; here they come from Unity's .mat files when a scene uses the model.");
	}
	Variant externals = p_importer.get("externalObjects", Variant());
	if (externals.get_type() == Variant::ARRAY && !Array(externals).is_empty()) {
		r_notes.push_back("Material remaps (External Objects) are not applied to the model; scenes use their own material assignments.");
	}
}

void UnityMetaSettings::apply_first_import(const String &p_file, const String &p_importer, HashMap<StringName, Variant> &r_params) {
	if (!UnityImportReport::is_active()) {
		return; // Not a project converted from Unity: nothing of the module is applied.
	}
	UnityScriptBuilder::maybe_start(); // Once per session; compiles the C# scripts of the converted project.
	if (!FileAccess::exists(p_file + ".meta")) {
		return;
	}
	const Dictionary meta = UnityProject::get_meta(p_file);
	Vector<String> notes;
	if (p_importer == "texture") {
		map_texture(importer_section(meta, "TextureImporter"), r_params, notes);
	} else if (p_importer == "wav" || p_importer == "ogg_vorbis" || p_importer == "mp3") {
		map_audio(importer_section(meta, "AudioImporter"), p_importer, r_params, notes);
	} else if (p_importer == "scene") {
		map_model(importer_section(meta, "ModelImporter"), r_params, notes);
	}
	UnityImportReport::begin_file(p_file);
	for (const String &n : notes) {
		UnityImportReport::count("setting:" + n);
	}
	UnityImportReport::end_file();
}
