# Partikel visuell bauen: Konzept (Stufe 3)

Ziel: Feuer, Rauch, Funken und Magie lassen sich im visuellen Shader-Editor bauen, ohne GLSL zu schreiben und
ohne Skript. Vorbild für Begriffe und Arbeitsablauf ist der öffentlich dokumentierte VFX Graph von Unity
(Spawn, Initialize, Update, Output; Knoten für Kräfte, Rauschen, Kollision; exponierte Eigenschaften;
Vorlagen). Kein Unity-Code, keine Assets.

## Was Godot heute schon kann (am Code geprüft, 4.9-dev)

- **Partikel-Shader im VisualShader-Editor** (`shader_type particles`): Funktionen Start, Process, Collide, dazu
  „Custom“-Varianten. Knoten: Box-, Ring-, Kugel- und Mesh-Emitter, Kegel-Geschwindigkeit, Beschleunigung
  (linear, radial, tangential), Zufall, Drehen um Achse, Emit (Sub-Emitter), Ausgabe mit Position, Farbe,
  Geschwindigkeit, Custom-Daten, Transform.
- **Außerhalb des Graphen** kann `ParticleProcessMaterial` schon Turbulenz, Attraktoren, Kollision,
  Sub-Emitter, Trails und Kurven. Das sind Ankreuzfelder, keine Bausteine, und lassen sich nicht mischen oder
  erweitern.
- **Welt-Knoten**: `GPUParticlesAttractor*` und `GPUParticlesCollision*` (Box, Kugel, SDF, Höhenfeld),
  Kollision und Attraktor-Kraft sind im Partikel-Shader als `COLLIDED`, `COLLISION_NORMAL`, `ATTRACTOR_FORCE`
  lesbar.
- **Darstellung**: ein Mesh pro Partikel mit normalem Spatial-Shader (`INSTANCE_CUSTOM`), auch Billboards und
  Trails.

## Was zu VFX Graph fehlt

| Lücke | Wirkung |
|---|---|
| Kein Rausch- oder Turbulenz-Knoten (nur Zufall) | Rauch, Flammen und Magie wirken starr; Nutzer müssen Textur-Rauschen umständlich einbinden |
| Keine Kraft-Bausteine (Reibung, Wirbel, Punkt-Anziehung, Wind) | Jede Kraft muss aus Mathe-Knoten gebaut werden |
| Keine „über die Lebenszeit“-Bausteine | Farbe, Größe und Deckkraft über das Alter laufen nur über Eigenbau mit `CUSTOM` |
| Keine Vorschau der Partikel im Shader-Editor („Preview is not available“) | Man baut blind und wechselt zwischen Fenstern |
| Keine Vorlagen (Feuer, Rauch, Funken, Staub, Magie) | Der Einstieg ist die leere Seite |
| Kein gebündeltes Effekt-Asset (Partikel-Shader, Darstellung, exponierte Parameter) | Ein Effekt besteht aus 3 bis 4 Ressourcen |
| Kein Spawn-Kontext (Rate, Burst, Periode) im Graph | Spawn steckt in Node-Eigenschaften |

## Schritte, nach Nutzen sortiert

1. **Baustein-Paket für den Process-Graph** (klein, jeder Baustein einzeln nützlich): Turbulenz (Curl-Rauschen
   ohne Textur), Reibung, Wirbel, Punkt-Anziehung, „Lebenszeit-Anteil“ (0 bis 1) als Eingang. Läuft im
   vorhandenen Partikel-Shader, kein neues Shader-System. Danach lässt sich Rauch und Feuer aus Bausteinen
   bauen.
2. **Vorlagen**: „Neuer Partikel-Effekt“ legt einen fertigen Graph an (Feuer, Rauch, Funken), plus passendes
   Darstellungs-Material. Der Nutzer ändert, statt bei Null anzufangen.
3. **Vorschau im Shader-Editor**: ein kleiner 3D-Ausschnitt mit den Partikeln, live bei jeder Änderung. Das ist
   die größte Erleichterung beim Bauen, braucht aber Editor-Arbeit (eigenes Vorschau-Fenster mit
   `GPUParticles3D`).
4. **Effekt-Asset** (`VisualEffect`): bündelt Partikel-Shader, Darstellung und exponierte Parameter; ein Knoten
   in der Szene spielt es ab. Hier entscheidet sich, wie nah es an VFX Graph kommt.
