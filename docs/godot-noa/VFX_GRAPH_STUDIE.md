# VFX Graph: was passt auf den Graph-Editor?

Untersuchung, kein Code. Ziel (Noa): Unitys VFX Graph (Partikel-Effekte als Graph, auf der GPU) so weit übernehmen, wie es auf unseren Graph-Editor (`VisualShader` mit den Partikel-Funktionen, die Graph-Bedienung aus PR 198/212) passt.

**Quellen und Grenzen.** Nachgeführt am 2026-12-26: die Seiten des Unity-Handbuchs zu den Kontexten, zu Set Position (Cone), Velocity from Direction & Speed (Spherical), Conform to Sphere, Collision Shape und Kill Shape sind jetzt gelesen (Lesezugriff über die Websuche, curl bleibt gesperrt). Gelesen sind **nicht** alle Seiten: die Tabelle unten ist weiter aus dem Aufbau zusammengestellt, nur Spawn, Initialize, Update und die genannten Blöcke sind gegen das Handbuch geprüft. Der Spawn-Kontext hat dort Loop Duration, Loop Count, Delay Before Loop und Delay After Loop; Blöcke schreiben Attribute mit Composition (Set, Add, Multiply, Blend). Für Conform to Sphere nennt das Handbuch keine Formel. Kein Unity-Code, keine Dekompilierung.

**Gebaut seit der Studie:** Schritt 2 als zehn Knoten (PR 327, `VFX_GRAPH_BLOECKE.md`), Schritt 1 als Erweiterung von `ParticleSystem3D` (Schleifenzahl, Pausen, Raten-Kurve, `UNITY_PARTICLES.md` Abschnitt PR 6) statt als eigener Reiter im Shader-Editor.

## Aufbau des VFX Graph und was Godot hat

| VFX Graph | Godot-Noa heute | Passt? |
| --- | --- | --- |
| **System** aus Kontexten Spawn → Initialize → Update → Output | `GPUParticles3D` mit Partikel-Shader: Funktionen Start (Initialize), Process (Update), Collide, dazu Zeichen-Durchgang (Output); Zeitablauf in `ParticleSystem3D` (PR 295) | ja, als Gliederung |
| **Spawn**: Constant Rate, Periodic Burst, Single Burst, Variable Rate, Verzögerung | `ParticleSystem3D`: `rate_over_time`, `bursts`, `start_delay`, `duration`, `emit()` | ja für die festen Arten; „Variable Rate“ nur über Kurve im Skript, ein Spawn-Graph fehlt |
| Spawn-Ereignisse von außen (`SendEvent`, Start/Stop) | `play()`, `stop()`, `emit(n)` | ja |
| **Initialize**: Capacity, Bounds, Set Position (Shape), Set Velocity, Set Lifetime, Set Color/Size/Angle | `amount`, `visibility_aabb`, Start-Funktion des Partikel-Shaders, Formen aus PR 290, Material-Werte | ja; die Blöcke selbst (z. B. „Set Position Shape: Cone“) gibt es als Knoten nur zum Teil |
| **Update**: Gravity, Drag (Linear Drag), Turbulence, Force, Conform to Sphere/Signed Distance Field, Age/Kill | Process-Funktion; Kraft-Knoten aus PR 123 (Turbulence, Drag, Vortex, Attract, Age, offen); Material: Gravity, Damping, Turbulence, Force-Kurve (PR 291) | größtenteils; „Conform to SDF“ fehlt |
| Collision (Plane, Sphere, Box, Depth Buffer, SDF) | Partikel-Kollider (Box, Sphere, SDF, Heightfield) an `GPUParticles3D`; Kollisions-Funktion im Shader | Formen ja, **Depth Buffer** fehlt |
| **Output**: Quad, Mesh, Point, Strip, Decal, Distortion, Lit-Varianten | Draw-Pass mit Quad oder Mesh, Billboard- und Stretch-Modi, Licht über Standard-Material; Verzerrung über Post-Process-Shader (PR 96) | Quad/Mesh/Lit ja; **Strip** und Decal-Ausgabe fehlen, Point nur als kleines Quad |
| **Attribute** (position, velocity, age, lifetime, color, size, angle, alive, seed, particleId, benutzerdefiniert) | Shader-Eingänge `TRANSFORM`, `VELOCITY`, `COLOR`, `CUSTOM` (4 Werte), `USERDATA1–6` (je 4 Werte), `ACTIVE`, `NUMBER`, `INDEX` | ja; eigene Attribute gehen bis etwa 28 Zahlen, Unity hat keine feste Grenze |
| **Operatoren** (Mathe, Rauschen, Kurve/Verlauf abtasten, Zufall, Texturen, Transformationen) | `VisualShader`-Knoten: Mathe, Noise, Curve-/Gradient-Textur, Zufall (`ParticleRandomness`), Texturen | ja, im Wesentlichen |
| **Point Cache**, Position von Mesh/Skinned Mesh/Textur | `emission_point_texture`, `ParticleMeshEmitter`; Skinned Mesh fehlt | Mesh/Textur ja, Skinned nein |
| **GPU Event** (Partikel erzeugt Partikel: bei Tod, Kollision, Rate) | Sub-Emitter am `GPUParticles3D` (bei Ende, Kollision, Anfang, Rate) | ja |
| **Exposed Properties** (Blackboard) | Shader-Parameter (`uniform`), am Material setzbar; Graph-Blackboard aus PR 198 | ja |
| **Subgraphs** und Block-Subgraphs | Gruppen/Notizen im Graph-Editor; echte Unterdiagramme als Knoten: nur über `VisualShaderNodeCustom`/Ausdruck | teils |
| **Mehrere Systeme in einem Effekt**, Systeme tauschen Daten | mehrere Knoten im Baum; **kein** Lesen fremder Partikel-Puffer | Gruppierung ja, Datenaustausch nein |
| Sortierung, Culling, Bounds-Modi, Fixed Time Step, Prewarm, Simulation Space | `sort`-Optionen der Zeichnung, Engine-Culling, `visibility_aabb`, `fixed_fps`, `prewarm`, `local_coords` | ja |
| Shader-Graph als Ausgabe-Material | `VisualShader` als Material | ja |
| Visual Effect Asset (`.vfx`) und Komponente | `.tscn` mit `GPUParticles3D`/`ParticleSystem3D`; Import siehe unten | Format neu zu lesen |

