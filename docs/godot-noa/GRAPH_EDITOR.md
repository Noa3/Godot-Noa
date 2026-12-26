# Graph-Editor (VisualShader) wie Shader Graph: Vergleich und Stand

Ziel: Der Graph-Editor soll dort aussehen und sich so bedienen lassen wie Unitys Shader Graph, wo
es zählt, und ist sonst für Entwickler gebaut. Vorbild sind nur Unitys öffentliche Doku und
Oberfläche. Kein Unity-Code, keine Unity-Dateien, eigene Icons.

## Was der VisualShader-Editor schon kann (am Code geprüft)

| Shader Graph | VisualShader (Master) |
|---|---|
| Knotensuche mit Typfilter | Dialog "Add Node" mit Suche. Ein Draht, der ins Leere gezogen wird, öffnet ihn mit Filter auf den Porttyp. Keine Leertaste. |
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
| Fehlermarke am Knoten | Fehlt (Fehler stehen nur unter dem Code). |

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

Die Klassen stehen in `modules/visual_shader/editor/shader_graph_panels.{h,cpp}` und kennen
VisualShader nicht:

- `ShaderGraphFloatingPanel`: schwebendes Feld. `set_title`, `set_content(Control*)`,
  `set_default_layout`, `get_state` und `set_state` (Dictionary, zum Speichern), Signale
  `layout_changed` und `close_requested`. Elternknoten ist ein beliebiges `Control` über dem Graphen
  (im VisualShader-Editor `GraphEdit::get_top_layer()`).
- `ShaderGraphBlackboard`: Liste in Abschnitten. Der Besitzer füllt sie mit `clear`, `add_section`,
  `add_entry`, `finish_update` und hört auf `entry_selected`, `entry_renamed`,
  `entry_remove_requested`, `add_requested`. Ziehen liefert ein Dictionary mit `type` =
  `ShaderGraphBlackboard::get_drag_type()`, `section`, `id`, `name`.
- `ShaderGraphInspector`: Kopf, optionales Namensfeld und ein `EditorInspector`. `edit(Object*, Titel, Icon,
  Namensbeschriftung, Name)`, `clear(Hinweis)`, Signale `name_changed` und `property_edited`.

Eigene Icons: `editor/icons/ShaderGraphBlackboard.svg`, `ShaderGraphInspector.svg`.

## Noch offen

Teil 2: Suchfenster (Leertaste, Typfilter, Tastatur) als allgemeine Klasse, Fehlermarke am Knoten.
Teil 3: Notizzettel, Umleitpunkt per Doppelklick auf den Draht.
Offen und nicht geplant: Feld-Docking an die Seitenränder (die Felder schweben).
