/**************************************************************************/
/*  script_encryption_key_markers.h                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT-NOA                                  */
/**************************************************************************/

#pragma once

#include <cstdint>

// Godot-Noa: the official export templates are built with a zero-filled
// script encryption key (see core/core_builders.py, encryption_key_builder),
// so a project can only use PCK/script encryption if the developer compiles
// their own templates with SCRIPT_AES256_ENCRYPTION_KEY set, matching the
// key entered in the export preset.
//
// To avoid requiring every developer to compile their own templates, the
// editor's export step can instead patch a per-project key directly into an
// official, unmodified template binary before it is exported. To find the
// right 32 bytes reliably (and not some unrelated run of zero bytes in the
// binary), the generated key block is wrapped in two fixed marker sequences
// that are kept contiguous with it (see core/core_builders.py). The markers
// are not secret; they only need to be a byte sequence unlikely to occur by
// chance elsewhere in the binary.
//
// Both the template-generation code (core/core_builders.py) and the editor
// code that searches for this block (editor/export/editor_export_platform_pc.cpp)
// must agree on these values. If you change them, update both places and
// mark the change clearly, since templates built before and after the
// change are no longer compatible with each other's editor version.
namespace GodotNoaExportKey {

inline constexpr int KEY_SIZE = 32;
inline constexpr int MARKER_SIZE = 16;
inline constexpr int BLOCK_SIZE = MARKER_SIZE + KEY_SIZE + MARKER_SIZE;

inline constexpr uint8_t MARKER_BEGIN[MARKER_SIZE] = {
	0x47, 0x4e, 0x6f, 0x61, 0x4b, 0x65, 0x79, 0x42,
	0x65, 0x67, 0x69, 0x6e, 0xa5, 0x5a, 0x3c, 0x01
};

inline constexpr uint8_t MARKER_END[MARKER_SIZE] = {
	0x47, 0x4e, 0x6f, 0x61, 0x4b, 0x65, 0x79, 0x45,
	0x6e, 0x64, 0x00, 0x00, 0x99, 0x36, 0xc2, 0x5e
};

} //namespace GodotNoaExportKey
