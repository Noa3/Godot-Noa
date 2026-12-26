# LOD Kit

Entfernungsstufen für Wälder und andere Mengen gleicher Objekte. Ein Modell wird einmal zu einem **Oktaeder-Impostor** gebacken (64 Ansichten von oben und allen Seiten auf einem Atlas). Nah am Betrachter zeichnet das Paket das echte Modell, weit weg nur noch ein Viereck mit dem passenden Bild. Dazwischen blenden beide Stufen mit einem Punktraster ineinander über, jedes Pixel gehört genau einer Stufe: keine doppelten Bäume, keine Löcher, kein Springen.

Nur GDScript und Shader, läuft in jedem Build von Godot-Noa. Nichts davon ist C#.

## Installieren

1. Im Paketmanager **LOD Kit** wählen (Ordner `res://addons/lod_kit`).
2. Einmal unter Projekt > Projekteinstellungen > Plugins **LOD Kit** einschalten. Das Plugin trägt den Shader-Parameter `lod_camera` in die Projekteinstellungen ein, damit er vor dem ersten Shader existiert.

## Benutzen

```gdscript
# 1. Die Modelle als Szenenwurzeln (MeshInstance3D und Unterknoten). Pro Variante ein Impostor.
var atlas: ImpostorAtlas = await ImpostorBaker.bake(self, [tree_a, tree_b, tree_c])
atlas.save_to("res://trees_atlas.res")        # optional: einmal backen, später laden

# 2. Der Wald: das nahe Modell mit Überblend-Material, dazu die Transformationen.
var forest := LodForest.new()
forest.atlas = atlas
forest.near_meshes = [
    LodForest.convert_mesh(mesh_a, 12.0),      # zweiter Wert: Höhe des Modells in Metern
    LodForest.convert_mesh(mesh_b, 9.0),
    LodForest.convert_mesh(mesh_c, 15.0),
]
add_child(forest)
forest.build(transforms, variants)             # Array[Transform3D], PackedInt32Array (Variante je Baum)
```

`LodForest` sortiert die Bäume in Würfel von 128 m (pro Variante und Stufe ein MultiMesh mit Sichtbarkeitsbereich) und schreibt jeden Frame die Kameraposition in `lod_camera`. Wer ohne `LodForest` zeichnet, ruft `LodGlobals.set_camera(position)` selbst auf.

| Einstellung | Bedeutung |
| --- | --- |
| `switch_start` / `switch_end` | Bereich der Überblendung für einen 25 m hohen Baum (Standard 130 / 150). Höhere Bäume wechseln später, niedrigere früher (Faktor 0,35 bis 1,6). |
| `far_start` / `far_end` | Ab hier blenden die Impostoren aus (0 = nie). |
| `chunk_size` | Seitenlänge eines Würfels. |
| `near_casts_shadows` | Das nahe Modell wirft Schatten, Impostoren nie. |
| `debug_tint` | Färbt die Impostoren rot, um zu sehen, wo sie gezeichnet werden (Taste `I` in der Demo). |

Die Beispielszene `addons/lod_kit/demo/lod_demo.tscn` backt beim Start drei Bäume (Karten mit gemaltem Blatt, keine fremden Dateien) und setzt 4000 davon über 1,6 km. Aufruf mit `--shot=bild.png` speichert ein Bild und beendet, `--tint` färbt die Impostoren, `--switch=20` verlegt den Wechsel nach vorn.

## Grenzen

* Gebacken werden StandardMaterial3D-Oberflächen (Albedo, Farbe, Alpha-Scissor, Normal-Map). Eigene Shader müssen über den Parameter `material_converter` von `ImpostorBaker.bake` in ein Aufnahme-Material übersetzt werden.
* Der Atlas ist unkomprimiert: etwa 10 MB pro Variante bei 8 x 8 Ansichten mit 128 Pixeln. Er gehört nicht ins Repository, sondern wird gebacken oder als `.res` gespeichert.
* Höchstens 64 Varianten pro Atlas.
* Die Impostoren schwingen nicht im Wind und werfen keinen Schatten.
* Das nahe Material (`lod_near.gdshader`) kann Albedo-Textur, Normal-Map, Roughness, Metallic, Vertexfarbe und Alpha-Scissor. Mehr nicht.

## Herkunft

Die Mathematik und die Shader stammen aus einem eigenen Spiel des Autors und sind hier allgemein neu geschrieben, ohne Abhängigkeit von dessen Beleuchtung, Wind oder Daten. Kein Code und keine Dateien von Dritten.

## Prüfen

```
godot --headless --path misc/noa/packages/lod_kit -s tests/run.gd
```

Gibt `RESULT: PASS` aus. Das prüft die Rechenseite (Ansichtsrichtungen und ihre Umkehrung, Bänder und Raster, Kameraausrichtung). Was die Grafikkarte zeichnet, prüft man mit der Demo-Szene.
