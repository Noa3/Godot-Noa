# Visuelle Programmierung in Godot-Noa

**Die `.gd`-Datei bleibt die Quelle. Der Graph ist eine zweite Ansicht auf dieselbe Datei.**
Rechtsklick auf ein `.gd` im FileSystem-Dock zeigt das normale Kontextmenü mit der Auswahl, was getan werden soll: **Open** (Code-Editor) und direkt darunter **Open as Visual Graph**. Im Reiter des Skript-Editors steht derselbe Eintrag im Rechtsklick-Menü. Beide Ansichten zeigen dasselbe Skript.

## Stand

| Stufe | Inhalt | Stand |
|---|---|---|
| 1 | Skript als Graph lesen (nur ansehen), automatische Anordnung, Code-Blöcke, Sprung zur Zeile | **dieses PR** |
| 2 | Im Graph bearbeiten: Code eines Knotens ändern, Anweisungen löschen und hinzufügen, Werte verbinden. Geschrieben wird nur der geänderte Bereich, mit Prüfung und Undo | **PR auf PR 55** |
| 3 | Ablaufdrähte (Reihenfolge ändern), Werte trennen und verschieben, Knotenpositionen merken (`foo.gd.layout`) | **PR auf PR 91** |
| 3b | Debugging: Haltepunkt und aktuelle Zeile im Graph hervorheben | geplant |
| 4 | Zustandsgraph (State Machine) und Ereignis-Knoten wie bei Unity Visual Scripting | offen |

## So sieht der Graph aus

Der Graph ist ein eigener Reiter im Hauptbereich (neben 2D, 3D und Skript, Name **Visual Script**). Er lässt sich wie jedes Dock verschieben, zum Beispiel nach unten oder in ein eigenes Fenster.

- **Ablaufzeile frei.** Die Anweisungen einer Funktion stehen von links nach rechts in einer Zeile. Verzweigungen (True, False, Loop Body) bekommen darunter eine eigene Bahn. Wertknoten stehen **unter** der Anweisung, die sie benutzt, links davon, sodass kein weißer Ablaufdraht hinter einem Wert läuft.
- **Einfache Werte eingeklappt.** Zahlen, Text, Mitglieder, Konstanten, Ketten wie `_platform_body.rotation` und Konstruktoren wie `Vector2(1, 2)` sind kein eigener Knoten, sondern ein Textfeld im Knoten, der sie benutzt. Das Feld lässt sich ändern (Enter übernimmt es, mit der üblichen Prüfung und Undo). Lokale Variablen bleiben Drähte. Mit **Fold simple values** aus sieht man wieder alles als Knoten.
- **Farben.** Kopfzeile nach Art: Ereignis (Funktion) gold, Ablauf (If, For, Return) violett, Variable blau, Aufruf grün, Wert grau, Code-Block braun. Drähte und Anschlüsse nach Typ (bool rot, int blau, float grün, String gold, Vector/Color violett, Array/Dictionary orange).
- **Ansicht.** Beim Öffnen passt sich der Zoom an (nicht kleiner als lesbar). **Fit** zeigt die ganze Funktion. Die Mitgliederliste links hat Symbole und ist breit genug für lange Namen.
- Texte sind ins Deutsche übersetzt.

## Bearbeiten (Stufe 2)

Oben im Reiter **Visual Script**:

- **Edit Code**: öffnet den Text des gewählten Knotens (Wert, Anweisung oder ganzer Block) und ersetzt genau diesen Bereich.
- **Add...**: Dialog mit Suche. Fügt eine Anweisung nach dem gewählten Knoten ein (ohne Auswahl: am Anfang der Funktion). Fertige Bausteine (Print, Variable, If, For, Warten, Return), **Custom Code...** und die eigenen Funktionen (siehe unten). Tabs im Text sind Einrückebenen, sie werden in die Einrückung des Skripts umgesetzt (Tabs oder Leerzeichen).
- **Delete** (auch Entf-Taste): entfernt die gewählten Anweisungen samt ihrer Zeilen. Ist es die einzige Anweisung eines Blocks, steht dort danach `pass`.
- **Wert verbinden**: Ausgang eines Knotens auf den Eingang eines anderen ziehen. Im Code wird der Ausdruck des Eingangs durch den Namen der Variable oder den Text des Wertes ersetzt (bei Rechnungen in Klammern, damit sich die Rangfolge nicht ändert). Wer den Wert vorher lieferte, verschwindet mit dem Text.
- **Undo / Redo**: gehen über den Skript-Editor (Strg+Z auch dort).

