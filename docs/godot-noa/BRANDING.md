# Godot-Noa Branding

- **Farben:** Dunkelgrau bleibt die Basisfarbe des Editors. Die Akzentfarbe ist Gold `#FFC445` (`Color(1.0, 0.77, 0.27)`).
  Das ursprüngliche Blau gibt es weiter als Editor-Preset **Godot Blue** (Editor-Einstellungen > Interface > Theme > Color Preset).
  Geändert in `editor/themes/editor_theme_manager.cpp` und `editor/settings/editor_settings.cpp`.
- **Logo:** goldener, eckiger Katzenkopf mit der Schrift `GODOT-NOA`. Quellen: `misc/logo/*.svg`.
  Editor-Icons: `editor/icons/{Godot,GodotFile,GodotMonochrome,Logo,TitleBarLogo}.svg`.
  Weitere Stellen: `main/splash.png`, `main/app_icon.png`, `platform/windows/godot*.ico`.
- **Weitere Plattformen:** Android (`mipmap`-Icons, Splash), macOS/iOS (`.icns`, `GodotLG.icon`, Splash), Dokument-Icons (`misc/dist/document_icons`), Web-Logo (`misc/dist/html`), Standard-Projekt-Icon. Linux nutzt `misc/logo/icon.svg` und `main/app_icon.png`.
- **Bewusst unverändert:** Icons wie `EmbedFloating.svg`, die das alte Godot-Blau als Farbe nutzen (kein Logo).
- **Lizenz:** siehe `misc/logo/LICENSE.txt` (CC BY 4.0 für den übernommenen Tagline-Umriss, Inter-Schrift unter OFL).
