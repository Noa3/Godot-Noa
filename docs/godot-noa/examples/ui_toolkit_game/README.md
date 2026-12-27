# ui_toolkit_game

A game UI built only from UXML, USS and C# with Unity's names: a HUD bound to a C# object, a pause menu, an inventory with a
`ListView`, an options panel with `Slider`, `Toggle` and `DropdownField`. It plays with mouse, keyboard and gamepad.

- `UI/*.uxml`, `UI/game.uss`: layout and look (variables, transitions, transforms, text shadow, `:hover`, `:focus`, `:active`).
- `Scripts/GameUI.cs`: logic with `Q<T>()`, `clicked`, `RegisterValueChangedCallback`, `schedule`, `ListView.makeItem/bindItem`,
  `dataSource`. It would work unchanged as part of an imported Unity project.
- `Main.cs`: Godot host that creates the three `UIDocument`s and, with `--selftest=<folder>`, plays through the menus with
  simulated gamepad, keyboard and mouse input, checks the result and writes screenshots.

Needs the C# compatibility layer (`unity_compat/UnityEngine.UIElements`), so it only builds once that is merged:
`dotnet build`, then `godot --path . -- --selftest=/tmp/shots` (on a machine without a display: Xvfb and a software Vulkan
driver). Controls: Escape or Start pauses, arrows or d-pad move the focus, Enter or A presses, Escape or B goes back,
number keys 1 to 5 select a hotbar slot.
