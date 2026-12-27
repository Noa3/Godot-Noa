# UI Toolkit (module `ui_toolkit`): UXML and USS in Godot-Noa

Stages 1 and 2 of "UI Builder like Unity". The module reads Unity's UI formats directly, without converting them:

- **UXML** (`.uxml`, structure) becomes a `VisualTreeAsset`.
- **USS** (`.uss`, styles) becomes a `StyleSheet`.
- **`UIDocument`** (node) shows a UXML file in the scene, like Unity's UIDocument component.
- **`PanelSettings`** (resource): scaling (constant or relative to a reference resolution) and theme.
- **`VisualElement`** (node): container with flexbox layout and style drawing.

All other elements are normal Godot controls (`Label`, `Button`, `LineEdit`, `CheckBox`, ...). Input, focus, fonts,
accessibility and export keep running through Godot. The module is optional (`can_disable_if_unused`): a game without
UXML/USS and without these classes does not get it in its export template.

## Example

```
docs/godot-noa/examples/ui_toolkit_demo/   (main.uxml, main.uss, main.gd, main.tscn)
```

```gdscript
extends UIDocument

func _ready() -> void:
    var root := get_root_visual_element()          # like rootVisualElement
    root.query("#more").pressed.connect(_on_more)  # like root.Q<Button>("more")
    root.query(".card:hover")                      # selectors as in USS
```

`get_root_visual_element()` is available in `_ready()`, like `OnEnable` in Unity. For elements that are not a
`VisualElement` (`Label`, `Button`, ...) the static class `UIElements` offers `add_to_class_list`, `set_style_property`,
`query` and so on.

## What is supported

**UXML:** namespaces (`ui:Label`, `engine:Label`, `UnityEngine.UIElements.Label`), `name`, `class`, `style`, `tooltip`,
`focusable`, `picking-mode`, `enabled`, `<Style src>`, `<Template>` + `<Instance>` (depth 16) + `<AttributeOverrides>`
(`text`, `class`, `style`, `tooltip`). Paths of the form `project://database/Assets/...?fileID=...&guid=...` map to
`res://Assets/...` (the Unity import opens projects in place, so the paths match).

Elements: `VisualElement`, `Box`, `GroupBox`, `Label`, `Button`, `RepeatButton`, `TextField` (also `multiline`, `password`,
`readonly`, `max-length`), `Toggle`, `Slider`, `SliderInt`, `ProgressBar`, `DropdownField`, `Foldout`, `ScrollView`, `Image`,
`TwoPaneSplitView`, `TabView`/`Tab`, `ListView`, `RadioButton`, `RadioButtonGroup` (`choices`, `value`), `IntegerField`,
`LongField`, `FloatField`, `DoubleField`, `EnumField` (entries from `choices`), `MinMaxSlider` and `TreeView` (see below).
Anything else becomes an empty `VisualElement`
with a warning that names the UXML file and line. Attributes that Unity has and we ignore (`tabindex`, `delegates-focus`,
`usage-hints`, `language-direction`) are reported the same way.

**USS:** selectors `Type`, `.class`, `#name`, `*`, compound (`Button.big`), descendant (space) and child (`>`), lists with `,`.
Pseudo-classes `:hover :active :inactive :focus :disabled :enabled :checked :selected :root`, plus `:first-child` and
`:last-child` (Unity has neither). Specificity as in CSS, `!important`, `--variables` with `var(--x, fallback)`, `@import`.
Properties: sizes (`width`, `min-*`, `max-*`), `margin`/`padding`/`border-width` with sides, flex (`flex`, `flex-grow`,
`flex-shrink`, `flex-basis`, `flex-direction`, `flex-wrap`, `align-*`, `justify-content`), `position`, `left/top/right/bottom`,
`background-color`, `background-image`, `-unity-background-scale-mode`, `-unity-background-image-tint-color`,
`background-size` (`auto`, `contain`, `cover`, one or two lengths), `background-position` / `-x` / `-y` (keywords, `px`, `%`),
`background-repeat` (`repeat`, `no-repeat`, `repeat-x`, `repeat-y`, two values),
`-unity-slice-*`, `border-color`, `border-radius`, `overflow`, `opacity`, `visibility`, `display`, `color`, `font-size`,
`-unity-font`, `-unity-font-style`, `-unity-text-align`, `white-space`, `letter-spacing`, `word-spacing`,
`translate`, `rotate`, `scale`, `transform-origin` (applied after layout, siblings stay put), `transition` and its four
long forms (see below), `text-shadow` (offset and color, no blur), `-unity-text-outline`, `-unity-text-outline-width`,
`-unity-text-outline-color`, `text-overflow: ellipsis`. A `--fill-color` variable colors the filled part of a `ProgressBar`
(extension of this fork; Unity styles an inner element that does not exist here).
Units `px` and `%`, colors `#rgb #rrggbb #rrggbbaa rgb() rgba()` and names.

