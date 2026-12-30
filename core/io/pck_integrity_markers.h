/**************************************************************************/
/*  pck_integrity_markers.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT-NOA                                  */
/**************************************************************************/

#pragma once

#include <cstdint>

// Godot-Noa: optional, off-by-default tamper detection for the exported
// PCK. Every export template is built with this 32-byte slot zero-filled
// (see core/core_builders.py, pck_integrity_hash_builder). If the export
// preset turns the feature on, the editor computes the SHA-256 of the
// exported .pck file and patches it into this marker-wrapped slot in the
// exported binary, the same way the script encryption key is patched (see
// core/io/script_encryption_key_markers.h for why markers are used).
//
// At startup, ProjectSettings::_load_resource_pack() recomputes the SHA-256
// of the .pck it just loaded and compares it to this slot — but only when
// the slot is not all zero, i.e. only for builds that actually used this
// feature. For every other build (the overwhelming default) this is a
// single memcmp against 32 zero bytes and nothing else happens.
//
// This only covers a separate .pck file (binary_format/embed_pck = false,
// the default for PC exports), never an embedded PCK: the hash would have
// to exclude its own storage location to avoid hashing itself, which this
// first version does not attempt. See docs/godot-noa/BUILD_PROTECTION.md.
//
// This is tamper DETECTION, not prevention: it only stops the game from
// continuing once it notices its .pck was changed after export. Nothing
// stops a determined person from also recomputing and patching the hash;
// never describe it as unbreakable.
namespace GodotNoaPckIntegrity {

inline constexpr int HASH_SIZE = 32; // SHA-256 output size.
inline constexpr int MARKER_SIZE = 16;
inline constexpr int BLOCK_SIZE = MARKER_SIZE + HASH_SIZE + MARKER_SIZE;

inline constexpr uint8_t MARKER_BEGIN[MARKER_SIZE] = {
	0x47, 0x4e, 0x6f, 0x61, 0x50, 0x63, 0x6b, 0x48,
	0x61, 0x73, 0x68, 0x42, 0x65, 0x67, 0x11, 0x7a
};

inline constexpr uint8_t MARKER_END[MARKER_SIZE] = {
	0x47, 0x4e, 0x6f, 0x61, 0x50, 0x63, 0x6b, 0x48,
	0x61, 0x73, 0x68, 0x45, 0x6e, 0x64, 0x2b, 0x8f
};

} //namespace GodotNoaPckIntegrity
