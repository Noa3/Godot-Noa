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

### Beschädigte oder manipulierte Dateien (Stufe 2, umgesetzt)

Der Lader prüft in dieser Reihenfolge, und jede Abweichung führt zum normalen Kompilieren aus dem Quelltext (kein Absturz):

1. Kopf: Magic, Format-Version, Zeigergröße, Godot-Version, Anzahl der Opcodes, Varianten-Typen und Operatoren, Hash des
   Skripttexts, Länge. Dazu eine SHA-256-Prüfsumme über alle Daten. Jedes einzelne geänderte oder abgeschnittene Byte
   wird dadurch erkannt (der Test probiert jedes Byte und jede Länge).
2. Aufbau: Alle Zahlen und Längen liegen innerhalb der Daten, Zähler sind begrenzt, Namen und Tabellen sind eindeutig.
3. Bytecode-Prüfer (`GDScriptFunctionSerializer::_verify`), auch gegen Dateien mit neu berechneter Prüfsumme: jeder Opcode
   steht auf einer Liste mit genauer Operandenform (Whitelist, unbekannte Opcodes lehnen die Funktion ab); jede Adresse
   zeigt auf einen vorhandenen Stack-, Konstanten- oder (nur wo erlaubt) Member-Platz; jeder Tabellenindex liegt in
   seiner Tabelle; Argumentzahlen stimmen; Laufzeit-Cache-Felder sind 0; jedes Sprungziel und jeder Standardargument-
   Einsprung ist der Anfang einer Anweisung; die Funktion endet mit `END`; `AWAIT` wird von `AWAIT_RESUME` gefolgt.

Grenze, ehrlich: Der Prüfer stellt sicher, dass die VM keine Daten außerhalb ihrer Tabellen und ihres Stacks anfasst und
nicht mitten in eine Anweisung springt. Er kann nicht beweisen, dass die Typen zu den „validated“-Anweisungen passen
(das wäre eine zweite Typanalyse). Wer absichtlich gültigen, aber bösartigen Bytecode erzeugt, wird so nicht aufgehalten.
Das ist derselbe Angreifer, der auch die Skripte selbst austauschen könnte. Darum liegen die Dateien im Export in der
PCK und erben deren Verschlüsselung und Manipulationsschutz („Eigenes Spiel beim Build schützen“).

## Schalter (Stufe 3, umgesetzt)

Export-Option `gdscript/precompiled_scripts` in jeder Export-Voreinstellung (Reiter „Optionen“), Standard: aus. Ist sie aus,
ändert sich am Export nichts. Das Projekt selbst bleibt unangetastet: Die Daten (`<skript>.gdc.gdpc`, bei Text-Export
`<skript>.gd.gdpc`) werden nur in den Export gelegt.

Ablauf pro Export: Der Editor nimmt das Skript so, wie er es kompiliert hat (ohne es von der Platte neu zu laden, damit
ungespeicherte Änderungen nicht verloren gehen). Weicht der Text im Editor von der Datei ab oder lässt sich etwas nicht
speichern, wird dieses Skript normal exportiert und im Protokoll genannt. Das Spiel lädt `.gdpc` nur, wenn Godot-Version,
Format, Zeigergröße, Genauigkeit (`real_t`) und der Hash des Skripttexts stimmen; sonst kompiliert es wie bisher.

Cache: `res://.godot/precompiled_scripts/` (wie die importierten Dateien, jederzeit löschbar). Name der Datei:
Hash des Skriptpfads, dann ein Schlüssel aus Pfad, Godot-Version, Format, Zeiger- und Real-Größe, Skript-Hash und dem
Digest **aller** `.gd`-Dateien des Projekts. Ändert sich irgendein Skript, werden alle Einträge neu gemacht. Das ist
langsamer als einzelne Abhängigkeiten zu verfolgen, aber nie falsch (Basisklassen, eingefaltete Konstanten anderer
Skripte). Beschädigte Einträge werden erkannt (Prüfsumme) und neu gemacht; alte Einträge desselben Skripts werden nach
dem Export gelöscht. Das Protokoll sagt, wie viele Skripte aus dem Cache kamen, neu gemacht wurden oder normal exportiert
wurden.

Messung auf Noas PC (60 Skripte, optimierte Linux-Release-Vorlage, Laden aller Skripte): 21,3 / 22,0 / 21,7 ms ohne,
14,2 / 13,7 / 14,6 ms mit vorkompilierten Daten, also etwa 1,55-mal schneller. Die PCK wuchs dabei von 89512 auf
205560 Bytes (zstd-komprimiert). Seit Format 4 sind die Daten kleiner (Eigenschafts- und Methodeninfos werden kompakt statt als
Dictionary mit wiederholten Schlüsselnamen gespeichert, zstd-Stufe 19 beim Speichern; Laden bleibt gleich schnell): im
Containertest sank der Cache für 60 Skripte von 166,8 KB auf 140,6 KB. Die Zahlen von Noas PC mit dem neuen Format müssen
noch einmal gemessen werden.

Engine-Singletons (`Time`, `OS`, `Engine`, `ProjectSettings`, `Input`, ...) werden als Namen gespeichert und beim Laden
nachgeschlagen. Editor-eigene und vom Nutzer erzeugte Singletons werden abgelehnt (das Skript wird dann normal exportiert).
Autoloads, die der Editor als „benannte globale Konstante" sieht, werden beim Speichern in den Zugriff umgeschrieben, den das
Spiel benutzt (gleiche Instruktionsgröße, Name wird beim Laden aufgelöst); fehlt der Autoload im Spiel, wird normal kompiliert.

Noch nicht vorkompiliert werden: Skripte mit Objekten als Konstanten (außer Singletons) und mit Callable-Konstanten
(z. B. eine Utility-Funktion als `Callable`). Sie werden normal exportiert und im Protokoll mit Grund genannt.

