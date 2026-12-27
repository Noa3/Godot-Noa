# Memory Profiler

Zeigt, wie viel Speicher ein laufendes Spiel belegt, nach Typ und nach Ressource (Texturen, Meshes, Audio, Skript-Ressourcen, Nodes), und vergleicht zwei Messungen miteinander, um Lecks zu finden. Entspricht dem Memory Profiler aus Unity (Snapshots und Vergleich), mit Godots Begriffen.

## Bestehende Werkzeuge in Godot

- **Video RAM** (Debugger): Texturen und Meshes mit GPU-Größe, aber ohne Vergleich und ohne Hauptspeicher.
- **Monitors**: Zahlen über die Zeit (Speicher, Objekte, Nodes, Video-RAM), ohne Aufschlüsselung.
- **ObjectDB Profiler**: Snapshots mit Vergleich, aber nur nach Objektklasse und Anzahl, ohne Bytes.

Der Memory Profiler verbindet die drei: Bytes im Hauptspeicher und auf der GPU, aufgeschlüsselt nach Ressource, mit Vergleich.

## Benutzen

1. Das Spiel aus dem Editor starten, im Debugger den Tab **Memory** öffnen.
2. **Take Snapshot** drücken. Jeder Snapshot bekommt einen Namen mit Uhrzeit.
3. Später (zum Beispiel nach einem Levelwechsel) einen zweiten Snapshot machen. Der neue wird automatisch mit dem davor verglichen (**Compare with** ändert das), die größten Zuwächse stehen oben.
4. Drei Ansichten:
   - **Summary**: Gesamtzahlen (Speicher, Spitze, GPU, Objekte, Nodes, Nodes ohne Baum) mit Änderung, dazu eine Schätzung, wie viel Speicher keiner Ressource gehört.
   - **By Type**: Ressourcen, Nodes im Baum, Nodes ohne Baum und GPU-Speicher ohne Ressource, je nach Typ mit Anzahl, Hauptspeicher, GPU, Summe und Änderung.
   - **Resources**: einzelne Ressourcen (Pfad oder "built-in" mit Typ), filterbar, mit Status Neu/Entfernt/Gewachsen/Geschrumpft. "Only changes" blendet Unverändertes aus.

**Nodes ohne Baum** (Orphan Nodes) sind erzeugte, aber nie eingefügte oder aus dem Baum entfernte, nicht freigegebene Nodes: das häufigste Leck.

## Wie gemessen wird

- Hauptspeicher je Ressource ist eine **Schätzung**: Bild-Daten, Packed-Arrays und Strings in gespeicherten Eigenschaften, Animationen nach Anzahl der Schlüssel. Ressourcen mit weniger als 1 KiB werden je Typ zusammengefasst.
- GPU-Speicher je Ressource kommt vom Rendering Server (Texturen und Meshes), zugeordnet über die RID der Ressource. Was keiner Ressource zugeordnet werden kann, erscheint als "GPU memory without a resource".
- Skript-Ressourcen tragen den Skriptnamen im Typ, zum Beispiel `Resource ("level.gd".Blob)`.
- **Memory in use** ist der Zähler der Engine (`OS.get_static_memory_usage()`), nur in Debug-Builds befüllt.
- Ein Snapshot geht über alle Objekte und dauert in sehr großen Spielen einen Moment.

## Aus einem Skript

Nur in Editor und Debug-Builds (in Release-Vorlagen gibt es die Klasse nicht, vorher `OS.is_debug_build()` prüfen):

```gdscript
var before := MemoryProfiler.take_snapshot()
load_level()
unload_level()
var changes := MemoryProfiler.compare_snapshots(before, MemoryProfiler.take_snapshot())
for entry in changes.slice(0, 5):
    print(entry.change, " ", entry.name, " ", entry.delta, " Bytes")
```

Praktisch für automatische Tests ("nach dem Levelwechsel bleibt nichts zurück"). Details in der Klassenreferenz (`MemoryProfiler`).

## Nicht im Export

Das Modul `memory_profiler` wird nur für Editor und Debug-Vorlagen gebaut. Release-Vorlagen enthalten weder die Klasse noch den Tab.

## Änderung am Kern

`texture_debug_usage` (RenderingDevice- und GLES3-Speicher) trug die RID der Textur nicht ein, obwohl das Feld existiert; jetzt schon. Das ist nötig, um GPU-Speicher einer Ressource zuzuordnen, und ändert für Video RAM nichts.

## Grenzen

- Schätzung, kein Abbild des Heaps: Skripte, Nodes, Caches und Engine-Daten stehen unter "gehört keiner Ressource".
- Nodes haben nur Anzahlen, keine Bytes.
- Aufschlüsselung nach Auslöser (wer hält die Ressource?) fehlt noch; dafür ist der ObjectDB Profiler (Referenzen) da.
- Nicht auf echter GPU und nicht mit Compatibility-Renderer geprüft.
