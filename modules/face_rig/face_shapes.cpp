/**************************************************************************/
/*  face_shapes.cpp                                                       */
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

#include "face_shapes.h"

#include "core/os/mutex.h"
#include "core/templates/hash_map.h"

namespace FaceShapes {

static const char *const shape_names[SHAPE_MAX] = {
#define FACE_SHAPE_NAME(m_name, m_string) m_string,
	FACE_SHAPE_LIST(FACE_SHAPE_NAME)
#undef FACE_SHAPE_NAME
};

static const char *const viseme_names[VISEME_MAX] = {
	"sil", "PP", "FF", "TH", "DD", "kk", "CH", "SS", "nn", "RR", "aa", "E", "I", "O", "U"
};

// Keeps only letters and digits, lower case: "Eye_Blink.Left" -> "eyeblinkleft".
static String _squash(const String &p_name) {
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		if (is_ascii_alphanumeric_char(c)) {
			out += String::chr(is_ascii_upper_case(c) ? c + 32 : c);
		}
	}
	return out;
}

// Separators that tools put in front of the real name ("blendShape1.mouthSmile_L", "Head:jawOpen", "face/jawOpen").
static bool _is_prefix_separator(char32_t p_c) {
	return p_c == '.' || p_c == ':' || p_c == '/' || p_c == '|';
}

struct Tables {
	HashMap<String, int> shapes; // squashed alias -> Shape
	HashMap<String, int> visemes; // squashed alias -> Viseme
	int mirrored[SHAPE_MAX];

	Tables() {
		for (int i = 0; i < SHAPE_MAX; i++) {
			mirrored[i] = i;
		}
		for (int i = 0; i < SHAPE_MAX; i++) {
			const String full = _squash(shape_names[i]);
			shapes[full] = i;
			// "mouthSmile_L", "mouthSmile_R": the side as one letter.
			if (full.ends_with("left")) {
				const String base = full.substr(0, full.length() - 4);
				shapes[base + "l"] = i;
			} else if (full.ends_with("right")) {
				shapes[full.substr(0, full.length() - 5) + "r"] = i;
			}
		}
		// Every "...Left" channel has a "...Right" twin (the ARKit table lists the left one first).
		for (int i = 0; i < SHAPE_MAX; i++) {
			const String full = _squash(shape_names[i]);
			if (full.ends_with("left")) {
				const int other = _find_exact(full.substr(0, full.length() - 4) + "right");
				if (other >= 0) {
					mirrored[i] = other;
					mirrored[other] = i;
				}
			}
		}
		// Unified Expressions and Meta/SRanipal-style names that mean the same channel.
		_alias("eyeclosedleft", SHAPE_EYE_BLINK_LEFT);
		_alias("eyeclosedright", SHAPE_EYE_BLINK_RIGHT);
		_alias("eyeclosedl", SHAPE_EYE_BLINK_LEFT);
		_alias("eyeclosedr", SHAPE_EYE_BLINK_RIGHT);
		_alias("eyesclosedl", SHAPE_EYE_BLINK_LEFT);
		_alias("eyesclosedr", SHAPE_EYE_BLINK_RIGHT);
		_alias("mouthclosed", SHAPE_MOUTH_CLOSE);
		_alias("cheekpuffleft", SHAPE_CHEEK_PUFF);
		_alias("cheekpuffright", SHAPE_CHEEK_PUFF);
		_alias("cheekpuffl", SHAPE_CHEEK_PUFF);
		_alias("cheekpuffr", SHAPE_CHEEK_PUFF);
		_alias("browinnerupleft", SHAPE_BROW_INNER_UP);
		_alias("browinnerupright", SHAPE_BROW_INNER_UP);
		_alias("mouthupperupl", SHAPE_MOUTH_UPPER_UP_LEFT);
		_alias("mouthupperupr", SHAPE_MOUTH_UPPER_UP_RIGHT);

		for (int i = 0; i < VISEME_MAX; i++) {
			visemes[_squash(viseme_names[i])] = i;
		}
		_viseme_alias("ih", VISEME_I);
		_viseme_alias("oh", VISEME_O);
		_viseme_alias("ou", VISEME_U);
		_viseme_alias("silence", VISEME_SIL);
		_viseme_alias("sil", VISEME_SIL);
	}

	int _find_exact(const String &p_squashed) const {
		const HashMap<String, int>::ConstIterator it = shapes.find(p_squashed);
		return it ? it->value : -1;
	}
	void _alias(const String &p_name, Shape p_shape) {
		if (!shapes.has(p_name)) {
			shapes[p_name] = p_shape;
		}
	}
	void _viseme_alias(const String &p_name, Viseme p_viseme) {
		visemes[p_name] = p_viseme;
	}
};