## UI Builder window (editor only)

Open it with **Project > Tools > UI Builder...** or by double-clicking a `.uxml` file. It is a dock (bottom panel by default;
it can be made floating). It edits the same `.uxml` and `.uss` files the game reads, there is no second format.

- **StyleSheets** (top left): the `<Style src>` entries of the open file. Add an existing `.uss`, create a new one, remove one.
  Paths are written relative to the UXML file.
- **Hierarchy**: select, drag to reparent or reorder, move up/down, duplicate (`Ctrl+D`), delete (`Delete`).
- **Library**: containers and controls. Double-click adds below the selected container, dragging drops onto the hierarchy
  or onto the preview.
- **Viewport** tab: the file rendered with the real `UIDocument`, at 1920x1080, 1280x720, 800x600 or phone sizes, with fit or
  fixed zoom. Click selects the element under the cursor (blue frame on hover, gold frame on the selection). The preview is
  not operated while editing.
- **UXML** tab: the file as text. Edit and press *Apply*; a text that cannot be read is rejected with the message and the
  model stays as it was.
- **USS** tab: the style sheet as text. It is parsed again 0.4 s after the last key and the preview follows, errors are shown
  as `file:line: message` below the text. *Save USS* writes it.
- **Inspector**: attributes (`name`, `class`, `text`, ...) and the inline style as fields grouped in Layout, Size, Spacing,
  Position, Background, Border, Text, Appearance, Transform and Transition (dropdowns for enums, color pickers, text for
  lengths). Sections that contain a value stay open. "Add attribute" offers the attributes of the selected element type.
- **Preview classes** (Inspector, under Attributes): every class of the selected element is a check box. Unchecking
  `overlay--gone` or `hidden` shows the pause menu or the options panel in the viewport; the text field adds a class that
  is only there in the preview (`is-open`, say). This changes the preview only, never the file or the undo history, and
  *Reset preview classes* above the viewport puts everything back. The switches stay while you edit styles, add elements or
  undo; they are dropped when you open another file or the node numbering changes through the UXML tab.
- The USS tab completes property names, the values of enum properties and pseudo-classes (`Ctrl+Space`, or after `-` and `:`).
- Saving changes only what was edited: the rest of the file keeps its text byte for byte (indentation, one-line elements,
  `<Bindings>`, extra namespaces, comments). New elements are written with the prefix and indentation of the file.
- **Matching Rules**: which USS rules apply to the selected element, strongest first, with `file:line`. This answers
  "why does my button look like this?", which Unity's builder does not show without a separate debugger.
- Undo/redo (`Ctrl+Z`, `Ctrl+Y`), `Ctrl+S`, dirty mark `*`.

For scripts and tests the dock has methods: `open_asset`, `add_element`, `select_node`, `set_style_property`,
`set_attribute`, `set_preview_class`, `is_preview_class_active`, `reset_preview_classes`, `get_uxml_text`, `save`, `undo`,
`redo`, `get_preview_image`.