Was die Prüfung schützt: Die Datei ist durch eine SHA-256-Prüfsumme über den gesamten gespeicherten Inhalt gesichert, die
Kopfzeilen werden mit den erwarteten Werten verglichen, und der Bytecode-Prüfer lehnt Inhalt ab, der die VM zum Absturz
bringen könnte. Ein beschädigtes oder abgeschnittenes Archiv wird dadurch zu 100 % abgelehnt (getestet mit jedem einzelnen
geänderten Byte). Wer das Format kennt und die Prüfsumme neu berechnet, kann einen *gültigen*, aber anderen Inhalt bauen
(z. B. eine andere Konstante); das stürzt nicht ab, ist aber kein Schutz vor Manipulation. Dafür ist die PCK-Verschlüsselung da
(die Dateien liegen im PCK).

Grenzen: 32-Bit-Ziele werden übersprungen. Die Export-Vorlage muss aus demselben Quellstand wie der Editor gebaut sein
(Versions-Hash), sonst ignoriert das Spiel die Dateien still. Indizes in das globale Array (Autoloads, Singletons) sind
von Prozess zu Prozess verschieden und werden deshalb als Namen gespeichert und beim Laden neu aufgelöst; fehlt ein Name,
wird normal kompiliert. `assert()`/`breakpoint` stehen im Debug-Bytecode und sind in Release-Vorlagen wirkungslos, wie
bisher.

## Größe des Pakets und „Compress Files“

Messung (Cloud-Rechner, Editor aus master mit PR 118, `--export-pack`, Standard-Skriptmodus komprimierte Tokens,
Compress Files Stufe Strong; Pack-Größe in Byte, aus den öffentlichen godot-demo-projects):

| Projekt (Skripte) | ohne alles | + vorkompiliert | nur Compress Files | beides |
| --- | --- | --- | --- | --- |
| 2d/physics_tests (32) | 167 100 | 227 644 (+60 544) | 126 412 | 186 956 (+60 544) |
| 3d/physics_tests (32) | 524 332 | 572 856 (+48 524) | 236 908 | 285 432 (+48 524) |
| 2d/finite_state_machine (19) | 200 296 | 218 796 (+18 500) | 178 904 | 197 404 (+18 500) |
| 2d/role_playing_game (14) | 524 784 | 541 212 (+16 428) | 424 192 | 440 620 (+16 428) |
| audio/rhythm_game (12) | 2 810 676 | 2 828 800 (+18 124) | 2 802 692 | 2 820 816 (+18 124) |
| 3d/voxel (12) | 163 904 | 182 636 (+18 732) | 132 496 | 151 228 (+18 732) |

- Vorkompilierte Skripte kosten etwa 1 bis 2 KB je Skript (in diesen Projekten 16 bis 61 KB insgesamt), weil das Paket
  die normalen Skriptdateien (für den Rückfall, wenn die Vorlage nicht passt) **und** die vorkompilierten Daten enthält.
- **Compress Files macht die vorkompilierten Daten nicht kleiner**: der Zuwachs ist mit und ohne Compress Files
  byte-genau gleich. Die Daten sind schon mit Zstd 19 gepackt, die Option speichert nur Dateien, die dadurch mindestens 10 %
  kleiner werden, also lässt sie sie unverändert. Compress Files lohnt sich für den Rest des Pakets (Szenen, Texturen,
  Audio; hier 0,3 % bis 55 %), nicht für die Skripte.
- Rechenregel: Bei einem Spiel mit 500 Skripten sind das grob 0,5 bis 1 MB mehr. Das ist bei Spielen mit Texturen und
  Audio klein, bei einem winzigen Spiel sichtbar. Wer jedes Kilobyte braucht, lässt `Vorkompilierte Skripte` aus; dann
  ändert sich die Ladezeit nicht, aber das Paket bleibt klein.
- Nicht gemessen: Ladezeit mit Compress Files und vorkompilierten Skripten zusammen (die Skriptdaten bleiben
  unkomprimiert, es gibt also keinen zusätzlichen Entpackschritt für sie).

## Beweis, dass nichts anders läuft

Ein Testmodus (nur Debug-Build, Umgebungsvariable) schickt jedes kompilierte Skript durch Speichern und Laden, bevor es
benutzt wird. Der komplette GDScript-Testlauf (`--test --test-case="*GDScript*"`) muss damit dieselben Ausgaben liefern
wie ohne.

## Stufen

1. Fundament (erster PR): Zeiger-Beschreibungen im Bytecode-Generator, Speichern/Laden einer `GDScriptFunction`, Testmodus
   mit Rundlauf. Noch keine Auswirkung auf Projekte (aus).
2. Skript-Zustand speichern/laden und der Lade-Hook in `GDScript::reload` mit Versionsprüfung, Prüfsumme, Bytecode-Prüfer und Rückfall (Tests mit beschädigten Dateien: `tests/test_precompiled.h`).
3. Export-Plugin, Cache-Ordner, Schalter in der Export-Voreinstellung, Protokoll (umgesetzt, siehe oben). Offen: Parser/Analyse aus dem Spiel nehmen (Bonus), feinere Abhängigkeiten im Cache.

## Parser und Analyse aus dem Spiel nehmen (Bonus)

Das geht erst nach Stufe 3 und nur, wenn der Entwickler zusagt, dass zur Laufzeit keine Skripte aus Text entstehen.
Noch benötigen sie: `GDScript.source_code = ...` mit `reload()`, das Neuerzeugen von Lambdas beim Hot Reload
(nur Editor), `get_global_class_name` und Skripte ohne Cache-Eintrag. Eine Prüfliste kommt mit Stufe 3.
