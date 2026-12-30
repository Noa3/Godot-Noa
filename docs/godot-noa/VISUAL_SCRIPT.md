# Visual scripting in GodotN

**The `.gd` file stays the source. The graph is a second view of the same file.**
Right-clicking a `.gd` in the FileSystem dock shows the normal context menu with the choice of what to do: **Open** (code editor) and directly below it **Open as Visual Graph**. In the tab of the script editor, the same entry is in the right-click menu. Both views show the same script.

## State

| Stage | Content | State |
|---|---|---|
| 1 | Read a script as a graph (view only), automatic layout, code blocks, jump to line | done |
| 2 | Edit in the graph: change the code of a node, delete and add statements, connect values. Only the changed range is written, with checks and undo | done |
| 3 | Flow wires (change order), disconnect and move values, remember node positions (`foo.gd.layout`) | done |
| 3b | Debugging: highlight breakpoint and current line in the graph | done (see below) |
| 4 | State graph (state machine) and event nodes like Unity Visual Scripting | open |

## What the graph looks like

The graph is its own tab in the main area (next to 2D, 3D and Script, named **Visual Script**). It can be moved like any dock, for example to the bottom or into its own window.

- **Free flow row.** The statements of a function stand from left to right in one row. Branches (True, False, Loop Body) get their own lane below. Value nodes stand **below** the statement that uses them, to its left, so that no white flow wire runs behind a value.
- **Simple values folded.** Numbers, text, members, constants, chains like `_platform_body.rotation` and constructors like `Vector2(1, 2)` are not nodes of their own but a text field in the node that uses them. The field can be changed (Enter applies it, with the usual checks and undo). Local variables stay wires. With **Fold simple values** off you see everything as nodes again.
- **Colours.** Header by kind: event (function) gold, flow (If, For, Return) violet, variable blue, call green, value grey, code block brown. Wires and ports by type (bool red, int blue, float green, String gold, Vector/Color violet, Array/Dictionary orange).
- **View.** On opening, the zoom adapts (not smaller than legible). **Fit** shows the whole function. The member list on the left has icons and is wide enough for long names.
- Interface texts go through the translation system.

## Editing

At the top of the **Visual Script** tab:

- **Edit Code**: opens the text of the selected node (value, statement or whole block) and replaces exactly that range.
- **Add...**: a dialog with search. Inserts a statement after the selected node (without a selection: at the start of the function). Ready-made blocks (Print, Variable, If, For, Wait, Return), **Custom Code...** and your own functions (see below). Tabs in the text are indentation levels; they are converted to the script's indentation (tabs or spaces).
- **Delete** (also the Del key): removes the selected statements together with their lines. If it is the only statement of a block, `pass` stands there afterwards.
- **Connect a value**: drag the output of a node onto the input of another. In the code, the input's expression is replaced by the variable's name or the value's text (in parentheses for calculations so that precedence does not change). Whoever supplied the value before disappears with the text.
- **Undo / Redo**: go through the script editor (Ctrl+Z there too).

**Safety.** The graph never writes the file. Every change is planned as one text change and checked before it is applied (`GraphScriptEdit::check_change`):

1. The script may have no errors before and none after (parser). The type analysis must not get worse (for example a name that is unknown at that place).
2. Outside the range, everything stays character for character the same. Every other function and every other member must have exactly the same text afterwards, and the list of functions stays the same.
3. If a check fails, nothing happens. A message gives the reason.

The checked change goes into the **text of the open script editor** (not into the file). So its undo and redo apply, and unsaved text is never overwritten: the graph reads the editor text, also the unsaved one, and rebuilds itself when you type. If the script is not open yet, it is opened in the background. It is saved only with Ctrl+S. If the text differs from the graph's state, the graph is updated first and the change rejected, instead of writing on a stale state.

## Flow wires, disconnecting values, positions