How it answers the complaints about Unity's UI Builder: the viewport uses the runtime classes, so what you see is what the
game draws (Unity's builder is not WYSIWYG); the rule list and the error lines with file and line replace guessing; style
sheets are plain text, so version control and merging work.

## ListView

`ListView` shows long lists cheaply: only the rows in view exist as controls and they are reused while scrolling (5000 items
need about a dozen rows). Rows have a fixed height, like Unity's default `FixedHeight` mode.

```xml
<ui:ListView name="items" fixed-item-height="24" selection-type="Multiple"
             show-alternating-row-backgrounds="ContentOnly"
             item-template="project://database/Assets/UI/item.uxml" />
```

```gdscript
var list: ListView = root.query("#items")
list.items_source = inventory                  # an Array, not copied; call refresh_items() after changing it
list.make_item = func(): return Label.new()    # once per row (optional, a .uxml item-template works too)
list.bind_item = func(element, index): element.text = inventory[index].name
list.selection_changed.connect(func(indices): print(indices))
list.item_chosen.connect(func(index): print("double click or Enter on ", index))
```

Rows use the Unity class names `unity-collection-view__item`, `--selected` and `--alternative-background`, so USS written for
Unity lists works. Mouse (click, Ctrl, Shift, wheel) and keyboard (arrows, Page Up/Down, Home/End, Enter) are handled.
In the UI Builder preview a list without items shows twelve sample rows (the file is not changed).
Not supported yet, reported as import warnings: `DynamicHeight`, `reorderable`, `show-add-remove-footer`, `show-foldout-header`.

## Data binding

Elements can show and edit data without glue code, like Unity 6's runtime binding. An element gets a data source (a Dictionary, an
object or an array) and bindings that tie one of its properties to a path in that source.

```xml
<ui:VisualElement data-source-path="player">
    <ui:Label>
        <Bindings><ui:DataBinding property="text" data-source-path="name" binding-mode="ToTarget"/></Bindings>
    </ui:Label>
    <ui:Slider low-value="0" high-value="10">
        <Bindings><ui:DataBinding property="value" data-source-path="volume"/></Bindings>
    </ui:Slider>
</ui:VisualElement>
```

```gdscript
document.data_source = {"player": {"name": "Ada", "volume": 4.0}}   # UIDocument.data_source
UIBinding.add_binding(bar, "value", "player.hp", UIBinding.TO_TARGET, func(hp): return hp * 2.0)  # code, with a converter
```

- The data source is the one on the element or on the closest ancestor. `data-source-path` values of the elements in between are
  joined, so the label above reads `player.name`. Paths use dots and `[index]`.
- Modes: `TwoWay` (default, like Unity), `ToTarget`, `ToSource`, `ToTargetOnce`.
- Properties: `text`, `value` (the matching property of sliders, progress bars, toggles, text fields, drop-downs), `enabledSelf`,
  `style.xxx` (write only, `style.backgroundColor` or `style.background-color`), and any property of the control in camelCase or
  snake_case (`itemsSource` of a `ListView` follows an array, also when items are added or removed in place).
- Changes are noticed once per frame by comparing values, so the data needs no signals or `INotifyBindablePropertyChanged`.
- In a `ListView` with an `item-template` every row's data source is its item, so a row template with bindings needs no `bind_item`.
- Not supported yet: converters written in UXML (use the callables of `add_binding`), `data-source-type`, the editor-only
  `binding-path` (SerializedObject binding; the attribute is kept but ignored).

## Unity import (UIDocument, PanelSettings)

When a Unity scene or prefab is imported (module `unity_import`), a `UIDocument` component becomes a `UIDocument` node below the
object's node, with `visual_tree_asset` set to the `.uxml` file and `panel_settings` set to a converted `PanelSettings`.
Nothing else needs converting: the `.uxml`, `.uss` and `.tss` files stay where they are and are read as they are, including
Unity's `project://database/Assets/...?fileID=...&guid=...` references.

