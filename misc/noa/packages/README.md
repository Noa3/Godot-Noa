# Optionale Pakete

Pakete für den Paketmanager von Godot-Noa, die nicht im Editor mitkommen. Der Entwickler wählt sie im Paketmanager under **Extensions...**, der Editor lädt das ZIP und prüft den SHA-256 aus dem Katalog. Alles darunter ist Quelltext, das ZIP und der Katalogeintrag werden daraus gebaut.

| Packet | Inhalt |
| --- | --- |
| `decal_kit` | Decals: ein Aufruf setzt Einschuss, Blut oder Fußabdruck nach Fläche und Wetter; Pool, Budget, projizierte und geschnittene Mesh-Decals, am Knochen, Spuren, Pfützen, Malen im Editor |
| `spline_kit` | Kurvenwerkzeuge auf Path3D/Curve3D: Linien und Spuren wie Unitys Line und Trail Renderer (runde Ecken und Enden, Texturmodi, auch Reifenspuren am Boden), Netze entlang einer Kurve (Straße, Zaun, Rohr, Mauer, Flussbett) mit Kollision und Abschnitten |
| `thermal_kit` | Überhitzung abfangen: Wärmestatus (Android 10+, Linux-Sensoren) oder offen als Schätzung aus den Bildzeiten, Regeln mit Schwellen und Verzögerungen, Reaktionen (3D-Auflösung, Bildrate, Qualitätsstufe, beliebige Eigenschaften, Gruppen, eigener Code), simulierte Wärme und Overlay zum Testen |
| `aseprite_import` | Importer für Aseprite-Dateien (.aseprite, .ase) als SpriteFrames: Ebenen pro Bild zusammengesetzt, Tags als Animationen (vor, zurück, Ping-Pong), Bildzeiten, Slices mit Pivot und 9-Slice-Rand |
| `psd_import` | Importer für Photoshop-Dateien (.psd) als Textur: das zusammengefasste Bild (RGB/Graustufen, 8 und 16 Bit, mit Transparenz), Ebenen als Slices (Name, Rechteck) |
| `test_framework` | Tests für GDScript wie Unitys Test Framework: `TestCase` mit `test_`-Methoden, before/after, Assertions, `await`, Überspringen, Test-Runner-Panel im Editor, Kommandozeile mit JUnit-XML für Build-Server |
| `wind_kit` | Ein Wind für Gras, Bäume, Partikel und Wasser: Windmodell mit Böenbändern, globale Shader-Parameter, fertige Gras- und Baum-Shader, Demo |
| `level_kit` | Level im Editor bauen wie mit ProBuilder: bearbeitbare Blöcke (Box, Treppe, Bogen, Tür, Zylinder), Extrudieren, Einrücken, Fasen, Schleifenschnitt, Textur pro Fläche, Kollision, Backen zu gewöhnlichen Knoten mit Lightmap-UVs |
| `cloth_kit` | Stoff für Fahnen, Umhänge, Vorhänge und Tischdecken auf dem Soft Body von Jolt: Formen, Stoffarten, Wind (auch vom Wind Kit), einfache Körperformen für Figuren, Qualitätsstufen, Schlafen und Budget |
| `soft_body_kit` | Weiches Gewebe für Figuren und Gegenstände: Wackelknochen, weiche Regionen auf dem Netz (im Editor angemalt, Gewebearten), freie Soft Bodies (Gelee, Kissen, Reifen), Kollisionskörper, Qualitätsstufen, Schlafen und Budget |
| `destruction_kit` | Dinge, die kaputtgehen: Modell einmal im Editor in Stücke schneiden, Bindungen, die bei einem Stoß reißen, Stücke, die abfallen, Grenzen für lose Stücke |
| `fluid_kit` | Flüssigkeiten in 3D und 2D auf der Grafikkarte (Position Based Fluids): Wasser, Öl, Blut, Schleim, Lava, Emitter, Abflüsse, Kollider, Auftrieb für Rigid Bodies, geglättete 3D-Oberfläche, 2D-Metaballs, Qualitätsstufen, Skript-Rückfall (CPU) |
| `git_support` | Git im Editor: Marken auf geänderten Dateien im Projektfenster, Git-Dock mit Commit, Push, Pull, Branches, Unterschieden und Verlauf; GitHub, GitLab, GitGud, Codeberg, Gitea, Bitbucket u. a. über das installierte git |

## Aufbau eines Packets

```
misc/noa/packages/<id>/
	package.json          id, Name, Version, Beschreibung, Zielordner (res://addons/<id>)
	project.godot         kleines Test- und Demo-Projekt (wird nicht ausgeliefert)
	tests/                Prüfungen (werden nicht ausgeliefert)
	addons/<id>/          das, was im ZIP landet: Skripte, Shader, README.md, Demo
```

Pakete sind GDScript und Shader ohne C#-Abhängigkeit, damit sie in jedem Build des Forks laufen, und tragen nur eigene Arbeit oder frei lizenziertes Material mit Quellenangabe (CC0 mit Link im README des Packets). Größere Texturen kommen nicht ins Repository: sie werden beim Installieren oder per Skript von ihrer CC0-Quelle geholt oder also eigener Download angeboten.

## ZIP und Katalog bauen

```bash
python3 tools/godot-noa/make_package.py          # baut ZIPs und Katalogeinträge
python3 tools/godot-noa/make_package.py --check  # prüft, dass beides zu den Quellen passt
```

Das schreibt `misc/noa/extensions/packages/<id>-<version>.zip`, den Eintrag `misc/noa/extensions/catalog/<id>.json` und nimmt ihn in `index.json` auf. Der Download-Link zeigt auf `raw.githubusercontent.com/Noa3/Godot-Noa/master/...` und gilt daher erst, wenn die Dateien auf `master` liegen. Ändert sich ein Packet, die Version in `package.json` erhöhen und neu bauen: ein ZIP mit anderem Inhalt under derselben Address würde bei jedem, der es schon geladen hat, den SHA-256 nicht mehr erfüllen.
