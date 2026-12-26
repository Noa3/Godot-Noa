# UI Toolkit (Modul `ui_toolkit`): UXML und USS in Godot-Noa

Stufe 1 von „UI Builder wie in Unity“. Das Modul liest Unitys UI-Formate direkt, ohne sie umzuwandeln:

- **UXML** (`.uxml`, Aufbau) wird zu `VisualTreeAsset`.
- **USS** (`.uss`, Stile) wird zu `StyleSheet`.
- **`UIDocument`** (Knoten) zeigt eine UXML-Datei in der Szene, wie Unitys UIDocument-Komponente.
- **`PanelSettings`** (Ressource): Skalierung (konstant oder nach Referenzauflösung) und Theme.
- **`VisualElement`** (Knoten): Container mit Flexbox-Layout und Stil-Zeichnung.

Alle anderen Elemente sind normale Godot-Controls (`Label`, `Button`, `LineEdit`, `CheckBox`, ...). Eingabe, Fokus, Schrift,
Barrierefreiheit und Export laufen damit weiter über Godot. Das Modul ist optional (`can_disable_if_unused`): Ein Spiel ohne
UXML/USS und ohne diese Klassen bekommt es nicht in die Export-Vorlage.

## Beispiel

```
docs/godot-noa/examples/ui_toolkit_demo/   (main.uxml, main.uss, main.gd, main.tscn)
```

```gdscript
extends UIDocument

func _ready() -> void:
    var root := get_root_visual_element()          # wie rootVisualElement
    root.query("#more").pressed.connect(_on_more)  # wie root.Q<Button>("more")
    root.query(".card:hover")                      # Selektoren wie in USS
```

`get_root_visual_element()` gibt es schon in `_ready()`, wie `OnEnable` in Unity. Für Elemente, die keine `VisualElement` sind
(`Label`, `Button`, ...), gibt es die statische Klasse `UIElements` (`add_to_class_list`, `set_style_property`, `query`, ...).

## Was unterstützt wird

**UXML:** Namensräume (`ui:Label`, `engine:Label`, `UnityEngine.UIElements.Label`), `name`, `class`, `style`, `tooltip`,
`focusable`, `picking-mode`, `enabled`, `<Style src>`, `<Template>` + `<Instance>` (Tiefe 16) + `<AttributeOverrides>`
(`text`, `class`, `style`, `tooltip`). Pfade der Form `project://database/Assets/...?fileID=...&guid=...` werden auf
`res://Assets/...` abgebildet (der Unity-Import öffnet Projekte an Ort und Stelle, die Pfade stimmen also).

Elemente: `VisualElement`, `Box`, `GroupBox`, `Label`, `Button`, `RepeatButton`, `TextField` (auch `multiline`, `password`,
`readonly`, `max-length`), `Toggle`, `Slider`, `SliderInt`, `ProgressBar`, `DropdownField`, `Foldout`, `ScrollView`, `Image`,
`TwoPaneSplitView`, `TabView`/`Tab`. Alles andere wird ein leeres `VisualElement` mit Warnung.

**USS:** Selektoren `Type`, `.class`, `#name`, `*`, zusammengesetzt (`Button.big`), Nachfahren (` `) und Kind (`>`), Listen mit `,`.
Pseudo-Klassen `:hover :active :inactive :focus :disabled :enabled :checked :selected :root`, dazu `:first-child` und
`:last-child` (Unity hat die nicht). Spezifität wie CSS, `!important`, `--variablen` mit `var(--x, fallback)`, `@import`.
Eigenschaften: Maße (`width`, `min-*`, `max-*`), `margin`/`padding`/`border-width` samt Seiten, Flex (`flex`, `flex-grow`,
`flex-shrink`, `flex-basis`, `flex-direction`, `flex-wrap`, `align-*`, `justify-content`), `position`, `left/top/right/bottom`,
`background-color`, `background-image`, `-unity-background-scale-mode`, `-unity-background-image-tint-color`,
`-unity-slice-*`, `border-color`, `border-radius`, `overflow`, `opacity`, `visibility`, `display`, `color`, `font-size`,
`-unity-font`, `-unity-font-style`, `-unity-text-align`, `white-space`, `letter-spacing`, `word-spacing`.
Einheiten `px` und `%`, Farben `#rgb #rrggbb #rrggbbaa rgb() rgba()` und Namen.

## Was hier besser ist als in Unity (aus Beschwerden im Unity-Forum)

| Beschwerde | Hier |
|---|---|
| Kein `gap` in Flexbox, man muss jedem Kind Ränder geben | `gap`, `row-gap`, `column-gap` |
| Kein `z-index` | `z-index` (Godots Z-Index) |
| Fehlermeldungen ohne Datei und Zeile | Jede Meldung nennt `datei:zeile:`, auch für ungültige Werte; `StyleSheet.get_errors()` |
| Ungültige Regel kippt das ganze Blatt | Nur die eine Regel oder Zeile fällt weg, der Rest lädt |
| Unity-Pfade brechen beim Verschieben | Pfade werden auf `res://` abgebildet; Godot-UIDs (`uid://`) funktionieren auch |
| Masking fehlt | `overflow: hidden` schneidet mit Godots Clip |
| Welt-UI kam spät | Folgt in einer späteren Stufe über `SubViewport` auf 3D-Flächen |

## Grenzen (bewusst noch nicht gebaut)

- Kein UI-Builder-Fenster (Stufe 2), kein Daten-Binding, keine Übergänge (`transition-*`), keine Transformationen
  (`translate`, `rotate`, `scale`), kein `margin: auto`, kein `:hover` auf Eltern wenn die Maus auf einem Kind liegt.
- Elemente: `ListView`, `TreeView`, `RadioButton`, `MinMaxSlider`, `Hash128Field` und Editor-Felder fehlen. Das Attribut `label`
  an `TextField`/`Slider` wird noch nicht gezeigt.
- Text bricht nur um, wenn das Label eine feste `width` hat. Ohne feste Breite braucht Godot eine zweite Messrunde.
- Das eingebaute Standard-Theme ist eine eigene, neutrale dunkle Vorlage, nicht Unitys Theme. Mit
  `PanelSettings.theme_style_sheet` ersetzbar.
- C#-Seite (`rootVisualElement.Q<Button>("x").clicked += ...`) gehört zur C#-Kompatibilitätsschicht
  (`UNITY_CSHARP_COMPAT.md`), nicht zu diesem Modul.
- Nur auf dem Cloud-Rechner ohne Grafik geprüft (Layout-Zahlen und Tests). Das Aussehen im Fenster ist noch nicht gesehen.

## Tests

Auf dem PC: `scons ... tests=yes`, dann `--test --test-case="*UIToolkit*"` (7 Fälle: Werte, USS-Parser, Deklarationen,
UXML-Aufbau, Kaskade/Pseudo-Klassen, Flex-Layout, UIDocument). Sicht-Test: das Beispielprojekt öffnen und starten.

## Plan

2. UI-Builder-Fenster (Hierarchie, Bibliothek, Stile, Inspector mit Stilfeldern, Vorschau mit Testdaten, Signale per Klick).
3. Unity-Import: UIDocument-Komponenten aus Szenen, `PanelSettings`-Assets, `.uxml`/`.uss` mitkopieren (mit dem Thread „Unity-Projekte im Fork öffnen“ abstimmen).
4. Nachlegen: Grid-Layout, Welt-UI, Daten-Binding, Übergänge, `ListView`.