**Sicherheit.** Der Graph schreibt nie die Datei. Jede Änderung wird als eine Textänderung geplant und vor dem Anwenden geprüft (`GraphScriptEdit::check_change`):

1. Das Skript darf vorher keine Fehler haben, nachher auch keine (Parser). Die Typanalyse darf nicht schlechter werden (zum Beispiel ein Name, der an dieser Stelle nicht bekannt ist).
2. Außerhalb des Bereichs bleibt alles Zeichen für Zeichen gleich. Jede andere Funktion und jedes andere Mitglied muss danach genau denselben Text haben, die Liste der Funktionen bleibt gleich.
3. Besteht eine Prüfung nicht, passiert nichts. Eine Meldung nennt den Grund.

Die geprüfte Änderung geht in den **Text des offenen Skript-Editors** (nicht in die Datei). Deshalb gelten dessen Undo und Redo, und ungespeicherter Text wird nie überschrieben: Der Graph liest den Editor-Text, auch den ungespeicherten, und baut sich neu auf, wenn man tippt. Ist das Skript noch nicht offen, wird es im Hintergrund geöffnet. Gespeichert wird erst mit Strg+S. Weicht der Text vom Stand des Graphen ab, wird der Graph erst aktualisiert und die Änderung abgelehnt, statt auf veraltetem Stand zu schreiben.

## Ablaufdrähte, Werte trennen, Positionen (Stufe 3)

