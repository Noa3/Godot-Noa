# Wind Kit

Ein Wind für alles, was sich bewegen soll: Gras, Bäume, Partikel, Wasser, Wolken. Optionales Paket für Godot-Noa, nur GDScript und Shader, läuft in jedem Build des Forks.

Das Spiel entscheidet nur zwei Dinge: wie stürmisch es ist (`storminess`, 0 bis 1) und woher der Wind kommt (`bearing_from`, Grad). Der Rest folgt daraus: Stärke, Böen, Windrichtung mit leichtem Pendeln, Länge der Böenbänder. Alle Shader, die `wind_global.gdshaderinc` einbinden, lesen denselben Wind. Gras legt sich in Windrichtung, und **Böenbänder laufen mit dem Wind über Wiese und Wald**, statt dass jede Pflanze für sich wackelt.

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Wind Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/wind_kit`. Der Pfad ist fest, weil die Shader sich unter diesem Namen einbinden.
2. Einmal **Projekt > Projekteinstellungen > Plugins > Wind Kit** einschalten. Das Plugin trägt die sieben globalen Shader-Parameter (`wind_*`) in die Projekteinstellungen ein, damit Shader schon im Editor übersetzt werden.
3. Einen Knoten **WindSystem** in die Szene stellen (oder als Autoload eintragen). Fertig.

Demo: `res://addons/wind_kit/demo/wind_demo.tscn` (Wiese mit 20 000 Grasbüscheln und Bäumen; Tasten 1 bis 4 für Windstärke, Pfeile drehen den Wind, Leertaste friert ihn ein).

## Der Knoten WindSystem

| Einstellung | Bedeutung |
| --- | --- |
| `storminess` | Wetter in einer Zahl: 0 windstill, 0,18 leichte Brise, 0,5 Regenfront, 0,9 Sturm |
| `bearing_from` | Kompassrichtung, aus der der Wind kommt (0 aus Norden, 270 aus Westen). Norden ist -z, Osten ist +x |
| `ease_seconds` | So lange dauert es, bis eine Änderung angekommen ist (Standard 20 s, 0 sofort) |
| `settings` | `WindSettings`: Grundstärke, Böenstärke, Böentempo, Unruhe |
| `time_scale` | Tempo der Windzeit, 0 friert den Wind ein |
| `bindings` | Werte, die in Eigenschaften anderer Knoten kopiert werden (siehe unten) |

Aus dem Spiel: `wind.storminess = 0.5` setzen, der Wind geht sanft dorthin. `wind.snap()` springt sofort (Szenenwechsel, Spiel laden). `wind.wind_time` mit dem Spielstand speichern, dann geht derselbe Wind weiter. Das Signal `wind_changed(state)` kommt jedes Bild.

Pro Szene einen `WindSystem`. Die Klasse `WindGlobals` hält den letzten Zustand für Code, der nicht im Shader läuft: `WindGlobals.current` (Richtung, Stärke, ...), `WindGlobals.gust_field(Vector2(x, z))` (Böenfaktor, Mittel 1, dieselbe Zahl wie im Shader) und `WindGlobals.flow_at(Vector2(x, z))` (Strömung in der Windrichtung) für Ton, Partikel oder Segel.

## Shader

Fertig zum Benutzen:

- `wind_grass.gdshader`: Gras, Blumen, kleine Pflanzen. Jedes Blatt **dreht** sich um die Wurzel, ein Sturm legt das Gras flach und dehnt es nie. Funktioniert mit MultiMesh (die Wurzel kommt aus der Instanz). Das Mesh steht auf y = 0, die Spitze auf `blade_height`.
- `wind_tree.gdshader`: Bäume und Büsche. Der ganze Baum biegt sich als eines (die Strömung wird am Ursprung des Baums gelesen, so läuft eine Böe Baum für Baum durch den Wald), die Blätter flattern obendrauf. `flutter = 0` für Stamm und Äste.
- `wind_grass_trampled.gdshader`: wie `wind_grass.gdshader`, aber Gras, über das jemand gelaufen oder gefahren ist, legt sich flach (liest den Pflanzenstand der `SurfaceStateMap` aus dem Engine-Modul `surface_state`; die Karte lässt die Pflanzen langsam wieder aufstehen). Einmal `SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")` aufrufen. Ohne Karte bleibt das Gras aufrecht; in Builds ohne das Modul `wind_grass.gdshader` nehmen.

