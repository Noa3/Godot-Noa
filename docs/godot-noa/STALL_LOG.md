# Measuring editor stalls

"The editor is slow" is only useful when we know where. This tool shows what blocks the main thread.

Turn it on: **Editor Settings > Interface > Editor > Performance > Log Blocking Operations (ms)** (`interface/editor/performance/log_blocking_operations_ms`), for example 100. Value 0 (default) measures nothing and costs nothing.

While it is on, the Output panel (and the terminal) gets one line per blocking operation:

```
[Godot-Noa] Editor blocked for 840 ms: EditorFileSystem::reimport_files (12 files)
[Godot-Noa] Editor frame took 310 ms, cause unknown (measured scopes: 4 ms).
```

The second kind is a frame that took long without any measured scope explaining it. It points at work that is not covered yet (or at rendering). The editor does not report frames while its window is not focused, because it runs slowly on purpose then.

## Measured places
Reimport, applying the file system scan result, the file system changed notification and its handlers (FileSystem dock tree and file list, Scene tree), saving and loading scenes, reloading changed scenes, export of project files.

## Adding a place
```cpp
#include "editor/gui/editor_stall_log.h"
...
EDITOR_STALL_SCOPE("MyClass::slow_function");
EDITOR_STALL_SCOPE_DETAIL("MyClass::slow_function", path); // with an extra text
```
Only code that runs on the main thread is measured. Nested scopes are fine; the frame summary counts only the outermost one.
