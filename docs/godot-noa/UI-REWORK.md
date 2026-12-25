# Godot-Noa: Unity-style editor rework (plan)

Reference: Unity 6.5 default layout (screenshots 01-06 in the project files). We copy arrangement and workflow only, never Unity icons, logos or other assets. New UI code goes into its own files where possible so upstream merges stay easy.

## Layout of the reference
Menus: File, Edit, Assets, GameObject, Component, Services, Help, Window. Centre top: Play, Pause, Step. Left: Hierarchy. Middle: Scene and Game as tabs. Right: Inspector. Bottom: Project and Console as tabs, status bar line below.

## Areas and order (one small PR each)
1. Default layout and names: Hierarchy, Project, Console, run bar centred, Step (PR 3, in progress).
2. Main menu: rename and regroup to File, Edit, Assets, GameObject, Component, Window, Help (Godot's Scene/Project/Debug/Editor entries move into these).
3. Scene/Game tabs: one "Scene" tab with a 2D/3D switch, plus "Game"; Script and Asset Store as secondary tabs.
4. Scene toolbar: Unity tool strip (hand, move, rotate, scale, rect) on the left edge of the viewport, gizmo/shading dropdowns in the top bar.
5. Hierarchy: "+" create menu, search bar, scene root row with expand arrows.
6. Inspector: header with active checkbox, name, Static; component blocks with foldout, enable checkbox, "Add Component" button at the end.
7. Project window: left tree (Favorites, Assets, Packages), right icon grid with zoom slider, search bar with type filters.
8. Console: Clear, Collapse, Error Pause, counters top right; behaviour owned by the "Fehlende Unity-Features" thread.
9. Status bar: last log line at the bottom.
10. Settings windows: Project Settings and Preferences as Unity-like windows with category list; Build Profiles window.
11. Project manager: Unity Hub style project list.
12. Colours and logo: from the gold-theme PR.

## Unity shortcut preset: commands without a Godot counterpart
Source: Unity 6.5 default profile. Mapped in `editor/settings/unity_shortcut_preset.cpp`. Not available in Godot (no equivalent function yet): Create Empty Parent (Ctrl+Shift+G), Cycle Tool Modes (G), Toggle Pivot Position (Z), Vertex Snapping (V, Shift+V), Hide/Isolate (H, Shift+H), Picking toggle (L), Prefab mode (P), Lock View to Selected (Shift+F), Toggle 2D mode (2), Scene View render-mode keys (Alt+1 to Alt+6), Scene View mouse bindings (Alt+left orbit, Alt+right zoom; Godot uses its own navigation presets), Shortcut conflict dialog and shortcut profiles (planned).

## Scene and Game at the same time
Godot's Game dock already allows the horizontal layout, so it can live in a bottom slot below the main area. The "Unity: 2 by 3" layout preset does exactly that: Scene (2D/3D) stays in the main area, Game sits below it. Making the main screens (2D, 3D, Script) freely dockable or splitting the main area is a large change (EditorMainScreen is its own tab container with plugin hooks) and would burden upstream merges, so it is not planned. Floating windows cover the rest.