static const Tables &_tables() {
	// Built once, read-only afterwards (thread safe since C++11).
	static const Tables tables;
	return tables;
}

String get_shape_name(int p_shape) {
	if (p_shape < 0 || p_shape >= SHAPE_MAX) {
		return String();
	}
	return shape_names[p_shape];
}

int get_shape_by_name(const String &p_name) {
	const Tables &t = _tables();
	const HashMap<String, int>::ConstIterator it = t.shapes.find(_squash(p_name));
	return it ? it->value : -1;
}

// Calls p_try with the squashed whole name, then with the part after each separator, longest part first
// ("blendShape1.mouthSmile_L" -> "blendshape1mouthsmilel", "mouthsmilel").
template <typename Lookup>
static int _match_with_prefixes(const String &p_name, Lookup p_lookup) {
	int r = p_lookup(_squash(p_name));
	if (r >= 0) {
		return r;
	}
	for (int i = 0; i < p_name.length(); i++) {
		if (_is_prefix_separator(p_name[i]) && i + 1 < p_name.length()) {
			r = p_lookup(_squash(p_name.substr(i + 1)));
			if (r >= 0) {
				return r;
			}
		}
	}
	return -1;
}

int match_shape(const String &p_mesh_shape_name) {
	const Tables &t = _tables();
	const int r = _match_with_prefixes(p_mesh_shape_name, [&t](const String &p_key) {
		return t._find_exact(p_key);
	});
	if (r >= 0) {
		return r;
	}
	// Names with a leading tag: "arkit_jawOpen", "bs_jawOpen", "face_jawOpen", "head_jawOpen".
	static const char *const tags[] = { "arkit", "bs", "blendshape", "face", "head", "ctrl", "morph" };
	const String squashed = _squash(p_mesh_shape_name);
	for (const char *tag : tags) {
		const String tag_s = tag;
		if (squashed.begins_with(tag_s) && squashed.length() > tag_s.length()) {
			const int found = t._find_exact(squashed.substr(tag_s.length()));
			if (found >= 0) {
				return found;
			}
		}
	}
	return -1;
}

int get_mirrored_shape(int p_shape) {
	if (p_shape < 0 || p_shape >= SHAPE_MAX) {
		return -1;
	}
	return _tables().mirrored[p_shape];
}

String get_viseme_name(int p_viseme) {
	if (p_viseme < 0 || p_viseme >= VISEME_MAX) {
		return String();
	}
	return viseme_names[p_viseme];
}

int get_viseme_by_name(const String &p_name) {
	const Tables &t = _tables();
	const HashMap<String, int>::ConstIterator it = t.visemes.find(_squash(p_name));
	return it ? it->value : -1;
}

int match_viseme(const String &p_mesh_shape_name) {
	const Tables &t = _tables();
	return _match_with_prefixes(p_mesh_shape_name, [&t](const String &p_key) {
		// Only names that say "viseme" (or VRChat's "vrc.v_pp") count; a bare "E" or "I" is not a viseme.
		String rest;
		if (p_key.begins_with("viseme")) {
			rest = p_key.substr(6);
		} else if (p_key.begins_with("vrcv")) {
			rest = p_key.substr(4);
		} else if (p_key.begins_with("v") && p_key.length() == 3) {
			rest = p_key.substr(1);
		} else {
			return -1;
		}
		const HashMap<String, int>::ConstIterator it = t.visemes.find(rest);
		return it ? it->value : -1;
	});
}