## Einschätzung

Nach unserer Einschätzung (nicht gemessen, nur aus dem Aufbau gefolgert) braucht der größere Teil der üblichen Effekte (Feuer, Rauch, Funken, Zauber-Aura, Regen, Staub, Explosionen) nur Spawn, Initialize, Update und eine Quad-/Mesh-Ausgabe. Das ist mit `VisualShader` (Start/Process), `ParticleSystem3D` und den neuen Formen und Modulen abgedeckt, der Graph-Editor ist da. Was **nicht** passt oder erst gebaut werden muss:

1. **Strips** (Bänder, die zwischen Partikeln gezogen werden, etwa Blitze, Schweife, Magie-Spuren). Godot hat nur Spur-Meshes je Partikel (`RibbonTrailMesh`, `TubeTrailMesh`), keine freien Strips.
2. **Partikel lesen andere Systeme** und Systeme als Eingabe füreinander. Godot kapselt jeden Puffer.
3. **Signed Distance Fields** als Kraft („Conform to SDF“) und ein Werkzeug zum Berechnen (SDF-Baker).
4. **Depth-Buffer-Kollision** (Partikel prallen an dem ab, was die Kamera sieht).
5. **Spawn als Graph** (Variable Rate, verschachtelte Zeitabläufe): heute nur feste Arten.
6. **Block-Bibliothek**: die vielen fertigen Blöcke („Set Position: Cone“, „Orient: Face Camera“, „Kill Sphere“ …) gibt es als einzelne Knoten nur zum Teil.
7. **Unterdiagramme** als eigener Knoten.
8. Mehr als etwa 28 eigene Attribute und Skinned-Mesh-Positionen.

## Vorschlag (kleine Schritte, jeder einzeln nutzbar)

Kein zweiter, getrennter Editor: der Graph-Editor mit den Kontexten Start/Process/Collide bekommt die VFX-Sprache obenauf.