- **Reihenfolge ändern:** einen weißen Ablaufdraht vom Ausgang einer Anweisung (Next, Done, True, False, Loop Body oder Start der Funktion) auf den Eingang einer anderen Anweisung ziehen. Die andere Anweisung (mit allem, was in ihrem Block steht) wird an diese Stelle **verschoben**: bei Next/Done direkt hinter die Anweisung samt Block, bei True/False/Loop Body/Start an den Anfang dieses Blocks. Die Zeilen werden neu eingerückt. Bleibt dadurch ein Block leer, steht dort `pass`. Kommentare über einer Anweisung bleiben stehen, wo sie sind. Es ist eine einzige Textänderung (ein Undo-Schritt), mit denselben Prüfungen wie alle Änderungen.
- **Wert trennen:** das Drahtende am Eingang anfassen und auf leere Fläche loslassen. Der Eingang bekommt einen Standardwert passend zum Typ. Gewählt wird der erste, bei dem die Typanalyse keinen neuen Fehler meldet: der Typ des Eingangs oder des entfernten Werts, dann `null`, `0`, `0.0`, `""`, `false`, `Vector2.ZERO`, `Vector3.ZERO`, `Color.WHITE`, `[]`, `{}`. Ein `int`-Parameter bekommt so `0`, ein `Vector3` `Vector3.ZERO`, und `null` bleibt dort, wo der Typ es zulässt. Dasselbe Drahtende auf einen anderen Eingang loslassen **verschiebt** den Wert dorthin, der alte Eingang bekommt den Standardwert.
- **Minimap:** zeigt die Knoten samt Ansicht, nicht den ganzen Scrollbereich (der reicht eine Fenstergröße über die Knoten hinaus, auf breiten Bildschirmen waren die Knoten nur wenige Pixel groß). Dafür hat `GraphEdit` den C++-Haken `get_minimap_bounds()` (nicht für Skripte, Standard unverändert), `GraphScriptGraphEdit` überschreibt ihn. Die Knoten erscheinen dort in der Farbe ihrer Titelleiste (`get_minimap_node_color()`), damit man die Arten unterscheiden kann.
- **Drahtführung:** Drähte laufen nicht mehr als Kurve quer durch Knoten. Trifft die normale Kurve einen Knoten, nimmt der Draht einen eckigen Weg mit abgerundeten Ecken: kurzes Stück aus dem Ausgang, dann in den freien Streifen zwischen den Knotenreihen (oder über beziehungsweise unter dem Knoten) und in den Eingang. Frei laufende Drähte behalten ihre Kurve. Gewählt wird der kürzeste Weg, der keinen Knoten berührt; gibt es keinen, bleibt es bei der Kurve. Umgesetzt in `GraphScriptGraphEdit::get_connection_line` (rechnet nur mit Rechtecken, deshalb als Test prüfbar).
- **Draht ins Leere ziehen (Hinzufügen-Menü mit Typ):** Zieht man einen Draht von einem Wert-Ausgang (zum Beispiel einer Variablen oder einem Parameter) auf leere Fläche, öffnet sich das Hinzufügen-Menü mit den Einträgen, die diesen Wert aufnehmen können: eine Funktion, die einen Parameter dieses Typs hat (unbekannte Typen passen überall, `int` passt auf `float`, eine Unterklasse auf ihre Basisklasse), und die Grundbausteine (`print(...)`, `var ... = ...`, `if ...` nur für `bool`, `return ...`). Der Wert steht schon im Aufruf (`Healing.heal(null, hp)`), die anderen Parameter bekommen Platzhalter. Eingefügt wird direkt hinter der Anweisung, die den Wert macht (bei Parametern am Anfang der Funktion). Ein Ablauf-Draht (`Next`) ins Leere öffnet das normale Menü und fügt hinter dieser Anweisung ein. Werte, die nur Teil eines Ausdrucks sind (zum Beispiel das Ergebnis von `a + b`), müssen erst in einer Variablen stehen. Die Typanalyse prüft das Ergebnis wie jede Änderung (zum Beispiel eine Schleifenvariable außerhalb der Schleife wird abgelehnt).
- **Methoden und Properties der Engine:** Ist der Typ des Werts bekannt (`var l = Label.new()`, `var v := Vector3(...)`, `: Node`, Literale), bietet dasselbe Menü zusätzlich die Methoden und Properties dieses Typs aus der Klassen-Datenbank (`GraphScriptClassMembers`): ganz oben **Common** (`queue_free`, `add_child`, `get_node`, `connect`, `show`, `append`, `normalized`, ...), dann die Klasse selbst, dann ihre Basisklassen bis `Object`. Eine Methode wird zur Anweisung (`l.queue_free()`), liefert sie etwas, steht es in einer neuen Variablen (`var node = l.get_node(NodePath())`). Properties heißen "Set text" und werden zu `l.text = ""`. Argumente ohne Vorgabe bekommen Platzhalter nach Typ, virtuelle (`_ready`), private und statische Methoden fehlen. Eingebaute Typen (`Vector3`, `String`, `Array`, ...) laufen über die Variant-Tabellen. Der Typ wird nur aus eindeutigen Initialisierern abgeleitet, sonst bleibt er leer und es gibt keine Klassenmitglieder.
- **Positionen:** wer einen Knoten verschiebt, speichert die Position in `<skript>.gd.layout` (JSON mit Tabs und sortierten Schlüsseln, klein und Git-freundlich). Nur Knoten, die nicht dort stehen, wo die automatische Anordnung sie hinsetzt, stehen in der Datei. Ein Knoten wird über seine Stelle in der Funktion wiedergefunden (Zeilenabstand zum Funktionsanfang, Spalte, Titel), nicht über eine Nummer: Zeilen über der Funktion ändern nichts. Ändert sich der Code der Funktion, fallen betroffene Knoten auf die automatische Anordnung zurück. **Auto Layout** vergisst die Positionen der gewählten Funktion (und löscht die Datei, wenn sie leer wird). Die Datei ist keine Ressource und kommt nicht in ein exportiertes Spiel. Im Projekt-Fenster wandert sie wie die `.uid`-Datei mit: Verschieben, Umbenennen, Duplizieren und Löschen der `.gd` nehmen `<skript>.gd.layout` mit (Kernmechanismus `EditorFileSystem::add_companion_extension`, das Modul meldet `.layout` an; weitere Begleitdateien lassen sich so ebenfalls anmelden). Die `.gd` bleibt die einzige Quelle für das, was das Skript tut.
- **Nicht möglich** (mit Meldung statt Änderung): eine Anweisung in ihren eigenen Block schieben, in einen Zweig ohne Anweisung (zum Beispiel ein nicht vorhandenes `else`), Anweisungen, die sich eine Zeile mit anderem Code teilen, und alles, was nach der Prüfung ungültig würde.

