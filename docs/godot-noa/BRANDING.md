# GodotN branding

- **Colours:** dark grey stays the base colour of the editor. The accent colour is gold `#FFC445` (`Color(1.0, 0.77, 0.27)`). The original blue is still available as the editor preset **Godot Blue** (Editor Settings > Interface > Theme > Color Preset). Changed in `editor/themes/editor_theme_manager.cpp` and `editor/settings/editor_settings.cpp`.
- **Logo:** a golden, angular cat head with the lettering `GodotN` (Inter Bold; generated with `tools/godot-noa/branding/make_wordmark.py`). Sources: `misc/logo/*.svg`. Editor icons: `editor/icons/{Godot,GodotFile,GodotMonochrome,Logo,TitleBarLogo}.svg`. Other places: `main/splash.png`, `main/app_icon.png`, `platform/windows/godot*.ico`.
- **Other platforms:** Android (`mipmap` icons, splash), macOS/iOS (`.icns`, `GodotLG.icon`, splash), document icons (`misc/dist/document_icons`), web logo (`misc/dist/html`), default project icon. Linux uses `misc/logo/icon.svg` and `main/app_icon.png`.
- **Deliberately unchanged:** icons like `EmbedFloating.svg` that use the old Godot blue as a colour (not a logo).
- **Licence:** see `misc/logo/LICENSE.txt` (CC BY 4.0 for the taken-over tagline outline, Inter font under OFL).

## Name (GodotN)

- **Product name:** the engine is called **GodotN** (formerly "Godot-Noa"). The name comes from `version.py` (`name`) and so appears in the window title, the project manager, the console header, the Windows file properties and the default name of an Android export without a project name.
- **Deliberately unchanged** (projects, settings or drivers depend on them): `short_name = "godot"` (executable, config folder, `user://` path), the `.godot` project folder and `project.godot` keys such as `godot_noa/...`, package IDs (`org.godotengine.*`), the Vulkan engine name "Godot Engine" (drivers recognise their engine-specific workarounds by it), the repository address `github.com/Noa3/Godot-Noa`, the folders `docs/godot-noa`, `tools/godot-noa`, `misc/noa` and `editor/translations/godot_noa`.
- **Re-setting the lettering:** `python3 tools/godot-noa/branding/make_wordmark.py --from-text GodotN --to-text <new name>` replaces the lettering in all logo SVGs and redraws `logo.png`, `logo_outlined.png`, `main/splash.png` and its copies (Android VR, iOS). It needs `pip install fonttools brotli cairosvg pillow numpy`. `logo.png` stays a palette PNG because `tests/core/io/test_pck_packer.cpp` checks the size of the pack (18000 to 27000 bytes).
- **Legal:** the name is not a Godot trademark; notes on the trademark and the logo are in `docs/godot-noa/NAMING.md`.