- **Change order:** drag a white flow wire from the output of a statement (Next, Done, True, False, Loop Body or the start of the function) onto the input of another statement. The other statement (with everything in its block) is **moved** to this place: for Next/Done directly behind the statement including its block, for True/False/Loop Body/Start to the beginning of that block. The lines are re-indented. If a block is left empty, `pass` stands there. Comments above a statement stay where they are. It is a single text change (one undo step), with the same checks as all changes.
- **Disconnect a value:** grab the wire end at the input and release it on an empty area. The input gets a default value matching the type. The first one for which the type analysis reports no new error is chosen: the type of the input or of the removed value, then `null`, `0`, `0.0`, `""`, `false`, `Vector2.ZERO`, `Vector3.ZERO`, `Color.WHITE`, `[]`, `{}`. An `int` parameter thus gets `0`, a `Vector3` gets `Vector3.ZERO`, and `null` stays where the type allows it. Releasing the same wire end on another input **moves** the value there; the old input gets the default value.
- **Minimap:** shows the nodes with the view, not the whole scroll area (which extends a window size beyond the nodes; on wide screens the nodes were only a few pixels large). For this, `GraphEdit` has the C++ hook `get_minimap_bounds()` (not for scripts, default unchanged), which `GraphScriptGraphEdit` overrides. The nodes appear there in the colour of their title bar (`get_minimap_node_color()`), so you can tell the kinds apart.
- **Wire routing:** wires no longer run as a curve straight through nodes. If the normal curve hits a node, the wire takes an angular path with rounded corners: a short stretch out of the output, then into the free strip between the node rows (or above or below the node) and into the input. Freely running wires keep their curve. The shortest path that touches no node is chosen; if there is none, the curve stays. Implemented in `GraphScriptGraphEdit::get_connection_line` (computes only with rectangles, so it can be tested).
- **Dragging a wire into empty space (add menu with type):** if you drag a wire from a value output (for example of a variable or a parameter) onto an empty area, the add menu opens with the entries that can take this value: a function that has a parameter of this type (unknown types fit everywhere, `int` fits `float`, a subclass fits its base class), and the basic blocks (`print(...)`, `var ... = ...`, `if ...` only for `bool`, `return ...`). The value is already in the call (`Healing.heal(null, hp)`); the other parameters get placeholders. Insertion is directly after the statement that produces the value (for parameters at the start of the function). A flow wire (`Next`) into empty space opens the normal menu and inserts after that statement. Values that are only part of an expression (for example the result of `a + b`) must first be in a variable. The type analysis checks the result like any change (for example a loop variable outside the loop is rejected).
- **Engine methods and properties:** if the type of the value is known (`var l = Label.new()`, `var v := Vector3(...)`, `: Node`, literals), the same menu also offers the methods and properties of this type from the class database (`GraphScriptClassMembers`): at the very top **Common** (`queue_free`, `add_child`, `get_node`, `connect`, `show`, `append`, `normalized`, ...), then the class itself, then its base classes up to `Object`. A method becomes a statement (`l.queue_free()`); if it returns something, it goes into a new variable (`var node = l.get_node(NodePath())`). Properties are called "Set text" and become `l.text = ""`. Arguments without a default get placeholders by type; virtual (`_ready`), private and static methods are missing. Built-in types (`Vector3`, `String`, `Array`, ...) go through the Variant tables. The type is derived only from unambiguous initialisers; otherwise it stays empty and there are no class members.
- **Positions:** whoever moves a node stores the position in `<script>.gd.layout` (JSON with tabs and sorted keys, small and Git-friendly). Only nodes that are not where the automatic layout puts them are in the file. A node is found again through its place in the function (line distance from the function start, column, title), not through a number: lines above the function change nothing. If the function's code changes, affected nodes fall back to the automatic layout. **Auto Layout** forgets the positions of the selected function (and deletes the file if it becomes empty). The file is not a resource and does not go into an exported game. In the project window it travels like the `.uid` file: moving, renaming, duplicating and deleting the `.gd` take `<script>.gd.layout` along (core mechanism `EditorFileSystem::add_companion_extension`, the module registers `.layout`; further companion files can be registered the same way). The `.gd` remains the only source of what the script does.
- **Not possible** (with a message instead of a change): moving a statement into its own block, into a branch without a statement (for example a nonexistent `else`), statements that share a line with other code, and anything that would become invalid after the check.

