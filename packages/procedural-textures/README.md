# Procedural textures (package)

Material Maker compatible texture graphs that a game turns into textures while loading, or that
are baked to normal image files. Optional: nothing of this is in the editor or in a game that does
not install it.

Install: copy `addons/noa_textures` into the project, enable the plug-in under
Project > Project Settings > Plug-ins. The plug-in registers the autoloads.

Documentation: `docs/godot-noa/PROCEDURAL_TEXTURES.md` in the repository root.

This folder is also a Godot project (open it with the editor, or run the tests):

    godot --path packages/procedural-textures -- nodes examples queue cache determinism tiling minified

Licence of the Material Maker parts: `addons/noa_textures/LICENSE-MATERIAL-MAKER.md`.