| Unity | Here |
|---|---|
| `UIDocument.sourceAsset` | `visual_tree_asset` |
| `UIDocument.panelSettings` | `panel_settings` (a sub-resource of the scene, shared by documents that use the same asset) |
| `UIDocument.sortingOrder` | `sorting_order` (the node's Z index) |
| PanelSettings Scale Mode: Constant Pixel Size / Scale With Screen Size | the same, with scale, reference resolution, match mode and match |
| PanelSettings Constant Physical Size | Constant Pixel Size with the scale value, reported |
| PanelSettings Theme Style Sheet (`.tss`) | `theme_style_sheet`; `@import url("unity-theme://default")` is the built-in theme and needs no file |
| Render Mode World Space, Target Texture, UIDocument Parent UI | reported, not converted yet |

The component is recognised by its fields (`sourceAsset` + `m_PanelSettings`, and `m_ScaleMode` + `m_ReferenceResolution` for the
asset), because the built-in script has no file in the project. If the `ui_toolkit` module is not in the build, the component is reported and skipped.
The field names follow Unity's documented serialization and still have to be compared with real files on the PC.

## Better than Unity (from complaints in the Unity forum)

| Complaint | Here |
|---|---|
| No `gap` in flexbox, every child needs margins | `gap`, `row-gap`, `column-gap` |
| No `z-index` | `z-index` (Godot's Z index) |
| Error messages without file and line | Every message names `file:line:`, also for invalid values; `StyleSheet.get_errors()` |
| One invalid rule breaks the whole sheet | Only that rule or line is dropped, the rest loads |
| Unity paths break when files move | Paths map to `res://`; Godot UIDs (`uid://`) work too |
| No masking | `overflow: hidden` clips with Godot's clip |
| World-space UI came late | Planned for a later stage through `SubViewport` on 3D surfaces |

## Limits (deliberately not built yet)

- UI Builder window: no mock data for bindings, no per-click signal wiring, no editing of `<Template>` content in place
  (open the template file instead), no copy and paste between files, `<AttributeOverrides>` can only be edited as text.
- No `margin: auto`, no `:hover` on parents while the mouse is over a child, no text-shadow blur, no four-value
  `background-position` (`right 10px bottom 5px`; use two values, or percentages).
- Elements: `Scroller`, `Hash128Field` and editor fields are missing. `TreeView` rows are all one height and cannot be
  reordered by dragging. The C# wrappers for `MinMaxSlider`, `TreeView` and `TextField.label` are not written yet.
- Transitions animate `opacity`, colors, `translate`, `rotate`, `scale`, sizes, `left/top/right/bottom`, `margin`, `padding`,
  `border-width`, `border-radius`, `flex-grow`, `font-size`, `letter-spacing`, and only between values of the same unit.
  Any other property named in `transition-property` changes at once and warns once.
- Text only wraps when the label has a fixed `width`. Without a fixed width Godot needs a second measuring pass.
- The built-in default theme is our own neutral dark look, not Unity's theme. Replace it with `PanelSettings.theme_style_sheet`.
- The C# side (`rootVisualElement.Q<Button>("x").clicked += ...`) lives in the C# compatibility layer, see "C# (Unity API)".
- Checked on the cloud machine with software rendering (Mesa lavapipe under Xvfb): the window opens, opens files, selects by click,
  adds, duplicates, deletes, undoes, applies UXML and USS text, saves and reopens. Not yet seen on a real GPU and display; the
  feel of drag and drop is not checked.

## Field labels, MinMaxSlider and TreeView

`label="Name"` on `TextField`, `Slider`, `SliderInt`, `MinMaxSlider`, `DropdownField`, `EnumField` and the number fields puts a
caption in front of the field. Unity makes the field itself the row; here a plain row (`BaseField`, class `unity-base-field`)
holds the caption (`unity-base-field__label`) and the field (`unity-base-field__input`). The field keeps its `name`, `class`
and `style`, so `Q<TextField>("who")` and `#who` still find the input. Style the row with `.unity-base-field`, for example
`min-width` of the caption to align a column of fields.

`MinMaxSlider` (`low-limit`, `high-limit`, `min-value`, `max-value`, `label`): two thumbs for a range. `value` is a `Vector2`,
the signal `value_changed(Vector2)`. Drag a thumb, drag the bar between them, click the track to move the nearer thumb;
Left/Right move the active thumb, Tab switches. USS: `background-color` is the track, `--fill-color` the range, `--thumb-color`
the thumbs.

`TreeView` is a `ListView` with expandable rows: `set_root_items([{"id": 1, "data": "Gear", "children": [...]}])`, then
`make_item` / `bind_item` as for `ListView` (the index is the row, `get_data_for_index` and `get_id_for_index` read the item).
`expand_item`, `collapse_item`, `expand_all`, `set_selected_id`, signal `item_expanded_changed`. Click the triangle, or press
Right/Left. Only visible rows exist, so large trees stay cheap.

## Transitions, transforms and the look of a state change

```css
.menu-button { transition: background-color 120ms ease-out, scale 120ms ease-out; }
.menu-button:hover { background-color: #36405e; scale: 1.03; }
```

`transition` and `transition-property`, `-duration`, `-delay`, `-timing-function` work like in Unity: the rule of the style
*after* the change decides which properties animate. Easing names: `ease`, `linear`, `ease-in`, `ease-out`, `ease-in-out`,
`cubic-bezier(...)` and Unity's `ease-in-sine`, `ease-out-cubic`, `ease-in-out-circ`, `ease-in-back`, `ease-out-bounce`,
`ease-in-elastic` and the rest of that family. The computed style is always the target value; while a transition runs, the
element is drawn and laid out with the interpolated one. `:hover`, `:focus`, `:active` and `:checked` also work for elements
created in code (`new Button()`), not only for UXML-built ones.

A common pattern for menus: remove `display: none` first, add a "shown" class one tick later so the transition has an old value,
and put `display: none` back after the fade (see the game UI example).

## Keyboard and gamepad

Focus moves by position with the arrow keys, Tab and the d-pad (Godot's focus navigation); `focusable="true"` makes any element
focusable, and `:focus` styles it. When nothing is focused, the first navigation press focuses the first focusable element
of the document (`UIDocument.navigation_focus`, or call `UIDocument.focus_first()` when a menu opens). A document binds the
gamepad's south button to `ui_accept` and the east button to `ui_cancel` as Unity does, if the project has not bound a gamepad
button to them (the built-in actions have none). `ListView` follows the same actions.

## Screen scaling and safe area

`PanelSettings.scale_mode` has `Constant Pixel Size`, `Scale With Screen Size` and `Constant Physical Size` (screen DPI divided
by `reference_dpi`, `fallback_dpi` when the screen reports none). `use_safe_area` keeps the UI out of display cutouts and bars.
The Unity import maps `m_ScaleMode` 1 to Constant Physical Size.

## Game UI example

`docs/godot-noa/examples/ui_toolkit_game` is a HUD, a pause menu, an inventory and an options panel built from UXML, USS and C#
only, playable with mouse, keyboard and gamepad. `--selftest=<folder>` plays through it with simulated input, checks
the results and writes screenshots. It needs the C# layer below.

## C# (Unity API)

`unity_compat/UnityEngine.UIElements` wraps these nodes with Unity's runtime names, so imported scripts compile unchanged:

```csharp
using UnityEngine;
using UnityEngine.UIElements;

public class Menu : MonoBehaviour
{
    void OnEnable()
    {
        var root = GetComponent<UIDocument>().rootVisualElement;
        root.Q<Button>("play").clicked += () => Debug.Log("play");
        root.Q<TextField>("name").RegisterValueChangedCallback(e => Debug.Log(e.newValue));
        var list = root.Q<ListView>("items");
        list.makeItem = () => new Label();
        list.bindItem = (e, i) => ((Label)e).text = names[i];
        list.itemsSource = names;
        root.dataSource = player;   // plain C# object; DataBinding / SetBinding as in Unity 6
    }
}
```

It is a thin layer over the same nodes (no second UI system). Limits: `:hover`/`:focus` only on elements built from UXML,
no `layout`/`worldBound` yet. Test: `tools/godot-noa/tests/unity_uielements_cs`. Lives in its own PR (based on the Unity
script work) because it needs the Mono build.

## Tests

On the PC: `scons ... tests=yes`, then `--test --test-case="*UIToolkit*"` (41 cases with the Unity import tests: values, USS parser, declarations,
UXML building, cascade/pseudo-classes, flex layout, UIDocument, editing and writing back UXML, picking data and matching rules,
transitions, background size/position/repeat, labels, MinMaxSlider, TreeView, saving without touching unedited text). Visual check: open the example project and run it.

## Plan

2. Done: UI Builder window. Still open there: preview with test data, signals per click.
3. Done: Unity import of UIDocument and PanelSettings (see above), `ListView`, data binding, C# `rootVisualElement` code (own PR).
4. Done: transitions, transforms, text effects, radio buttons and number fields, gamepad navigation, safe area. Also done: `background-size/position/repeat`, field labels, `MinMaxSlider`, `TreeView`, the UI Builder knows all of it and
saves only what was edited. Later: grid layout, world-space UI, dynamic row height, drag-reorder in `ListView` and `TreeView`.