Vector<ShapeWeight> get_viseme_shapes(int p_viseme) {
	Vector<ShapeWeight> out;
	auto both = [&out](Shape p_left, Shape p_right, float p_w) {
		out.push_back({ p_left, p_w });
		out.push_back({ p_right, p_w });
	};
	switch (p_viseme) {
		case VISEME_PP: // p, b, m: lips pressed together
			both(SHAPE_MOUTH_PRESS_LEFT, SHAPE_MOUTH_PRESS_RIGHT, 0.7f);
			out.push_back({ SHAPE_MOUTH_ROLL_UPPER, 0.25f });
			out.push_back({ SHAPE_MOUTH_ROLL_LOWER, 0.25f });
			break;
		case VISEME_FF: // f, v: upper teeth on the lower lip
			out.push_back({ SHAPE_MOUTH_ROLL_LOWER, 0.65f });
			both(SHAPE_MOUTH_UPPER_UP_LEFT, SHAPE_MOUTH_UPPER_UP_RIGHT, 0.3f);
			out.push_back({ SHAPE_JAW_OPEN, 0.08f });
			break;
		case VISEME_TH:
			out.push_back({ SHAPE_JAW_OPEN, 0.15f });
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.3f);
			out.push_back({ SHAPE_TONGUE_OUT, 0.5f });
			break;
		case VISEME_DD: // t, d
			out.push_back({ SHAPE_JAW_OPEN, 0.2f });
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.2f);
			both(SHAPE_MOUTH_UPPER_UP_LEFT, SHAPE_MOUTH_UPPER_UP_RIGHT, 0.15f);
			break;
		case VISEME_KK: // k, g
			out.push_back({ SHAPE_JAW_OPEN, 0.25f });
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.2f);
			both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.15f);
			break;
		case VISEME_CH: // ch, j, sh
			out.push_back({ SHAPE_JAW_OPEN, 0.15f });
			out.push_back({ SHAPE_MOUTH_FUNNEL, 0.5f });
			out.push_back({ SHAPE_MOUTH_PUCKER, 0.3f });
			break;
		case VISEME_SS: // s, z
			out.push_back({ SHAPE_JAW_OPEN, 0.08f });
			both(SHAPE_MOUTH_SMILE_LEFT, SHAPE_MOUTH_SMILE_RIGHT, 0.25f);
			both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.2f);
			break;
		case VISEME_NN: // n, l
			out.push_back({ SHAPE_JAW_OPEN, 0.1f });
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.15f);
			both(SHAPE_MOUTH_UPPER_UP_LEFT, SHAPE_MOUTH_UPPER_UP_RIGHT, 0.1f);
			break;
		case VISEME_RR:
			out.push_back({ SHAPE_JAW_OPEN, 0.15f });
			out.push_back({ SHAPE_MOUTH_PUCKER, 0.4f });
			out.push_back({ SHAPE_MOUTH_FUNNEL, 0.25f });
			break;
		case VISEME_AA: // "a" as in father
			out.push_back({ SHAPE_JAW_OPEN, 0.7f });
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.3f);
			both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.1f);
			break;
		case VISEME_E:
			out.push_back({ SHAPE_JAW_OPEN, 0.3f });
			both(SHAPE_MOUTH_SMILE_LEFT, SHAPE_MOUTH_SMILE_RIGHT, 0.35f);
			both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.3f);
			both(SHAPE_MOUTH_LOWER_DOWN_LEFT, SHAPE_MOUTH_LOWER_DOWN_RIGHT, 0.2f);
			break;
		case VISEME_I: // "ee", "ih"
			out.push_back({ SHAPE_JAW_OPEN, 0.2f });
			both(SHAPE_MOUTH_SMILE_LEFT, SHAPE_MOUTH_SMILE_RIGHT, 0.4f);
			both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.35f);
			break;
		case VISEME_O:
			out.push_back({ SHAPE_JAW_OPEN, 0.4f });
			out.push_back({ SHAPE_MOUTH_FUNNEL, 0.7f });
			out.push_back({ SHAPE_MOUTH_PUCKER, 0.3f });
			break;
		case VISEME_U:
			out.push_back({ SHAPE_JAW_OPEN, 0.15f });
			out.push_back({ SHAPE_MOUTH_PUCKER, 0.8f });
			out.push_back({ SHAPE_MOUTH_FUNNEL, 0.4f });
			break;
		default:
			break;
	}
	return out;
}

Vector<String> get_preset_names() {
	Vector<String> out;
	for (const char *n : { "neutral", "happy", "sad", "angry", "surprised", "disgusted", "fearful", "contempt", "smirk", "thinking" }) {
		out.push_back(n);
	}
	return out;
}

