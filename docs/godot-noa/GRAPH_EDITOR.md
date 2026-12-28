# Graph-Editor (VisualShader) wie Shader Graph: Vergleich und Stand

Ziel: Der Graph-Editor soll dort aussehen und sich so bedienen lassen wie Unitys Shader Graph, wo
es zählt, und ist sonst für Entwickler gebaut. Vorbild sind nur Unitys öffentliche Doku und
Oberfläche. Kein Unity-Code, keine Unity-Dateien, eigene Icons.

## Was der VisualShader-Editor schon kann (am Code geprüft)

| Shader Graph | VisualShader (Master) |
|---|---|
| Knotensuche mit Typfilter | Dialog "Add Node" mit Suche. Ein Draht, der ins Leere gezogen wird, öffnet ihn mit Filter auf den Porttyp. Keine Leertaste. (Teil 2 ersetzt das durch das Such-Popup.) |
| Vorschau am Knoten | Ja, pro Port, einklappbar. |
| Farben nach Typ | Ja (Portfarben). |
| Gruppen | `VisualShaderNodeFrame` (Rahmen mit Titel und Farbe) und `VisualShaderGroup` (wiederverwendbare Untergraphen). |
| Redirect-Knoten | `VisualShaderNodeReroute`. |
| Master-Ausgabe mit Vertex und Fragment | Ausgabeknoten je Funktion (Vertex, Fragment, Light), Umschalter oben. |
| Generierten Code ansehen | Ja ("Show generated shader code"). |
| Minimap, Raster, Zoom | Ja. |
| Blackboard (Eigenschaften) | Nur die Liste "Filter Parameters" unter der Vorschau, ohne Anlegen, Umbenennen, Ziehen. |
| Graph Inspector | Fehlt. Knoteneigenschaften nur auf dem Knoten. |
| Main Preview verschiebbar | Fest in der rechten Spalte. |
| Notizzettel | Fehlt (Rahmen ohne Titel sind der Ersatz). |
| Fehlermarke am Knoten | Fehlt (Fehler stehen nur unter dem Code). Teil 2 bringt sie. |

## Was dieser Teil bringt (Teil 1: Felder)

Drei schwebende Felder über dem Graphen: **Blackboard**, **Graph Inspector** und **Main Preview**.
Jedes lässt sich an der Titelleiste verschieben, am Griff unten rechts in der Größe ändern, per
Doppelklick auf den Titel falten und mit dem X schließen. Die Lage steht je Projekt in
`vs_editor_cache.cfg` (Abschnitt `panels`). Die Schalter für Blackboard und Graph Inspector sitzen in der
Werkzeugleiste, die Vorschau hat ihren alten Schalter behalten.

- Blackboard: Abschnitte **Parameters** (alle Parameterknoten aller Funktionen) und **Varyings**.
  `+` legt einen Parameter an (Menü mit den Typen) oder öffnet den Varying-Dialog. Doppelklick oder
  F2 benennt um, Entf oder der Papierkorb löscht (mit Undo). Ein Eintrag lässt sich in den Graphen
  ziehen und erzeugt dort einen `ParameterRef`. Ein Klick wählt den Knoten im Graph Inspector und
  springt zu ihm, wenn er in der gezeigten Funktion liegt.
- Graph Inspector: zeigt alle Eigenschaften des gewählten Knotens (Hint, Min, Max, Standardwert ...).
  Der Name eines Parameters steht oben im Kopf. Änderungen laufen über Undo und Redo und erneuern den
  Knoten im Graphen.

## Schnittstelle für andere Graph-Editoren

Die Klassen stehen in `modules/visual_shader/editor/graph_panels.{h,cpp}` und kennen
VisualShader nicht:

- `GraphFloatingPanel`: schwebendes Feld. `set_title`, `set_content(Control*)`,
  `set_default_layout`, `get_state` und `set_state` (Dictionary, zum Speichern), Signale
  `layout_changed` und `close_requested`. Elternknoten ist ein beliebiges `Control` über dem Graphen
  (im VisualShader-Editor `GraphEdit::get_top_layer()`).
