# Physik und Rendering trennen

## Was Godot schon trennt

- **Eigener Takt.** Die Physik rechnet mit fester Rate (`physics/common/physics_ticks_per_second`, Standard 60), das Bild läuft so schnell wie die Grafikkarte kann.
- **Physik-Interpolation** (`physics/common/physics_interpolation`) glättet Bewegungen zwischen zwei Physikschritten. Ab Werk **aus**. Sinnvoll bei Monitoren über der Physikrate (zum Beispiel 144 Hz bei 60 Ticks).
- **Eigene Threads.** `physics/3d/run_on_separate_thread` und `physics/2d/run_on_separate_thread` lassen den Physikserver in einem eigenen Thread rechnen, `rendering/driver/threads/thread_model` = *Multi-Threaded* tut das für das Rendern. Alle drei sind ab Werk **aus**.
- Nicht getrennt: Skripte (`_physics_process`) und der Physikschritt hängen am selben Hauptablauf. Dauert ein Schritt zu lange, stockt auch das Bild. Das ändert der eigene Physik-Thread nur teilweise (siehe unten).

## Was dieser Fork macht

1. **Neue 3D-Vorlagen** (`3d_high`, `3d_light`) schalten die Physik-Interpolation ein. Die freie Kamera der Vorlagen wird in `_process` bewegt und hat deshalb `physics_interpolation_mode = Off`. Bestehende Projekte und die 2D-Vorlage bleiben unverändert.
2. **Netcode angepasst.** `NetInterpolator` bewegt fremde Objekte in jedem gezeichneten Bild aus seinem Puffer. Mit Physik-Interpolation würde das nur einmal pro Tick sichtbar. Darum setzt er den `physics_interpolation_mode` seines Ziels auf *Off*, wenn die Interpolation läuft und der Modus noch *Inherit* war, und gibt ihn beim Verlassen des Baums zurück. `NetPredictor` verschiebt das Bild der Korrektur (`visual_path`) mit Interpolation im Physikschritt statt in `_process`, damit es glatt mitläuft.
3. **Messwerkzeug** `tools/godot-noa/bench/physics-render-threads` (siehe dort).
4. **Eigene Threads bleiben ab Werk aus**, bis die PC-Messung zeigt, dass sie stabil und schneller sind. Erst dann werden sie für neue Projekte Standard (über die Vorlagen, nicht für bestehende Projekte).

## Regeln für Skripte und Add-ons mit eigenem Physik-Thread

- Der Raumzustand (`get_world_3d().direct_space_state`, auch 2D) darf **nur im Physikschritt** abgefragt werden (`_physics_process`), sonst gibt es "Space state is inaccessible right now".
- Bewegte Objekte im Physikschritt bewegen, nicht in `_process`. Was in `_process` bewegt wird (Kamera, Effekte), bekommt mit Interpolation `physics_interpolation_mode = Off` (oder `reset_physics_interpolation()` nach einem Sprung).
- Eigene Module des Forks, die Physik anfassen, fragen den Raumzustand nur im Physikschritt ab (geprüft: `spatial_audio`, `large_world` `ProjectileTracer3D`; `FloatingOrigin` ruft `reset_physics_interpolation()` nach dem Verschieben).

## Messung in der Cloud (Stabilität, 2026-12-26)

Messprojekt, Editor-Build mit Godot Physics und Jolt, Vulkan über lavapipe (CPU, deshalb nur 30 bis 48 fps, Zeiten nicht aussagekräftig). 7 Konfigurationen mal 2 Physikmotoren, je 5 s, 120 Körper in 2D und 3D: **keine Fehler- oder Warnzeilen, alle Raumabfragen und alle Tracer-Treffer richtig, die Positionen der Körper nach 180 Physikschritten sind in allen Konfigurationen eines Motors identisch** (Threads und Interpolation ändern das Ergebnis nicht). Die Glätte des Movers verbessert sich mit Interpolation (Variation 0,11 gegen 0,2 bis 0,35).

Noch offen (braucht den PC mit echter GPU): Bildzeiten mit 300+ Körpern, Rendering-Thread auf NVIDIA und AMD, Test mit 144 Hz und mehr, Prüfung der Vorlagen auf dem Bildschirm.