## Why this direction

Three ways were compared.

| | A: bring back Godot 3 VisualScript | B: use an existing extension | C: graph as a view of the `.gd` (chosen) |
|---|---|---|---|
| Source | own `.vs` resource | the extension's own file | the `.gd` file |
| Runtime | own scripting language, slow, untyped | Orchestrator: own scripting language; Hengo: generates `.gd`, but only one way | the normal GDScript VM |
| Own nodes | old mechanism | depends on the extension | every own function is a node |
| Debugging | old debugger | depends on the extension | breakpoints of the `.gd`, line → node |
| Git | resources with positions in the text | depends on the extension | the `.gd`, layout separate |
| In the game | runtime needed | runtime or generated files | nothing (editor only) |
| Native translation | not possible | only with Hengo | like any GDScript |

- **A** was removed in Godot 4.0 because hardly anyone used it (0.5 % according to a survey), it brought no game building blocks and the code depended on the old script API. A revival brings a second scripting language that would have to be carried along with every Godot update.
- **B** exists already: [Orchestrator](https://github.com/Vahera/godot-orchestrator) (Apache-2.0, GDExtension, active, Godot 4.6 to 4.8), [Hengo](https://github.com/Henrique-Henrique/Hengo) (MIT, beta, generates `.gd`) and [FlowKit](https://github.com/LexianDEV/FlowKit) (MIT, event sheets). They are good as extensions. None fits the fork because they have a source of their own next to the script: whoever builds in the graph can no longer edit the text freely, and vice versa.
- **C** avoids this. There is only one source, so no drifting apart, no "Generated, do not edit" and no second language.

Users who like Orchestrator or Hengo can still install them as an extension. The fork depends on none.

## How code becomes nodes

The reader uses the **engine's GDScript parser** (`GDScriptParser`). So it understands exactly the language that runs, including Godot updates.

| Code | Node |
|---|---|
| `func name(a: int)` | entry node with outputs for the parameters |
| `print("x")` as a line | call node with execution in/out |
| `a + b`, `not x`, `x if c else y`, `as T`, `is T` | value node without an execution port |
| `obj.prop`, `a[i]`, `$Path`, `preload(...)`, numbers, texts | value node |
| `var x := ...`, `const`, `x = ...`, `x += ...`, `obj.prop = ...` | variable/property node |
| `if`, `for`, `while`, `return`, `break`, `continue`, `pass`, `assert`, `await` | flow node (`if` has True, False, Next) |
| `match`, lambdas, long arrays/dictionaries | **code block** with the original text |

**Nothing is lost.** What the reader does not (yet) decompose appears as a code block with the unchanged text. White port = flow, coloured = value. A local name like `x` is connected directly to the node that creates it.

## Rules for writing

Every node knows the range in the text (line and column from-to) it was read from.

1. **Only the changed range is replaced.** If a node is changed, only its text range is rewritten. The rest of the file stays byte for byte the same, including comments, blank lines and indentation.
2. **New nodes** are inserted as new lines at the right place, with the indentation of the surroundings. New variables and parameters get types (`var x: int = ...`) so the code stays typed and can be used by the native export.
3. **Deleting** removes only the node's range. A comment on the line before or after stays.
4. **Code blocks** are nodes themselves: their text is editable and written back 1:1.
5. **Changes from outside** (text in the code editor, a Git merge) are detected by re-reading the file. The graph rebuilds itself from the file. There is no intermediate state that could go stale.

## Where positions go

Positions do not belong in the code. They live in a small text file **next to the script** (`player.gd.layout`), one sorted line per node. The key is the place in the code (`_ready/2/1` = function, 3rd statement, 2nd part), not a random number. So there are hardly any conflicts in Git merges, the file may also be missing, and nodes without an entry get the **automatic layout** (flow runs left to right, values sit to the left of the node that needs them).

## Writing your own nodes

**Every public function of your own scripts is a node.** There is nothing to register. The **Add...** dialog lists them, with search (name, category and description):

| Source | Category | Call in code |
|---|---|---|
| functions of the open script | `This Script` | `function(...)` |
| all functions of autoload scripts (`.gd`) | `Autoloads/<Name>` | `<Name>.function(...)` |
| **static** functions of scripts with `class_name` | `Classes/<Class>` | `<Class>.function(...)` |

Functions that begin with `_` count as private and are missing. Autoloads that are scenes are not read yet. Non-static functions of a `class_name` script need an object and come later (nodes with a target port).

**How to write a building block:**

```gdscript
class_name Healing
extends RefCounted

## Heals the target.
## It must have a health property.
## @category Gameplay/Health
static func heal(target: Node, amount: int, tint: Color = Color.RED) -> void:
	target.health += amount
```

- The `##` comment directly above the function is the **description** in the dialog (line breaks stay).
- A line `@category Folder/Subfolder` in it sets the **category**. Without it, the default category from the table applies. The line does not appear in the description.
- The dialog shows the **signature** (names, types, return); the ports in the graph are the parameters. With types (`amount: int`) the block is also easy to read for the native export later.
- On insertion, the code gets a call with **placeholders** matching the type (`Healing.heal(null, 0)`). Parameters with a default value are omitted from the call. Afterwards you drag values onto the ports; the placeholders are replaced.
- Every insertion step is checked beforehand like any other change. If the type analysis does not know the name (for example an autoload that is not registered), it is rejected.

The engine's own functions (methods of `Node`, `Input`, ...) come from the class database. **Templates** (several nodes that belong together) can later live in the project as `.gd` snippets.

## Creating new functions and variables

In the toolbar, **New** opens two dialogs, **Function...** and **Variable...**. Like any other change, each is a single text change in the open script editor (undo with Ctrl+Z there), checked beforehand by `GraphScriptEdit::check_change`.

- **Function:** name, optional parameters (`delta: float`) and return type. The function goes at the end of the script, with two blank lines before it and the body `pass`. With a return type, the body has a typical default value (`return 0.0`) so the script stays valid. Afterwards the graph shows the new function, and it appears in the add menu under "This Script".
- **Variable:** name, optional type and start value, optional `@export`. It goes after the last variable at the top of the script, otherwise after constants/signals, otherwise after `extends`.
- **Signal:** name and optional parameters. It goes after the last signal, otherwise directly below `extends`.
- **Constant:** name, value (required) and optional type. It goes after the last constant, otherwise after signals and enums.
- **Parameter for the shown function:** name, optional type and default value, at the end of the parameter list of the function currently in the graph. With a default value, all calls still fit. **Without** a default value, the calls in the same script no longer fit: they are **not** changed but reported with line numbers (status and hint). Calls from other scripts cannot be found by the graph. The type check accepts exactly as many new errors as calls were found, and no more.
- The name must be free (functions and members). If the start value does not match the type, or the parameters are invalid, the dialog stays open and shows the message. The script is not changed in that case.
- `check_change` allows exactly **one** new function or **one** new member (`ADDITION_FUNCTION`, `ADDITION_MEMBER`, with the name); everything else must stay as before.

## Statements at the start of a branch, and `else`/`elif` from the graph

If you drag a flow wire from an output into empty space, the add menu opens, and the new statement goes where the output leads:

- **Next / Done:** directly after the statement (for loops and `if` after the whole block).
- **Start of the function:** before the first statement.
- **True / False / Loop Body:** before the first statement of this branch. If the branch consists only of `pass`, the new statement replaces the `pass`.
- **False of an `if` or `elif` without `else`:** creates the `else:` after the `if` and puts the chosen statement into it. The menu there also offers **Else If**, which creates an `elif true:` branch instead (change the condition with "Edit Code").
- If False leads into an `elif`, it is rejected: the statement then belongs in one of the branches there. Create the `else` at the end of a chain at the False output of the last `elif`.

As always, this is a single, previously checked text change (`GraphScriptEdit::plan_insert_at_output`).

## Dragging a wire from an input into empty space: what supplies the value

If you drag a wire from a value input (which has no wire yet) into empty space, the menu asks what should supply the value. The expression in the code at this place (for example the literal `"hello"`) is replaced by the choice:

- **This Function:** parameters and variables that already exist at this place (also the loop variable if the statement is inside the loop).
- Variables and functions of the script, of the autoloads and of `class_name` scripts, as well as methods and properties of the inherited engine class. Only entries whose type fits the input appear; functions without a return value (`-> void`) never.
- **Custom Value...** asks for any expression. It is put in parentheses if needed so that it keeps its meaning in a larger expression.

What type the input takes is in the code: for `var x: int = ...` the written type, for `var s := "t"` the type of the value (the reader reads literals and constructors directly; for expressions such as `a * 2.0` the view asks the type analysis). Another type would change the variable and does not appear in the menu. Variables of the script without a written type (`var title := "abc"`) get the type of their value in the menu if it is clear. If you remove the value of such a variable, the graph puts a suitable default value (`0.0` instead of `0`).

It is a single, previously checked text change (`GraphScriptEdit::plan_set_input`; Ctrl+Z in the script editor undoes it). An input that has no value in the code yet (`print()`) cannot be filled this way: write something into the code there first. A mere click on the input without dragging changes nothing.

## Search popup as the add menu

The add menu (button "Add..." and all wires into empty space) is the general search popup of the graph editors (`GraphSearchPopup`, module `visual_shader`, the same as in the shader graph): type a few letters, choose with arrow up/down, Enter. The search ranks hits in the name higher than in category and description; the last choices stand on top under "Recent". The popup opens where the wire was released (for the button, below it) and shows at the top what the choice is for ("Add after this Statement", "Use as Input"). Without search text, "This Function", "Common", "Basics" and "This Script" are open, the rest collapsed. At the bottom are the signature, the description and the text that will be inserted. If the module `visual_shader` is not built in, the view uses the earlier dialog.

## Inherited methods and methods of `class_name` scripts in the add menu

- **Add...** now also shows what the script inherits: the functions and variables of the scripts it extends with `extends` (folder "Inherited/Class"), and the methods and properties of the engine class at the end of the chain, without a prefix (`queue_free()`, `add_child(...)`, `position = Vector3.ZERO`). Common calls stand on top under "Common".
- If you drag a wire from a variable whose type is a script with `class_name`, the menu offers its functions and variables (folder "Classes/Name"), in addition to everything it inherits, up to the engine class. Functions and variables beginning with `_` are left out.
- The script's file (GDScript) is read; C# scripts, inner classes and `extends "res://..."` over several levels are not followed.

## Highlighting the running node while playing

When the game stops (breakpoint, step, error), the node of the current line lights up in the graph: lighter background, yellow border and a "▶" before the title. The view switches to the right function and scrolls to the node; the status line names the line. When the game continues, the marker disappears. The source is the same as in the script editor (the debugger's `set_execution`/`clear_execution` signals); there is no debug channel of its own, and none of it ends up in the exported game.

Breakpoints are set by the "Breakpoint" button in the toolbar: it toggles the breakpoint of the selected node's line, visible in the script editor at the same place. Statements on a line with a breakpoint carry a "●" before the title.

Limits: the node is chosen by the line (innermost statement node that contains the line). If the game runs in a script whose graph is not open, nothing happens.

## Relation to Unity Visual Scripting

From the public documentation we take the workflow, not the code: a script graph with flow and value ports, nodes by category, custom building blocks as normal functions. Unity stores the graph as an asset of its own. Here it is the script itself, so there is also no "graph or text" dispute.

## What does not end up in the game

The module `modules/graph_script` is **editor only** (`env.editor_build`). Export templates and finished games contain none of it, and there are no runtime parts. What runs is normal GDScript.

## Limits

- Not yet tried on a PC. The parser part and the editing have tests (`tests/test_graph_script.h`, `tests/test_graph_script_edit.h`).
- Port types come only from what is in the code (`: int`, `as T`), not from the compiler's type analysis.
- Port names of calls are `arg0`, `arg1`, ... The real parameter names come with the class database.
- The view follows the text in the script editor (shortly after typing). Only a script without errors is read for editing.
- `match`, lambdas and inner functions of lambdas appear as a code block.