1. **Spawn-Reiter** im Partikel-Graph, der die Felder von `ParticleSystem3D` (Rate, Bursts, Delay, Dauer) als Blöcke zeigt und schreibt. Klein, nutzt PR 295.
2. **Block-Bibliothek** als Knoten für Start und Process (Positions-Formen aus PR 290, „Set Velocity from Direction“, Conform, Orient, Kill-Volumen, Turbulence u. a.), im Suchfenster (PR 212) nach Unitys Namen auffindbar. Mittlerer Aufwand, größter Nutzen.
3. **Kontext-Ansicht**: Start/Process/Output als gestapelte Kästen wie im VFX Graph statt als Reiter. Reine Oberfläche, später.
4. **Unterdiagramme** als Knoten (auch für Block-Gruppen).
5. **Import `.vfx`** (Textdatei von Unity, wie `.asset`): nur einfache Graphen (Spawn-, Initialize-, Update-, Quad/Mesh-Output, übliche Operatoren), der Rest im Bericht. Erst nach Schritt 2, und nur an einer echten Datei prüfbar.
6. **Strips** als eigenes Vorhaben (neuer Zeichen-Typ im Renderer), erst wenn Noa sie braucht.

SDF-Kraft, Depth-Buffer-Kollision und Datenaustausch zwischen Systemen: nicht planen, bis ein Projekt sie braucht.

## Offene Entscheidungen für Noa

- Reicht „deckt die üblichen Effekte ab, Strips später“? Das ist unsere Empfehlung.
- Sollen wir mit Schritt 1 und 2 anfangen? Beide hängen am Graph-Editor aus dem Thread „Postprocessing und Effekte visuell bauen“ (PR 123, 198, 212); die Absprache dort ist nötig, bevor Knoten gebaut werden.

## Strips und Import `.vfx` (Stand 2026-12-26, nach den Blöcken)

**Strips: schon abgedeckt, nichts neu bauen.** Godot hat zwei Dinge, die zusammen Unitys Strips und Trail Renderer ersetzen:

- *Partikelspuren* in `GPUParticles3D` (`trail_enabled`, `trail_lifetime`, Draw-Pass `RibbonTrailMesh` oder `TubeTrailMesh`): jedes Partikel zieht ein Band hinter sich her. Das entspricht dem Output „Particle Strip“ des VFX Graph und dem Trails-Modul des Particle System. Es läuft mit `ParticleSystem3D` (erbt von `GPUParticles3D`) und mit den Blöcken, die Spur folgt der Bewegung, die die Blöcke erzeugen.
- `Trail3D` (Upstream, `scene/3d/trail_3d.h`): eine Spur hinter einem bewegten Knoten, mit Breitenkurve, Farbverlauf, Länge oder Lebensdauer. Das entspricht dem Trail Renderer.

Was bleibt, sind Unterschiede, keine Lücken im Renderer: ein Strip in Unity hat Attribute je Strip (`stripIndex`, `particleIndexInStrip`) und eigene Spawn-Regeln je Strip, das gibt es hier nicht. In Godot ersetzt der Spur-Mesh den Partikel-Mesh (Unity zeichnet das Partikel meist zusätzlich). Ein kleiner, sinnvoller Schritt wäre der **Import des Trails-Moduls** im Importer (PR 302: `trail_enabled`, Lebensdauer, Breite, mit Warnung wegen des ersetzten Meshes); dort steht es heute nur als Warnung. Das ist nicht gebaut.

**Import von `.vfx`: nach heutigem Stand nicht realistisch.** Die Datei ist ein von Unity erzeugter Text mit vielen verschachtelten Objekten (Kontexte, Blöcke, Operatoren, Slots). Nach meinem Kenntnisstand ist dieser Aufbau nicht dokumentiert und ändert sich mit der Version des VFX-Graph-Pakets. Ohne Dekompilierung und ohne den Paketcode (Lizenz) ließe er sich nur aus echten Beispieldateien ableiten, und ich habe keine. Außerdem hat Unitys Graph Operatoren, Kurven, Verläufe, Unterdiagramme und Ereignisse, die teils gar nicht auf unsere Knoten passen. Diese Einschätzung ist **nicht an einer Datei geprüft**. Sinnvoll wäre erst: Noa legt einen kleinen eigenen Effekt aus Unity ab (nur Spawn, Initialize, Update, Quad-Output), dann lässt sich sagen, ob sich ein Import für diesen Ausschnitt lohnt. Bis dahin ist der Weg „Effekt in Godot mit den Blöcken nachbauen“.
