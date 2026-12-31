/**************************************************************************/
/*  face_shapes.h                                                         */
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

#pragma once

#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

// Godot-Noa: the 52 face channels of Apple's ARKit (the de facto standard for facial blend shapes: Ready Player Me,
// MetaHuman exports, Blender add-ons, Live Link Face, VRChat-style avatars and most face-capture tools use them), the
// 15 visemes of the Oculus lip-sync set, how a mesh's own shape names are matched to them, and ready-made expressions.
// Only the names and the numbers of this table are taken from public conventions; the preset weights are our own.
#define FACE_SHAPE_LIST(X) \
	X(EYE_BLINK_LEFT, "eyeBlinkLeft") \
	X(EYE_LOOK_DOWN_LEFT, "eyeLookDownLeft") \
	X(EYE_LOOK_IN_LEFT, "eyeLookInLeft") \
	X(EYE_LOOK_OUT_LEFT, "eyeLookOutLeft") \
	X(EYE_LOOK_UP_LEFT, "eyeLookUpLeft") \
	X(EYE_SQUINT_LEFT, "eyeSquintLeft") \
	X(EYE_WIDE_LEFT, "eyeWideLeft") \
	X(EYE_BLINK_RIGHT, "eyeBlinkRight") \
	X(EYE_LOOK_DOWN_RIGHT, "eyeLookDownRight") \
	X(EYE_LOOK_IN_RIGHT, "eyeLookInRight") \
	X(EYE_LOOK_OUT_RIGHT, "eyeLookOutRight") \
	X(EYE_LOOK_UP_RIGHT, "eyeLookUpRight") \
	X(EYE_SQUINT_RIGHT, "eyeSquintRight") \
	X(EYE_WIDE_RIGHT, "eyeWideRight") \
	X(JAW_FORWARD, "jawForward") \
	X(JAW_LEFT, "jawLeft") \
	X(JAW_RIGHT, "jawRight") \
	X(JAW_OPEN, "jawOpen") \
	X(MOUTH_CLOSE, "mouthClose") \
	X(MOUTH_FUNNEL, "mouthFunnel") \
	X(MOUTH_PUCKER, "mouthPucker") \
	X(MOUTH_LEFT, "mouthLeft") \
	X(MOUTH_RIGHT, "mouthRight") \
	X(MOUTH_SMILE_LEFT, "mouthSmileLeft") \
	X(MOUTH_SMILE_RIGHT, "mouthSmileRight") \
	X(MOUTH_FROWN_LEFT, "mouthFrownLeft") \
	X(MOUTH_FROWN_RIGHT, "mouthFrownRight") \
	X(MOUTH_DIMPLE_LEFT, "mouthDimpleLeft") \
	X(MOUTH_DIMPLE_RIGHT, "mouthDimpleRight") \
	X(MOUTH_STRETCH_LEFT, "mouthStretchLeft") \
	X(MOUTH_STRETCH_RIGHT, "mouthStretchRight") \
	X(MOUTH_ROLL_LOWER, "mouthRollLower") \
	X(MOUTH_ROLL_UPPER, "mouthRollUpper") \
	X(MOUTH_SHRUG_LOWER, "mouthShrugLower") \
	X(MOUTH_SHRUG_UPPER, "mouthShrugUpper") \
	X(MOUTH_PRESS_LEFT, "mouthPressLeft") \
	X(MOUTH_PRESS_RIGHT, "mouthPressRight") \
	X(MOUTH_LOWER_DOWN_LEFT, "mouthLowerDownLeft") \
	X(MOUTH_LOWER_DOWN_RIGHT, "mouthLowerDownRight") \
	X(MOUTH_UPPER_UP_LEFT, "mouthUpperUpLeft") \
	X(MOUTH_UPPER_UP_RIGHT, "mouthUpperUpRight") \
	X(BROW_DOWN_LEFT, "browDownLeft") \
	X(BROW_DOWN_RIGHT, "browDownRight") \
	X(BROW_INNER_UP, "browInnerUp") \
	X(BROW_OUTER_UP_LEFT, "browOuterUpLeft") \
	X(BROW_OUTER_UP_RIGHT, "browOuterUpRight") \
	X(CHEEK_PUFF, "cheekPuff") \
	X(CHEEK_SQUINT_LEFT, "cheekSquintLeft") \
	X(CHEEK_SQUINT_RIGHT, "cheekSquintRight") \
	X(NOSE_SNEER_LEFT, "noseSneerLeft") \
	X(NOSE_SNEER_RIGHT, "noseSneerRight") \
	X(TONGUE_OUT, "tongueOut")

namespace FaceShapes {

enum Shape {
#define FACE_SHAPE_ENUM(m_name, m_string) SHAPE_##m_name,
	FACE_SHAPE_LIST(FACE_SHAPE_ENUM)
#undef FACE_SHAPE_ENUM
			SHAPE_MAX
};

// The 15 visemes of the Oculus lip-sync set (also used by Ready Player Me and many voice tools).
enum Viseme {
	VISEME_SIL,
	VISEME_PP,
	VISEME_FF,
	VISEME_TH,
	VISEME_DD,
	VISEME_KK,
	VISEME_CH,
	VISEME_SS,
	VISEME_NN,
	VISEME_RR,
	VISEME_AA,
	VISEME_E,
	VISEME_I,
	VISEME_O,
	VISEME_U,
	VISEME_MAX
};

struct ShapeWeight {
	Shape shape;
	float weight;
};

// The ARKit name of a channel ("jawOpen"), or an empty string for an invalid index.
String get_shape_name(int p_shape);
// The channel for an ARKit name (case does not matter), or -1.
int get_shape_by_name(const String &p_name);
// Matches a name that a modeling tool wrote ("mouthSmile_L", "blendShape1.JawOpen", "Eye_Blink_Right", the Unified
// Expressions names "EyeClosedLeft") to a channel, or -1. Visemes are not channels, see match_viseme().
int match_shape(const String &p_mesh_shape_name);

// The mirrored channel ("mouthSmileLeft" <-> "mouthSmileRight"), or the same channel when it has no side.
int get_mirrored_shape(int p_shape);

String get_viseme_name(int p_viseme);
int get_viseme_by_name(const String &p_name);
// Matches "viseme_PP", "Viseme_aa", "vrc.v_pp", "v_PP" to a viseme, or -1.
int match_viseme(const String &p_mesh_shape_name);
// The channels (and weights) that stand in for a viseme when the mesh has no shape of its own for it.
Vector<ShapeWeight> get_viseme_shapes(int p_viseme);

// Names of the built-in expressions, in display order: neutral, happy, sad, angry, surprised, disgusted, fearful,
// contempt, smirk, thinking.
Vector<String> get_preset_names();
// The weights of a built-in expression, empty for an unknown name (and for "neutral", which is all zero).
Vector<ShapeWeight> get_preset(const String &p_name);
bool has_preset(const String &p_name);

} //namespace FaceShapes