- `GraphBlackboard`: Liste in Abschnitten. Der Besitzer füllt sie mit `clear`, `add_section`,
  `add_entry`, `finish_update` und hört auf `entry_selected`, `entry_renamed`,
  `entry_remove_requested`, `add_requested`. Ziehen liefert ein Dictionary mit `type` =
  `GraphBlackboard::get_drag_type()`, `section`, `id`, `name`.
- `GraphInspector`: Kopf, optionales Namensfeld und ein `EditorInspector`. `edit(Object*, Titel, Icon,
  Namensbeschriftung, Name)`, `clear(Hinweis)`, Signale `name_changed` und `property_edited`.

Eigene Icons: `editor/icons/GraphBlackboard.svg`, `GraphInspector.svg`.

## Teil 2: Suche und Fehlermarken

- **Such-Popup** (`GraphSearchPopup`, `graph_search_popup.{h,cpp}`): Leertaste im Graphen
  (beim Loslassen, damit Leertaste plus Maus weiter schwenkt) oder ein Draht, der ins Leere gezogen
  wird, öffnet ein kleines Suchfenster an der Maus. Mehrere Suchwörter, Treffer im Namen zählen mehr als
  in Kategorie und Beschreibung, Pfeiltasten, Enter, Esc, Doppelklick. Ohne Text: Kategorien, zuletzt
  gewählte Knoten oben. Der Typfilter zeigt nach einem Draht nur Knoten mit passendem Port. Der
  Dialog "Add Node..." in der Werkzeugleiste bleibt wie er ist.
  Allgemeine Klasse: Einträge mit `add_entry(id, name, kategorie, beschreibung, icon, input_mask,
  output_mask)`, `set_type_filter`, `popup_at`, Signale `entry_chosen(id)` und `canceled`. Die Masken
  haben ein Bit je Porttyp (Numerierung gehört dem Besitzer), `MASK_KNOWN` markiert, dass die Ports
  bekannt sind.
- **Fehlermarke am Knoten**: Nach jeder Änderung wird der erzeugte Shader geprüft. Liegt der Fehler in
  den Zeilen eines Knotens (der erzeugte Code nennt jeden Knoten in einem Kommentar), bekommt dieser
  Knoten einen roten Rand, die Fehlermeldung steht im Tooltip. Die Marke verschwindet, sobald der Fehler
  weg ist. Das geht auch ohne offenes Codefenster.

## Teil 3a: Umleitpunkt

Doppelklick auf einen Draht setzt dort einen Umleitpunkt (`VisualShaderNodeReroute`), wie in Unity.
Dasselbe geht weiter über Rechtsklick auf den Draht > Insert New Reroute. Die Datei ändert sich nicht.
Dazu ein Fix im Such-Popup: Das Schließen ohne Auswahl wird jetzt über die Fenster-Benachrichtigung
erkannt (das Signal `popup_hide` ließ sich bei dieser Klasse nicht verbinden).

## Teil 3b: Notizzettel

Add Node / Leertaste > "Sticky Note" legt einen gelben Rahmen ohne Schrumpfen und ohne Anhänge-Hinweis an.
Der Text ist der Titel (Doppelklick auf den Titel ändert ihn). Gespeichert wird ein normaler
`VisualShaderNodeFrame`, die Datei bleibt also mit jedem Godot lesbar. Ein getönter Rahmen ohne
Autoshrink zeigt den Hinweis "Drag and drop nodes here" nicht mehr.

## Klassen für andere Editoren

Die allgemeinen Teile heißen `GraphFloatingPanel`, `GraphBlackboard`, `GraphInspector` und `GraphSearchPopup`
(Dateien `graph_panels.*`, `graph_search_popup.*`), sind auf Editor-Ebene in ClassDB registriert und mit
Klassendoku in `modules/visual_shader/doc_classes/` beschrieben. Editor-Plugins in GDScript können sie
direkt benutzen (`ClassDB.class_exists("GraphBlackboard")` prüft, ob sie da sind).

## Noch offen

Master-Stack mit Vertex- und Fragment-Blöcken (nur eine Ansicht, die gespeicherte Datei bleibt
Godot-kompatibel, Blöcke mit Verbindung oder Wert bleiben sichtbar).
Offen und nicht geplant: Feld-Docking an die Seitenränder (die Felder schweben).
