# Graph editor (VisualShader): comparison and state

Goal: the graph editor looks and handles like a modern node-based shader graph where it matters, and is otherwise built for developers.

## What the VisualShader editor already does (checked against the code)

| Feature | VisualShader (master) |
|---|---|
| Node search with type filter | "Add Node" dialog with search. A wire dragged into empty space opens it filtered to the port type. No space bar. (Part 2 replaces this with the search popup.) |
| Preview on the node | Yes, per port, collapsible. |
| Colours by type | Yes (port colours). |
| Groups | `VisualShaderNodeFrame` (frame with title and colour) and `VisualShaderGroup` (reusable sub-graphs). |
| Redirect node | `VisualShaderNodeReroute`. |
| Master output with vertex and fragment | An output node per function (Vertex, Fragment, Light), switch at the top. |
| View generated code | Yes ("Show generated shader code"). |
| Minimap, grid, zoom | Yes. |
| Blackboard (properties) | Only the "Filter Parameters" list under the preview, no creating, renaming, dragging. |
| Graph inspector | Missing. Node properties only on the node. |
| Movable main preview | Fixed in the right column. |
| Sticky notes | Missing (frames without a title are the substitute). |
| Error mark on a node | Missing (errors appear only below the code). Part 2 adds it. |

## Part 1: floating panels

Three floating panels over the graph: **Blackboard**, **Graph Inspector** and **Main Preview**. Each can be moved by its title bar, resized with the handle at the bottom right, folded by double-clicking the title and closed with the X. The position is stored per project in `vs_editor_cache.cfg` (section `panels`). The switches for Blackboard and Graph Inspector are in the toolbar; the preview kept its old switch.

- Blackboard: sections **Parameters** (all parameter nodes of all functions) and **Varyings**. `+` creates a parameter (menu with the types) or opens the varying dialog. Double-click or F2 renames, Del or the trash can deletes (with undo). An entry can be dragged into the graph and creates a `ParameterRef` there. A click selects the node in the Graph Inspector and jumps to it if it lies in the shown function.
- Graph Inspector: shows all properties of the selected node (hint, min, max, default value ...). A parameter's name is in the header at the top. Changes go through undo and redo and renew the node in the graph.

## Interface for other graph editors

The classes are in `modules/visual_shader/editor/graph_panels.{h,cpp}` and know nothing of VisualShader:

- `GraphFloatingPanel`: floating panel. `set_title`, `set_content(Control*)`, `set_default_layout`, `get_state` and `set_state` (Dictionary, for saving), signals `layout_changed` and `close_requested`. The parent is any `Control` above the graph (in the VisualShader editor `GraphEdit::get_top_layer()`).
- `GraphBlackboard`: a list in sections. The owner fills it with `clear`, `add_section`, `add_entry`, `finish_update` and listens to `entry_selected`, `entry_renamed`, `entry_remove_requested`, `add_requested`. Dragging delivers a dictionary with `type` = `GraphBlackboard::get_drag_type()`, `section`, `id`, `name`.
- `GraphInspector`: header, optional name field and an `EditorInspector`. `edit(Object*, title, icon, name label, name)`, `clear(hint)`, signals `name_changed` and `property_edited`.

Own icons: `editor/icons/GraphBlackboard.svg`, `GraphInspector.svg`.

## Part 2: search and error marks

- **Search popup** (`GraphSearchPopup`, `graph_search_popup.{h,cpp}`): the space bar in the graph (on release, so space plus mouse still pans) or a wire dragged into empty space opens a small search window at the mouse. Several search words; hits in the name count more than in category and description; arrow keys, Enter, Esc, double-click. Without text: categories, most recently chosen nodes on top. After a wire, the type filter shows only nodes with a matching port. The "Add Node..." dialog in the toolbar stays as it is. General class: entries with `add_entry(id, name, category, description, icon, input_mask, output_mask)`, `set_type_filter`, `popup_at`, signals `entry_chosen(id)` and `canceled`. The masks have one bit per port type (numbering belongs to the owner), `MASK_KNOWN` marks that the ports are known.
- **Error mark on a node**: after every change the generated shader is checked. If the error lies in the lines of a node (the generated code names each node in a comment), that node gets a red border and the error message is in the tooltip. The mark disappears as soon as the error is gone. This also works without an open code window.

## Part 3a: reroute point

Double-clicking a wire puts a reroute point (`VisualShaderNodeReroute`) there. The same still works through right-click on the wire > Insert New Reroute. The file does not change. Also a fix in the search popup: closing without a selection is now detected through the window notification (the signal `popup_hide` could not be connected for this class).

## Part 3b: sticky notes

Add Node / space bar > "Sticky Note" creates a yellow frame without shrinking and without the attach hint. The text is the title (double-click the title to change it). A normal `VisualShaderNodeFrame` is saved, so the file stays readable with any Godot. A tinted frame without autoshrink no longer shows the "Drag and drop nodes here" hint.

## Classes for other editors

The general parts are `GraphFloatingPanel`, `GraphBlackboard`, `GraphInspector` and `GraphSearchPopup` (files `graph_panels.*`, `graph_search_popup.*`), registered in ClassDB at editor level and described with class documentation in `modules/visual_shader/doc_classes/`. Editor plugins in GDScript can use them directly (`ClassDB.class_exists("GraphBlackboard")` checks whether they are there).

## Still open

A master stack with vertex and fragment blocks (a single view; the saved file stays Godot-compatible, blocks with a connection or value stay visible). Open and not planned: docking panels to the side edges (the panels float).