5. Später: Kollision gegen den Tiefenpuffer als Baustein, Ribbon-Trails, GPU-Ereignisse.

## Stand

- Schritt 1 ist gebaut (lokal): Knoten `ParticleTurbulence`, `ParticleDrag`, `ParticleVortex`,
  `ParticleAttractPoint` (Menü „Particles/Forces“, jeder gibt einen Kraft-Vektor, der mit Delta multipliziert zur
  Geschwindigkeit addiert wird) und `ParticleAge` (Alter 0 bis 1 und „alive“ für den Active-Port, setzt beim
  Neustart zurück, nutzt `CUSTOM.y`). Im Lauftest mit Software-Vulkan: Graph kompiliert, die Turbulenz biegt den
  Strahl, Partikel enden und starten neu. Kein Test auf echter GPU und nicht im Compatibility-Renderer.
- Schritt 3 (Vorschau) ist gebaut (lokal): Im Shader-Editor spielt das Vorschaufenster rechts einen Partikel-Shader
  live ab (kleines Partikelsystem mit weichem Rundsprite, Farbe aus `COLOR`), und startet neu, sobald sich der
  Shader ändert. Das gilt auch für die Vorschau eines `ShaderMaterial` mit Partikel-Shader im Inspektor.
- Schritt 2 (Vorlagen) und Schritt 4 (Effekt-Asset) sind gebaut (lokal), im neuen Modul `particle_effects`
  (abschaltbar: `module_particle_effects_enabled=no`):
  - `ParticleEffectEmitter` (Ressource): ein Emitter mit Prozess-Material (Partikel-Shader), Mesh, Menge,
    Lebensdauer, Burst, Position.
  - `ParticleEffect` (Ressource): mehrere Emitter als ein Asset. Im Inspektor lädt „Load Template“ Feuer, Rauch,
    Funken oder Lagerfeuer (Flammen + Rauch + Funken) als Ausgangspunkt; dasselbe per
    `ParticleEffect.create_from_template()`.
  - `ParticleEffect3D` (Knoten): spielt ein Asset ab (ein `GPUParticles3D` pro Emitter als interne Kinder, auch im
    Editor), `play()`, `stop()`, `restart()`, Signal `finished`. Die Shader-Parameter erscheinen im Inspektor unter
    „Parameters“ und lassen sich per `set_parameter("speed", 2.0)` setzen. Jeder Knoten bekommt beim Setzen eine
    eigene Kopie des Materials, geteilte Assets beeinflussen sich nicht.
  - Die Vorlagen sind VisualShader-Graphen (Emitter, Kegel-Geschwindigkeit, Zufall, Alter, Turbulenz, Reibung,
    Kraft, neuer Knoten `ParticleOverLife` für Farbe, Deckkraft und Größe über das Alter) und lassen sich im
    Shader-Editor öffnen. Gemeinsame Parameter: `speed`, `turbulence`, `force`, `start_color`, `end_color`,
    `opacity`. Die Texturen (Flamme, Rauchwolke, Funke) werden im Code erzeugt, es liegen keine Dateien bei.
  - Ohne das Modul `visual_shader` gibt es keine Vorlagen (das Asset und der Knoten funktionieren trotzdem).
- Fehler im Process-Ausgang behoben: Scale und Rotation setzten die Position des Partikels jede Frame auf null
  (`TRANSFORM = mat4(...)`), die Partikel kamen nie vom Fleck. Jetzt bleibt die Position erhalten.
- Billboard-Material der Vorlagen braucht „Billboard Keep Scale“, sonst ignoriert es die Größe aus dem Shader.

Schritt 1 und 2 sind der erste Bauabschnitt: sie brauchen keine Renderer-Änderung, nur neue Knoten im
`visual_shader`-Modul und Vorlagen. Die Vorschau (3) ist der zweite Abschnitt.

## Grenzen

- Partikel-Shader laufen auf Forward+, Mobile und Compatibility (GLES3). Die neuen Knoten sind reine Shader-Mathe
  und gelten für alle drei.
- Die Zahl der Partikel und die Kosten bleiben Sache des Spiels; die Vorlagen bleiben bewusst sparsam.
