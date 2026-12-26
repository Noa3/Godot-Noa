# Vorkompilierte Skripte im Export (Konzept)

Stand: 2026-12-25. Regel von Noa: Das Projekt des Nutzers wird nie umgebaut oder verändert. Optimiert wird nur die
exportierte Kopie, und nur wenn der Entwickler es einschaltet.

## Problem (gemessen, siehe `RUNTIME_PERF.md`)

Ein Skript mit 400 Zeilen braucht beim Laden etwa 5,4 ms: 49 % Parser, 24 % Analyse, 16 % Kompilieren. Die Binär-Tokens im
Export sparen höchstens das Tokenisieren (15 %). Bei Spielen mit vielen Skripten ist das der größte gemessene
CPU-Anteil beim Laden.

## Idee

Beim Export wird jedes Skript einmal normal kompiliert. Das fertige Ergebnis (Bytecode, Konstanten und Klassenzustand)
wird in eine Cache-Datei geschrieben und in den Export gepackt. Das Spiel liest die Datei und überspringt Parser,
Analyse und Compiler. Passt irgendetwas nicht, lädt das Spiel das Skript auf dem normalen Weg.

## Was in einer Cache-Datei steckt und woran es hängt

Das Problem: Eine kompilierte `GDScriptFunction` enthält rohe Zeiger, die man nicht speichern kann
(`Variant::ValidatedOperatorEvaluator`, Setter und Getter, `MethodBind`, eingebaute Methoden, Konstruktoren,
Utility-Funktionen). Sie werden deshalb als Beschreibung gespeichert (z. B. "Operator +, Typ int, Typ float" oder
"Klasse Node2D, Methode set_position") und beim Laden wieder aufgelöst. Dafür merkt sich der Bytecode-Generator zu jedem
Eintrag der Tabellen seine Beschreibung (nur wenn der Cache eingeschaltet ist).

Dazu kommt der Zustand des `GDScript`-Objekts (Mitglieder, Konstanten, Signale, innere Klassen, statische Variablen,
Basisklasse, RPC-Konfiguration). Konstanten, die auf andere Skripte oder Ressourcen zeigen (z. B. `preload`), werden als
Pfad gespeichert und beim Laden wieder geladen.

## Schutz gegen veraltete oder falsche Caches

Kopfzeile jeder Datei: Magic, Cache-Format-Version, Godot-Version samt Hash, Plattform/Architektur, Hash der
Skriptquelle und die Hashes der Skripte, von denen es abhängt. Weicht etwas ab, wird die Datei ignoriert (kein Fehler).
Jede Funktion, die nicht serialisierbar ist (Lambdas mit Besonderheiten, unbekannte Opcodes), lässt das ganze Skript
ohne Cache-Eintrag. Der Export meldet das im Protokoll.

## Schalter

Export-Voreinstellung `scripts/precompiled_cache` (Standard: aus). Nur der Export schreibt die Dateien, das Projekt
bleibt unverändert. Der zweite Export liest ein Skript aus `.godot/precompiled_scripts/` (Schlüssel: Quelle,
Abhängigkeiten, Godot-Version, Plattform), wenn sich nichts geändert hat, und kompiliert es nicht neu.

## Beweis, dass nichts anders läuft

Ein Testmodus (nur Debug-Build, Umgebungsvariable) schickt jedes kompilierte Skript durch Speichern und Laden, bevor es
benutzt wird. Der komplette GDScript-Testlauf (`--test --test-case="*GDScript*"`) muss damit dieselben Ausgaben liefern
wie ohne.

## Stufen

1. Fundament (erster PR): Zeiger-Beschreibungen im Bytecode-Generator, Speichern/Laden einer `GDScriptFunction`, Testmodus
   mit Rundlauf. Noch keine Auswirkung auf Projekte (aus).
2. Skript-Zustand speichern/laden und der Lade-Hook in `GDScript::reload` mit Versionsprüfung und Rückfall.
3. Export-Plugin, Cache-Ordner, Schalter in der Export-Voreinstellung, Protokoll, GUI-Hinweis.

## Parser und Analyse aus dem Spiel nehmen (Bonus)

Das geht erst nach Stufe 3 und nur, wenn der Entwickler zusagt, dass zur Laufzeit keine Skripte aus Text entstehen.
Noch benötigen sie: `GDScript.source_code = ...` mit `reload()`, das Neuerzeugen von Lambdas beim Hot Reload
(nur Editor), `get_global_class_name` und Skripte ohne Cache-Eintrag. Eine Prüfliste kommt mit Stufe 3.
