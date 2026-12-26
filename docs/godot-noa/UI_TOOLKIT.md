# UI Toolkit (module `ui_toolkit`): UXML and USS in Godot-Noa

Stage 1 of "UI Builder like Unity". The module reads Unity's UI formats directly, without converting them:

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
`TwoPaneSplitView`, `TabView`/`Tab`. Anything else becomes an empty `VisualElement` with a warning.

**USS:** selectors `Type`, `.class`, `#name`, `*`, compound (`Button.big`), descendant (space) and child (`>`), lists with `,`.
Pseudo-classes `:hover :active :inactive :focus :disabled :enabled :checked :selected :root`, plus `:first-child` and
`:last-child` (Unity has neither). Specificity as in CSS, `!important`, `--variables` with `var(--x, fallback)`, `@import`.
Properties: sizes (`width`, `min-*`, `max-*`), `margin`/`padding`/`border-width` with sides, flex (`flex`, `flex-grow`,
`flex-shrink`, `flex-basis`, `flex-direction`, `flex-wrap`, `align-*`, `justify-content`), `position`, `left/top/right/bottom`,
`background-color`, `background-image`, `-unity-background-scale-mode`, `-unity-background-image-tint-color`,
`-unity-slice-*`, `border-color`, `border-radius`, `overflow`, `opacity`, `visibility`, `display`, `color`, `font-size`,
`-unity-font`, `-unity-font-style`, `-unity-text-align`, `white-space`, `letter-spacing`, `word-spacing`.
Units `px` and `%`, colors `#rgb #rrggbb #rrggbbaa rgb() rgba()` and names.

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

- No UI Builder window (stage 2), no data binding, no transitions (`transition-*`), no transforms (`translate`, `rotate`,
  `scale`), no `margin: auto`, no `:hover` on parents while the mouse is over a child.
- Elements: `ListView`, `TreeView`, `RadioButton`, `MinMaxSlider`, `Hash128Field` and editor fields are missing. The `label`
  attribute of `TextField`/`Slider` is not shown yet.
- Text only wraps when the label has a fixed `width`. Without a fixed width Godot needs a second measuring pass.
- The built-in default theme is our own neutral dark look, not Unity's theme. Replace it with `PanelSettings.theme_style_sheet`.
- The C# side (`rootVisualElement.Q<Button>("x").clicked += ...`) belongs to the C# compatibility layer
  (`UNITY_CSHARP_COMPAT.md`), not to this module.
- Only checked on the cloud machine without graphics (layout numbers and tests). The look in a real window has not been seen yet.

## Tests

On the PC: `scons ... tests=yes`, then `--test --test-case="*UIToolkit*"` (7 cases: values, USS parser, declarations,
UXML building, cascade/pseudo-classes, flex layout, UIDocument). Visual check: open the example project and run it.

## Plan

2. UI Builder window (hierarchy, library, styles, inspector with style fields, preview with test data, signals per click).
3. Unity import: UIDocument components from scenes, `PanelSettings` assets, copy `.uxml`/`.uss` along (agree with the thread "Unity-Projekte im Fork öffnen").
4. Later: grid layout, world-space UI, data binding, transitions, `ListView`.