Vector<ShapeWeight> get_preset(const String &p_name) {
	Vector<ShapeWeight> out;
	auto both = [&out](Shape p_left, Shape p_right, float p_w) {
		out.push_back({ p_left, p_w });
		out.push_back({ p_right, p_w });
	};
	if (p_name == "happy") {
		both(SHAPE_MOUTH_SMILE_LEFT, SHAPE_MOUTH_SMILE_RIGHT, 0.75f);
		both(SHAPE_CHEEK_SQUINT_LEFT, SHAPE_CHEEK_SQUINT_RIGHT, 0.45f);
		both(SHAPE_EYE_SQUINT_LEFT, SHAPE_EYE_SQUINT_RIGHT, 0.3f);
		both(SHAPE_MOUTH_UPPER_UP_LEFT, SHAPE_MOUTH_UPPER_UP_RIGHT, 0.15f);
	} else if (p_name == "sad") {
		out.push_back({ SHAPE_BROW_INNER_UP, 0.75f });
		both(SHAPE_MOUTH_FROWN_LEFT, SHAPE_MOUTH_FROWN_RIGHT, 0.6f);
		both(SHAPE_BROW_DOWN_LEFT, SHAPE_BROW_DOWN_RIGHT, 0.2f);
		out.push_back({ SHAPE_MOUTH_SHRUG_LOWER, 0.3f });
		both(SHAPE_EYE_SQUINT_LEFT, SHAPE_EYE_SQUINT_RIGHT, 0.15f);
	} else if (p_name == "angry") {
		both(SHAPE_BROW_DOWN_LEFT, SHAPE_BROW_DOWN_RIGHT, 0.85f);
		both(SHAPE_EYE_SQUINT_LEFT, SHAPE_EYE_SQUINT_RIGHT, 0.4f);
		both(SHAPE_NOSE_SNEER_LEFT, SHAPE_NOSE_SNEER_RIGHT, 0.4f);
		both(SHAPE_MOUTH_PRESS_LEFT, SHAPE_MOUTH_PRESS_RIGHT, 0.5f);
		both(SHAPE_MOUTH_FROWN_LEFT, SHAPE_MOUTH_FROWN_RIGHT, 0.3f);
		out.push_back({ SHAPE_JAW_FORWARD, 0.15f });
	} else if (p_name == "surprised") {
		out.push_back({ SHAPE_BROW_INNER_UP, 0.9f });
		both(SHAPE_BROW_OUTER_UP_LEFT, SHAPE_BROW_OUTER_UP_RIGHT, 0.8f);
		both(SHAPE_EYE_WIDE_LEFT, SHAPE_EYE_WIDE_RIGHT, 0.85f);
		out.push_back({ SHAPE_JAW_OPEN, 0.5f });
		out.push_back({ SHAPE_MOUTH_FUNNEL, 0.2f });
	} else if (p_name == "disgusted") {
		both(SHAPE_NOSE_SNEER_LEFT, SHAPE_NOSE_SNEER_RIGHT, 0.8f);
		both(SHAPE_MOUTH_UPPER_UP_LEFT, SHAPE_MOUTH_UPPER_UP_RIGHT, 0.55f);
		both(SHAPE_BROW_DOWN_LEFT, SHAPE_BROW_DOWN_RIGHT, 0.4f);
		both(SHAPE_EYE_SQUINT_LEFT, SHAPE_EYE_SQUINT_RIGHT, 0.3f);
		both(SHAPE_MOUTH_FROWN_LEFT, SHAPE_MOUTH_FROWN_RIGHT, 0.3f);
		out.push_back({ SHAPE_JAW_OPEN, 0.06f });
	} else if (p_name == "fearful") {
		out.push_back({ SHAPE_BROW_INNER_UP, 0.85f });
		both(SHAPE_BROW_OUTER_UP_LEFT, SHAPE_BROW_OUTER_UP_RIGHT, 0.4f);
		both(SHAPE_EYE_WIDE_LEFT, SHAPE_EYE_WIDE_RIGHT, 0.85f);
		both(SHAPE_MOUTH_STRETCH_LEFT, SHAPE_MOUTH_STRETCH_RIGHT, 0.5f);
		both(SHAPE_MOUTH_FROWN_LEFT, SHAPE_MOUTH_FROWN_RIGHT, 0.2f);
		out.push_back({ SHAPE_JAW_OPEN, 0.25f });
	} else if (p_name == "contempt") {
		out.push_back({ SHAPE_MOUTH_SMILE_LEFT, 0.55f });
		out.push_back({ SHAPE_MOUTH_DIMPLE_LEFT, 0.5f });
		out.push_back({ SHAPE_EYE_SQUINT_LEFT, 0.25f });
		out.push_back({ SHAPE_BROW_DOWN_RIGHT, 0.2f });
	} else if (p_name == "smirk") {
		out.push_back({ SHAPE_MOUTH_SMILE_RIGHT, 0.6f });
		out.push_back({ SHAPE_MOUTH_DIMPLE_RIGHT, 0.35f });
		out.push_back({ SHAPE_CHEEK_SQUINT_RIGHT, 0.25f });
		out.push_back({ SHAPE_BROW_OUTER_UP_LEFT, 0.3f });
	} else if (p_name == "thinking") {
		out.push_back({ SHAPE_BROW_OUTER_UP_LEFT, 0.5f });
		out.push_back({ SHAPE_BROW_DOWN_RIGHT, 0.35f });
		out.push_back({ SHAPE_MOUTH_PRESS_LEFT, 0.3f });
		out.push_back({ SHAPE_MOUTH_RIGHT, 0.3f });
		out.push_back({ SHAPE_EYE_LOOK_UP_LEFT, 0.3f });
		out.push_back({ SHAPE_EYE_LOOK_UP_RIGHT, 0.3f });
	}
	return out;
}

bool has_preset(const String &p_name) {
	for (const String &n : get_preset_names()) {
		if (n == p_name) {
			return true;
		}
	}
	return false;
}

} //namespace FaceShapes