**Noch nicht im Graph**: neue Zweige (`else`, `elif`) anlegen und Debug-Hervorhebung. Das geht weiterhin im Code.

## Warum diese Richtung

Drei Wege wurden verglichen.

| | A: Godot-3-VisualScript zurückholen | B: bestehende Erweiterung nutzen | C: Graph als Ansicht auf die `.gd` (gewählt) |
|---|---|---|---|
| Quelle | eigene `.vs`-Ressource | eigene Datei der Erweiterung | die `.gd`-Datei |
| Laufzeit | eigene Skriptsprache, langsam, nicht typisiert | Orchestrator: eigene Skriptsprache; Hengo: erzeugt `.gd`, aber nur in eine Richtung | die normale GDScript-VM |
| Eigene Knoten | alter Mechanismus | je nach Erweiterung | jede eigene Funktion ist ein Knoten |
| Debugging | alter Debugger | je nach Erweiterung | Haltepunkte der `.gd`, Zeile → Knoten |
| Git | Ressourcen mit Positionen im Text | je nach Erweiterung | die `.gd`, Lage getrennt |
| Im Spiel | Laufzeit nötig | Laufzeit oder erzeugte Dateien | nichts (nur Editor) |
| Natives Übersetzen | nicht möglich | nur bei Hengo | wie jedes GDScript |