Für eigene Shader:

```glsl
shader_type spatial;
#include "res://addons/wind_kit/wind_global.gdshaderinc"

void vertex() {
	vec3 world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	float weight = clamp(VERTEX.y / 2.0, 0.0, 1.0);          // 0 fest, 1 Spitze
	VERTEX += inverse(mat3(MODEL_MATRIX)) * wind_sway_vertex(world, weight, 0.5);
}
```

Die Bausteine: `wind_blade_offset` (Drehung um die Wurzel, für kurze Pflanzen), `wind_sway_vertex` (Neigung mit Pendeln, mit weichem Anschlag im Sturm), `wind_flow_at` (ganze Pflanze, am Ursprung gelesen), `wind_gust_field` (die Böenbänder) und `wind_hash` (Phase je Punkt).

## Andere Dinge an den Wind hängen

Was eine eigene Windeinstellung hat und die globalen Parameter nicht lesen kann, bekommt ein `WindBinding` in `bindings`: Ziel (Knotenpfad oder Ressource), Eigenschaft, Quelle (Richtung als Vector2/Vector3, Kompasswinkel, Stärke, Unruhe, Böigkeit, Böentempo), Faktor und Versatz. Zum Beispiel für die Wolken des Forks:

- `CloudLayer.wind_direction` ← Quelle *Direction Vector2*
- `CloudLayer.wind_speed` ← Quelle *Strength*, Faktor 3 (die Wolken ziehen ungefähr dreimal so schnell wie "Windgefühl")

Für Eigenschaften von `BBTerrainFoliage` (`wind_strength`, `wind_speed`) und `BBWater` (`wave_direction`, Quelle *Bearing to degrees*) geht es genauso. **Diese Namen stammen aus den offenen Pull Requests des Forks und sind hier nicht gegen einen Build geprüft.** Für Pflanzen ist der bessere Weg, dem Foliage-Knoten ein `material_override` mit `wind_grass.gdshader` zu geben: dann liest die Pflanze direkt den globalen Wind und läuft mit den Böenbändern.

## Prüfen

Im Quellverzeichnis des Pakets (`misc/noa/packages/wind_kit` im Fork) liegt ein kleines Projekt mit Tests:

```bash
godot --headless --path misc/noa/packages/wind_kit -s tests/run.gd
```

Das gibt `RESULT: PASS` aus. Es vergleicht das Windmodell mit Referenzwerten (fünf Wetterlagen, Richtung, Stärke, Böen), prüft Kompassrichtung, sanftes Nachführen, Bindings und das Veröffentlichen der Parameter. Die Shader übersetzen im Demo-Projekt ohne Fehler; zu prüfen ist das Bild im eigenen Build.

## Grenzen

- Der Wind ist eine Zahl für die ganze Welt. Windschatten hinter Hügeln oder Gebäuden gibt es nicht.
- Die Pflanzen werden im Vertex-Shader bewegt, das kostet Vertices, nicht Pixel. Wer Schatten von Pflanzen wirft, bekommt im Schatten denselben Wind nur, wenn der Schatten-Pass denselben Shader nutzt (Godot macht das mit dem Material automatisch).
- `wind_time` ist eine Gleitkommazahl und wird nicht umbrochen. Nach zehn Stunden Windzeit sind es noch etwa 4 ms Auflösung, weit unter dem, was man sieht.
- Raytracing und Pfadverfolgung sehen die bewegten Eckpunkte nicht.

## Änderungen

- 1.0.2: In Compatibility war das Gegenlicht (`BACKLIGHT`) von Gras und Bäumen zu hell, weil der sRGB-Wert der Albedo als lineares Licht benutzt wurde. Jetzt wird er umgerechnet; in Compatibility wirken backlit Pflanzen dunkler und gleichen Forward+. Forward+ und Mobile unverändert.

## Herkunft und Lizenz

Eigene Arbeit von Noa: das Windmodell stammt aus einem eigenen Spielprojekt und ist hier in GDScript neu geschrieben, die Shader sind übernommen und aufgeräumt. Kein fremder Code, keine fremden Bilder, Modelle oder Töne. Es gelten die Bedingungen der Noa-Ergänzungen, siehe `LICENSE-NOA.md` (liegt im Paket); das schließt unter anderem das Training von KI-Modellen mit diesem Material aus.
