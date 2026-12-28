# GodotN Branding

- **Farben:** Dunkelgrau bleibt die Basisfarbe des Editors. Die Akzentfarbe ist Gold `#FFC445` (`Color(1.0, 0.77, 0.27)`).
  Das ursprüngliche Blau gibt es weiter als Editor-Preset **Godot Blue** (Editor-Einstellungen > Interface > Theme > Color Preset).
  Geändert in `editor/themes/editor_theme_manager.cpp` und `editor/settings/editor_settings.cpp`.
- **Logo:** goldener, eckiger Katzenkopf mit der Schrift `GodotN` (Inter Bold; erzeugt mit `tools/godot-noa/branding/make_wordmark.py`). Quellen: `misc/logo/*.svg`.
  Editor-Icons: `editor/icons/{Godot,GodotFile,GodotMonochrome,Logo,TitleBarLogo}.svg`.
  Weitere Stellen: `main/splash.png`, `main/app_icon.png`, `platform/windows/godot*.ico`.
- **Weitere Plattformen:** Android (`mipmap`-Icons, Splash), macOS/iOS (`.icns`, `GodotLG.icon`, Splash), Dokument-Icons (`misc/dist/document_icons`), Web-Logo (`misc/dist/html`), Standard-Projekt-Icon. Linux nutzt `misc/logo/icon.svg` und `main/app_icon.png`.
- **Bewusst unverändert:** Icons wie `EmbedFloating.svg`, die das alte Godot-Blau als Farbe nutzen (kein Logo).
- **Lizenz:** siehe `misc/logo/LICENSE.txt` (CC BY 4.0 für den übernommenen Tagline-Umriss, Inter-Schrift unter OFL).

## Name (GodotN)

- **Produktname:** die Engine heißt **GodotN** (vorher "Godot-Noa"). Der Name kommt aus `version.py` (`name`) und erscheint damit im Fenstertitel, im Projektmanager, in der Konsolenkopfzeile, in den Windows-Dateieigenschaften und im Standard-Namen eines Android-Exports ohne Projektnamen.
- **Bewusst unverändert** (hängen Projekte, Einstellungen oder Treiber dran): `short_name = "godot"` (Programmdatei, Konfigurationsordner, `user://`-Pfad), `.godot`-Projektordner und `project.godot`-Schlüssel wie `godot_noa/...`, Paket-IDs (`org.godotengine.*`), der Vulkan-Engine-Name "Godot Engine" (Treiber erkennen ihre Engine-Sonderfälle daran), die Repository-Adresse `github.com/Noa3/Godot-Noa`, die Ordner `docs/godot-noa`, `tools/godot-noa`, `misc/noa` und `editor/translations/godot_noa`.
- **Schriftzug neu setzen:** `python3 tools/godot-noa/branding/make_wordmark.py --from-text GodotN --to-text <neuer Name>` ersetzt den Schriftzug in allen Logo-SVGs und zeichnet `logo.png`, `logo_outlined.png`, `main/splash.png` und dessen Kopien (Android-VR, iOS) neu. Es braucht `pip install fonttools brotli cairosvg pillow numpy`. `logo.png` bleibt ein Paletten-PNG, weil `tests/core/io/test_pck_packer.cpp` die Größe des Packs prüft (18000 bis 27000 Bytes).
- **Rechtliches:** der Name ist keine Godot-Marke; Hinweise zur Marke und zum Logo stehen in `docs/godot-noa/NAMING.md`.