- **A** wurde in Godot 4.0 entfernt, weil kaum jemand es nutzte (laut Umfrage 0,5 %), es keine Spielbausteine mitbrachte und der Code an der alten Skript-API hing. Eine Wiederbelebung bringt eine zweite Skriptsprache mit, die jedes Godot-Update mitgezogen werden müsste.
- **B** gibt es schon: [Orchestrator](https://github.com/Vahera/godot-orchestrator) (Apache-2.0, GDExtension, aktiv, Godot 4.6 bis 4.8), [Hengo](https://github.com/Henrique-Henrique/Hengo) (MIT, Beta, erzeugt `.gd`) und [FlowKit](https://github.com/LexianDEV/FlowKit) (MIT, Event-Sheets). Sie sind als Erweiterung gut. Für den Fork passt keine, weil sie eine eigene Quelle neben dem Skript haben: wer im Graph baut, kann den Text nicht mehr frei bearbeiten, und umgekehrt.
- **C** vermeidet das. Es gibt nur eine Quelle, also kein Auseinanderlaufen, kein "Generated, do not edit" und keine zweite Sprache.

Nutzer, die Orchestrator oder Hengo mögen, können sie weiter als Erweiterung installieren. Der Fork hängt von keiner ab.

## So wird Code zu Knoten

Der Leser nutzt den **GDScript-Parser der Engine** (`GDScriptParser`). Dadurch versteht er genau die Sprache, die auch läuft, inklusive Godot-Updates.

| Code | Knoten |
|---|---|
| `func name(a: int)` | Einstiegsknoten mit Ausgängen für die Parameter |
| `print("x")` als Zeile | Aufruf-Knoten mit Ausführungs-Ein/Ausgang |
| `a + b`, `not x`, `x if c else y`, `as T`, `is T` | Wert-Knoten ohne Ausführungsanschluss |
| `obj.prop`, `a[i]`, `$Pfad`, `preload(...)`, Zahlen, Texte | Wert-Knoten |
| `var x := ...`, `const`, `x = ...`, `x += ...`, `obj.prop = ...` | Variablen-/Eigenschafts-Knoten |
| `if`, `for`, `while`, `return`, `break`, `continue`, `pass`, `assert`, `await` | Ablauf-Knoten (`if` hat True, False, Next) |
| `match`, Lambdas, lange Arrays/Dictionaries | **Code-Block** mit dem Originaltext |

**Nichts geht verloren.** Was der Leser (noch) nicht zerlegt, erscheint als Code-Block mit dem unveränderten Text. Weißer Anschluss = Ablauf, farbiger = Wert. Ein lokaler Name wie `x` ist direkt mit dem Knoten verbunden, der ihn anlegt.

## Regeln für das Schreiben (Stufe 2)

Jeder Knoten kennt den Bereich im Text (Zeile und Spalte von bis), aus dem er gelesen wurde.

1. **Nur der geänderte Bereich wird ersetzt.** Wird ein Knoten geändert, wird nur sein Textbereich neu geschrieben. Der Rest der Datei bleibt Byte für Byte gleich, auch Kommentare, Leerzeilen und Einrückung.
2. **Neue Knoten** werden als neue Zeilen an der passenden Stelle eingefügt, mit der Einrückung der Umgebung. Neue Variablen und Parameter bekommen Typen (`var x: int = ...`), damit der Code typisiert bleibt und vom nativen Export (Thread "Skripte beim Export zu nativem Code") genutzt werden kann.
3. **Gelöscht** wird nur der Bereich des Knotens. Ein Kommentar in der Zeile davor oder dahinter bleibt.
4. **Code-Blöcke** sind selbst Knoten: Ihr Text ist bearbeitbar und wird 1:1 zurückgeschrieben.
5. **Änderungen von außen** (Text im Code-Editor, Git-Merge) werden erkannt, indem die Datei neu gelesen wird. Der Graph baut sich aus der Datei neu auf. Es gibt keinen Zwischenstand, der veralten kann.

## Wohin mit den Positionen

Positionen gehören nicht in den Code. Vorschlag für Stufe 3: eine kleine Textdatei **neben dem Skript** (`player.gd.layout`), eine sortierte Zeile pro Knoten. Der Schlüssel ist die Stelle im Code (`_ready/2/1` = Funktion, 3. Anweisung, 2. Teil), nicht eine Zufallszahl. So gibt es bei Git-Merges kaum Konflikte, die Datei darf auch fehlen, und für Knoten ohne Eintrag gilt die **automatische Anordnung** (ist schon in Stufe 1 drin: Ablauf läuft links nach rechts, Werte sitzen links neben dem Knoten, der sie braucht).

## Eigene Knoten schreiben

**Jede öffentliche Funktion der eigenen Skripte ist ein Knoten.** Es gibt nichts zu registrieren. Im Dialog **Add...** erscheinen, mit Suche (Name, Kategorie und Beschreibung):

| Quelle | Kategorie | Aufruf im Code |
|---|---|---|
| Funktionen des offenen Skripts | `This Script` | `funktion(...)` |
| alle Funktionen von Autoload-Skripten (`.gd`) | `Autoloads/<Name>` | `<Name>.funktion(...)` |
| **statische** Funktionen von Skripten mit `class_name` | `Classes/<Klasse>` | `<Klasse>.funktion(...)` |

Funktionen, die mit `_` beginnen, gelten als privat und fehlen. Autoloads, die Szenen sind, werden noch nicht gelesen. Nicht statische Funktionen eines `class_name`-Skripts brauchen ein Objekt und kommen später (Knoten mit Ziel-Anschluss).

**So schreibt man einen Baustein:**

```gdscript
class_name Healing
extends RefCounted

## Heals the target.
## It must have a health property.
## @category Gameplay/Health
static func heal(target: Node, amount: int, tint: Color = Color.RED) -> void:
	target.health += amount
```

- Der `##`-Kommentar direkt über der Funktion ist die **Beschreibung** im Dialog (Zeilenumbrüche bleiben).
- Eine Zeile `@category Ordner/Unterordner` darin legt die **Kategorie** fest. Ohne sie gilt die Standardkategorie aus der Tabelle. Die Zeile erscheint nicht in der Beschreibung.
- Die **Signatur** (Namen, Typen, Rückgabe) zeigt der Dialog, die Anschlüsse im Graph sind die Parameter. Mit Typen (`amount: int`) ist der Baustein später auch für den nativen Export gut lesbar.
- Beim Einfügen steht im Code ein Aufruf mit **Platzhaltern** passend zum Typ (`Healing.heal(null, 0)`). Parameter mit Vorgabewert fehlen im Aufruf. Danach zieht man Werte auf die Anschlüsse, die Platzhalter werden dabei ersetzt.
- Jeder Einfügeschritt wird wie jede andere Änderung vorher geprüft. Kennt die Typanalyse den Namen nicht (zum Beispiel ein Autoload, das nicht eingetragen ist), wird abgelehnt.

Die Funktionen der Engine selbst (Methoden von `Node`, `Input`, ...) kommen als eigener Schritt aus der Klassen-Datenbank. **Vorlagen** (mehrere Knoten, die zusammen gehören) können später als `.gd`-Schnipsel im Projekt liegen.

## Neue Funktionen und Variablen anlegen

In der Werkzeugleiste öffnet **New** zwei Dialoge, **Function...** und **Variable...**. Beides ist wie jede andere Änderung eine einzelne Textänderung im offenen Skript-Editor (Undo mit Strg+Z dort), vorher geprüft von `GraphScriptEdit::check_change`.

- **Funktion:** Name, optional Parameter (`delta: float`) und Rückgabetyp. Die Funktion kommt ans Ende des Skripts, mit zwei Leerzeilen davor und dem Rumpf `pass`. Mit Rückgabetyp steht im Rumpf ein typischer Standardwert (`return 0.0`), damit das Skript gültig bleibt. Danach zeigt der Graph die neue Funktion, und sie steht im Hinzufügen-Menü unter "This Script".
- **Variable:** Name, optional Typ und Startwert, optional `@export`. Sie kommt hinter die letzte Variable am Anfang des Skripts, sonst hinter Konstanten/Signale, sonst hinter `extends`.
- **Signal:** Name und optional Parameter. Es kommt hinter das letzte Signal, sonst direkt unter `extends`.
- **Konstante:** Name, Wert (Pflicht) und optional Typ. Sie kommt hinter die letzte Konstante, sonst hinter Signale und Enums.
- **Parameter für die gezeigte Funktion:** Name, optional Typ und Standardwert, am Ende der Parameterliste der Funktion, die gerade im Graphen steht. Mit Standardwert passen alle Aufrufe weiter. **Ohne** Standardwert passen die Aufrufe im selben Skript nicht mehr: sie werden **nicht** verändert, sondern mit Zeilennummern gemeldet (Status und Hinweis). Aufrufe aus anderen Skripten kann der Graph nicht finden. Die Typprüfung nimmt dabei genau so viele neue Fehler hin, wie Aufrufe gefunden wurden, und keinen mehr.
- Der Name muss frei sein (Funktionen und Member). Passt der Startwert nicht zum Typ, oder sind die Parameter ungültig, bleibt der Dialog offen und zeigt die Meldung. Das Skript wird in dem Fall nicht verändert.
- `check_change` lässt dabei genau **eine** neue Funktion oder **ein** neues Member zu (`ADDITION_FUNCTION`, `ADDITION_MEMBER`, mit dem Namen); alles andere muss wie vorher bleiben.

## Statements an Zweiganfang und `else`/`elif` aus dem Graphen

Zieht man einen Ablaufdraht aus einem Ausgang ins Leere, öffnet sich das Hinzufügen-Menü, und die neue Anweisung kommt dorthin, wohin der Ausgang führt:

- **Next / Done:** direkt hinter die Anweisung (bei Schleifen und `if` hinter den ganzen Block).
- **Start der Funktion:** vor die erste Anweisung.
- **True / False / Loop Body:** vor die erste Anweisung dieses Zweigs. Besteht der Zweig nur aus `pass`, ersetzt die neue Anweisung das `pass`.
- **False eines `if` oder `elif` ohne `else`:** legt das `else:` hinter dem `if` an und setzt die gewählte Anweisung hinein. Im Menü steht dort zusätzlich **Else If**, das stattdessen einen `elif true:`-Zweig anlegt (die Bedingung ändert man mit "Edit Code").
- Führt False in einen `elif`, wird abgelehnt: die Anweisung gehört dann in einen der Zweige dort. Das `else` am Ende einer Kette legt man am False-Ausgang des letzten `elif` an.

Alles ist wie sonst eine einzelne, vorher geprüfte Textänderung (`GraphScriptEdit::plan_insert_at_output`).

## Draht aus einem Eingang ins Leere: was liefert den Wert

Zieht man einen Draht von einem Wert-Eingang (der noch keinen Draht hat) ins Leere, fragt das Menü, was den Wert liefern soll. Der Ausdruck im Code an dieser Stelle (zum Beispiel das Literal `"hello"`) wird durch die Wahl ersetzt:

- **This Function:** Parameter und Variablen, die an dieser Stelle schon da sind (auch die Schleifenvariable, wenn die Anweisung in der Schleife steht).
- Variablen und Funktionen des Skripts, der Autoloads und von `class_name`-Skripten sowie Methoden und Eigenschaften der geerbten Engine-Klasse. Es erscheinen nur Einträge, deren Typ zum Eingang passt, Funktionen ohne Rückgabewert (`-> void`) nie.
- **Custom Value...** fragt nach einem beliebigen Ausdruck. Er wird bei Bedarf in Klammern gesetzt, damit er in einem größeren Ausdruck seine Bedeutung behält.

Welchen Typ der Eingang nimmt, steht im Code: bei `var x: int = ...` der geschriebene Typ, bei `var s := "t"` der Typ des Werts (Literale und Konstruktoren liest der Reader direkt, bei Ausdrücken wie `a * 2.0` fragt die Ansicht die Typanalyse). Ein anderer Typ würde die Variable verändern und taucht im Menü nicht auf. Variablen des Skripts ohne geschriebenen Typ (`var title := "abc"`) bekommen im Menü den Typ ihres Werts, wenn er klar ist. Nimmt man den Wert einer solchen Variable weg, setzt der Graph einen passenden Standardwert (`0.0` statt `0`).

Es ist eine einzelne, vorher geprüfte Textänderung (`GraphScriptEdit::plan_set_input`, Strg+Z im Skript-Editor macht sie rückgängig). Ein Eingang, der im Code noch keinen Wert hat (`print()`), lässt sich so nicht füllen: dort zuerst etwas in den Code schreiben. Ein bloßer Klick auf den Eingang ohne Ziehen ändert nichts.

## Such-Popup als Hinzufügen-Menü

Das Hinzufügen-Menü (Knopf "Add..." und alle Drähte ins Leere) ist das allgemeine Such-Popup der Graph-Editoren (`GraphSearchPopup`, Modul `visual_shader`, dasselbe wie im Shader-Graphen): ein paar Buchstaben tippen, mit Pfeil hoch/runter wählen, Enter. Die Suche bewertet Treffer im Namen höher als in Kategorie und Beschreibung, die letzten Auswahlen stehen oben unter "Recent". Das Popup öffnet sich dort, wo der Draht losgelassen wurde (beim Knopf darunter), und zeigt oben, wofür die Wahl ist ("Add after this Statement", "Use as Input"). Ohne Suchtext sind "This Function", "Common", "Basics" und "This Script" offen, der Rest zugeklappt. Unten steht die Signatur, die Beschreibung und der Text, der eingefügt wird. Ist das Modul `visual_shader` nicht eingebaut, nimmt die Ansicht den bisherigen Dialog.

## Geerbte Methoden und Methoden von `class_name`-Skripten im Hinzufügen-Menü

- **Hinzufügen...** zeigt jetzt auch, was das Skript erbt: die Funktionen und Variablen der Skripte, die es mit `extends` erweitert (Ordner "Inherited/Klasse"), und die Methoden und Properties der Engine-Klasse am Ende der Kette, ohne Vorsatz (`queue_free()`, `add_child(...)`, `position = Vector3.ZERO`). Häufige Aufrufe stehen oben unter "Common".
- Zieht man einen Draht von einer Variablen, deren Typ ein Skript mit `class_name` ist, bietet das Menü dessen Funktionen und Variablen an (Ordner "Classes/Name"), zusätzlich zu allem, was es erbt, bis hin zur Engine-Klasse. Funktionen und Variablen mit `_` am Anfang bleiben weg.
- Gelesen wird die Datei des Skripts (GDScript); C#-Skripte, innere Klassen und `extends "res://..."` über mehrere Stufen werden nicht verfolgt.

## Laufenden Knoten beim Spielen hervorheben

Hält das Spiel an (Haltepunkt, Schritt, Fehler), leuchtet im Graphen der Knoten der aktuellen Zeile: hellerer Hintergrund, gelber Rand und ein "▶" vor dem Titel. Die Ansicht wechselt dazu in die passende Funktion und scrollt zum Knoten; die Statuszeile nennt die Zeile. Läuft das Spiel weiter, verschwindet die Markierung wieder. Die Quelle ist dieselbe wie im Skript-Editor (Signale `set_execution`/`clear_execution` des Debuggers), es gibt keinen eigenen Debug-Kanal und nichts davon landet im exportierten Spiel.

Haltepunkte setzt der Knopf "Breakpoint" in der Werkzeugleiste: er schaltet den Haltepunkt der Zeile des gewählten Knotens um, im Skript-Editor sieht man ihn am selben Ort. Anweisungen auf einer Zeile mit Haltepunkt tragen ein "●" vor dem Titel.

Grenzen: Der Knoten wird nach der Zeile gewählt (innerster Anweisungsknoten, der die Zeile enthält). Läuft das Spiel in einem Skript, dessen Graph nicht offen ist, passiert nichts.

## Vergleich mit Unity Visual Scripting

Aus der öffentlichen Dokumentation übernehmen wir den Arbeitsablauf, nicht den Code: Script Graph mit Ablauf- und Wertanschlüssen, Knoten nach Kategorien, eigene Bausteine als normale Funktionen. Unity speichert den Graphen als eigenes Asset. Hier ist es das Skript selbst, deshalb gibt es auch keinen "Graph oder Text"-Streit.

## Was nicht im Spiel landet

Das Modul `modules/graph_script` ist **nur im Editor** (`env.editor_build`). Export-Templates und fertige Spiele enthalten davon nichts, und es gibt keine Laufzeitteile. Was läuft, ist das normale GDScript.

## Grenzen

- Noch nicht auf Noas PC ausprobiert. Der Parser-Teil und das Bearbeiten haben Tests (`tests/test_graph_script.h`, `tests/test_graph_script_edit.h`).
- Typen der Anschlüsse stammen nur aus dem, was im Code steht (`: int`, `as T`), nicht aus der Typanalyse des Compilers.
- Port-Namen von Aufrufen sind `arg0`, `arg1`, ... Die echten Parameternamen kommen mit der Klassen-Datenbank.
- Die Ansicht folgt dem Text im Skript-Editor (kurz nach dem Tippen). Gelesen wird nur ein Skript ohne Fehler zum Bearbeiten.
- `match`, Lambdas und innere Funktionen von Lambdas erscheinen als Code-Block.
