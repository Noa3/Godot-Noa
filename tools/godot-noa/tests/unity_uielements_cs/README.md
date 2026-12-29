# unity_uielements_cs

Drives `unity_compat/UnityEngine.UIElements` from a real C# script against a Mono build of the editor, headless-capable
(it only needs a window because UIDocument draws; run it with Xvfb and a software Vulkan driver in the cloud).

What it checks, with the names Unity code uses: `UIDocument.rootVisualElement`, `Q<T>(name)`, `Q(className:)`,
`Query<T>()`, `Button.clicked`, `RegisterValueChangedCallback`, `ListView` (`itemsSource`, `makeItem`, `bindItem`,
`selectionChanged`), elements built in code (`new VisualElement`, `style.height`, `style.backgroundColor`) and data
binding against a plain C# class (`dataSource`, `DataBinding`, `PropertyPath`, two-way).

1. Build the editor with `module_mono_enabled=yes module_ui_toolkit_enabled=yes module_unity_api_enabled=yes`, run
   `--generate-mono-glue modules/mono/glue` and `modules/mono/build_scripts/build_assemblies.py`.
2. Put a `nuget.config` here that clears the sources and lists only the folder with the `GodotSharp*.nupkg` files
   (otherwise nuget.org's public GodotSharp is picked).
3. `run.sh /path/to/godot.mono` builds and runs it headless; it prints `ALL OK` when every check passed (or `dotnet build`, then run by hand with Xvfb and a software Vulkan driver).

Expected: every line starts with `PASS`, last line `DONE`.
