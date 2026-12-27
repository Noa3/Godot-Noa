# UnityEngine.UIElements (C# layer over modules/ui_toolkit)

Unity's runtime UI Toolkit API for imported Unity scripts. The classes are thin wrappers over the native `ui_toolkit`
Godot nodes, so there is one UI system, not two: `VisualElement` wraps a `Godot.Control`, `UIDocument` is a component
that finds the native `UIDocument` node below its game object, and USS/UXML stay the file formats.

Names Unity code uses and that work here: `UIDocument.rootVisualElement`, `Q<T>(name, className)`, `Query<T>()`,
`Add/Insert/Remove/Clear`, `AddToClassList` & co, `style.xxx` (typed setters writing inline USS), `resolvedStyle`,
`Button.clicked`, `RegisterCallback<ClickEvent / MouseDownEvent / PointerDownEvent / ...>`,
`RegisterValueChangedCallback`, `schedule.Execute(...).Every(...)`, `Label/Button/TextField/Toggle/Slider/SliderInt/
ProgressBar/DropdownField/ScrollView/ListView`, `VisualTreeAsset.Instantiate()/CloneTree`, `StyleSheet`, `PanelSettings`,
and runtime data binding (`dataSource`, `dataSourcePath`, `SetBinding(prop, new DataBinding{...})`, two-way for plain
C# fields and properties through `UnityDataSourceProxy`).

Serialized `VisualTreeAsset` / `StyleSheet` / `PanelSettings` fields of imported scenes are resolved through
`UnityScripts.AssetResolvers`.

## Limits

- Pseudo classes `:hover`/`:focus` are only maintained for elements built from UXML, not for ones created with `new`.
- `layout`/`worldBound` (Rect) are missing until the compat layer has a `Rect`.
- Needs the native helpers `UIElements.set_element_type / get_element_type / get_class_list` of `modules/ui_toolkit`.

Test: `tools/godot-noa/tests/unity_uielements_cs`.
