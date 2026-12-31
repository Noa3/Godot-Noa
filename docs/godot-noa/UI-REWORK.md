# GodotN: Unity-like editor UI mode (plan)

The editor has a Unity-like UI mode next to the original Godot UI. The reference is the Unity 6.5 default layout. We follow arrangement and workflow only, never Unity icons, logos or other assets, and the components behind the UI are our own work. New UI code goes into its own files where possible so upstream merges stay easy.

## Layout of the reference
Menus: File, Edit, Assets, GameObject, Component, Services, Help, Window. Centre top: Play, Pause, Step. Left: Hierarchy. Middle: Scene and Game as tabs. Right: Inspector. Bottom: Project and Console as tabs, status bar line below.

## Areas and order (one small PR each)
1. Default layout and names: Hierarchy, Project, Console, run bar centred, Step.
2. Main menu: rename and regroup to File, Edit, Assets, GameObject, Component, Window, Help (Godot's Scene/Project/Debug/Editor entries move into these).
3. Scene/Game tabs: one "Scene" tab with a 2D/3D switch, plus "Game"; Script and Asset Store as secondary tabs.
4. Scene toolbar: Unity tool strip (hand, move, rotate, scale, rect) on the left edge of the viewport, gizmo/shading dropdowns in the top bar.
5. Hierarchy: "+" create menu, search bar, scene root row with expand arrows.
6. Inspector: header with active checkbox, name, Static; component blocks with foldout, enable checkbox, "Add Component" button at the end.
7. Project window: left tree (Favorites, Assets, Packages), right icon grid with zoom slider, search bar with type filters.
8. Console: Clear, Collapse, Error Pause, counters top right; behaviour is covered in [UNITY_GAPS.md](UNITY_GAPS.md).
9. Status bar: last log line at the bottom.
10. Settings windows: Project Settings and Preferences as windows with a category list; Build Profiles window.
11. Project manager: project list in the style of a hub.
12. Colours and logo: from the gold-theme PR.

## Unity shortcut preset: commands without a Godot counterpart
Source: Unity 6.5 default profile. Mapped in `editor/settings/unity_shortcut_preset.cpp`. Not available in Godot (no equivalent function yet): Create Empty Parent (Ctrl+Shift+G), Cycle Tool Modes (G), Toggle Pivot Position (Z), Vertex Snapping (V, Shift+V), Picking toggle (L), Prefab mode (P), Lock View to Selected (Shift+F), Toggle 2D mode (2), Scene View render-mode keys (Alt+1 to Alt+6), Scene View mouse bindings (Alt+left orbit, Alt+right zoom; Godot uses its own navigation presets), Shortcut conflict dialog and shortcut profiles (planned).


## Scene Visibility (H, Shift+H)
`editor/scene/editor_hidden_nodes.{h,cpp}`. H hides or shows the selected nodes in the 2D/3D viewports only. The `visible` property is never changed and nothing is saved in the scene file; the state lives in the editor session. Children of a hidden node are hidden too. Hidden nodes get a gold closed-eye button in the Hierarchy (click to show again). Shift+H isolates the selection (only its geometry/2D items stay visible, lights and cameras keep working); Shift+H again, or GameObject > Show All Hidden Nodes, leaves isolation. Technically the render layer mask of the node is set to 0 on the server, the node's own properties stay untouched. Godot's old H (toggles `visible`, undoable) moves to Ctrl+Alt+H in the Unity preset.

## Scene and Game at the same time
Godot's Game dock already allows the horizontal layout, so it can live in a bottom slot below the main area. The "Unity: 2 by 3" layout preset does exactly that: Scene (2D/3D) stays in the main area, Game sits below it. Making the main screens (2D, 3D, Script) freely dockable or splitting the main area is a large change (EditorMainScreen is its own tab container with plugin hooks) and would burden upstream merges, so it is not planned. Floating windows cover the rest.
