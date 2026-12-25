# Skripte beim Export in nativen Code übersetzen

Stand: 2026-12-25. Stufe 1 ist gebaut, Stufe 2 (Benchmark) wartet auf einen Lauf auf Noas PC, Stufe 3 ist nur geplant.

## Ziel

Die Wahl der Skriptsprache soll für die Leistung des fertigen Spiels möglichst egal sein. Ganz erreichbar ist das nicht:
Dynamisch getypter Code läuft weiter über `Variant`, und bei den meisten Spielen dominieren Rendering, Physik und Engine-Aufrufe (Godots eigenes C++).

## Stufe 1: Typisierungs-Bericht (gebaut)

```
godot --headless --path <Projektordner> --gdscript-typing-report <Projektordner>
```

Gibt pro `.gd`-Datei aus, wie viele Variablen, Parameter, Rückgabetypen und Ausdrücke statisch getypt sind und wie viele
dynamische Aufrufe und Eigenschaftszugriffe (Basis vom Typ `Variant`) es gibt, dazu eine Summe. Je höher der Anteil,
desto mehr gewinnt das Skript durch die VM-Schnellpfade und später durch nativen Code. Der Bericht liest nur den
analysierten Syntaxbaum und verändert nichts. Code: `modules/gdscript/editor/gdscript_typing_report.*` (nur Editor-Build).

Noch offen: eine Anzeige im Editor (Panel mit denselben Zahlen).

## Stufe 2: Benchmark (Projekt liegt bereit)

Projekt: `tools/godot-noa/bench/native-script/`. Es misst gleiche Arbeit getypt, ungetypt und engine-lastig.

1. Lizenz jedes Kandidaten (Grit, GDNC, gdpp) selbst prüfen, bevor etwas gebaut oder übernommen wird. Die Lizenz von Grit
   und GDNC war aus der Ferne nicht lesbar. Nur MIT-kompatible Lizenzen (MIT, BSD, Apache-2.0, zlib, MPL-2.0 als eigene
   Datei) kommen in Frage. Nicht übernehmen, wenn keine Lizenz im Repo liegt.
2. Referenzlauf mit der normalen VM: `godot --headless --path tools/godot-noa/bench/native-script -s bench.gd`.
   Ausgabe speichern (pro Test `name: ms` plus eine JSON-Zeile).
3. Pro Kandidat dasselbe Projekt mit dessen Compiler exportieren/kompilieren und den Lauf wiederholen. Ablauf und
   Ergebnis (Zeiten, Fehler, Build-Dauer, Binärgröße) in dieser Datei unter "Ergebnisse" ergänzen.
4. Für jedes Skript im eigenen Projekt zusätzlich den Typisierungs-Bericht laufen lassen.

Entscheidungsregel: nur weiterbauen, wenn ein Kandidat die rechenlastigen Tests (`typed_math`, `typed_vector`,
`typed_array`, `particles`) deutlich beschleunigt, `engine_calls` nicht verschlechtert, alle Tests korrekt bleiben und die
Lizenz passt.

## Stufe 3: Export-Modul (nur Entwurf, erst nach dem Benchmark)

- Optional, standardmäßig aus, pro Projekt schaltbar (Export-Voreinstellung). Wenn aus, ist nichts davon im Build.
- Ein `EditorExportPlugin` übersetzt beim Export die getypten Skripte in C++/GDExtension und baut sie für die Zielplattform.
  Skripte oder Funktionen, die der Compiler nicht kann, laufen unverändert in der VM.
- Die Originaldateien des Projekts werden nie verändert. Alles Erzeugte liegt in einem Cache-Ordner
  (`.godot/native_cache/`, steht bereits nicht in der Versionsverwaltung).
- Cache-Schlüssel: Hash aus Skriptquelle, Skriptabhängigkeiten, Compiler-Version, Zielplattform und Architektur,
  Build-Variante und Godot-Version. Unverändertes führt beim zweiten Export zu einem Treffer ohne Neubau.
- Nicht unterstützt (bleibt VM): zur Laufzeit erzeugte Skripte, `@tool`-Skripte, Hot Reload, ungetypter Code.
- Voraussetzung ist ein C++-Compiler beim Exportieren (für Web, Android und iOS jeweils die passende Toolchain).
- Gemeinsame Vorarbeit mit der Rust-Unterstützung: beide nutzen GDExtension (Build-Knopf, Toolchain-Erkennung,
  Einbinden der Bibliothek in den Export).

## Ergebnisse

Noch keine.
