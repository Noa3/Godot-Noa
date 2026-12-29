import os
import os.path
import shutil


def is_desktop(platform):
    return platform in ["windows", "macos", "linuxbsd"]


def is_unix_like(platform):
    return platform in ["macos", "linuxbsd", "android", "ios"]


def module_supports_tools_on(platform):
    return is_desktop(platform)


def configure(env, env_mono):
    if env.editor_build:
        if not module_supports_tools_on(env["platform"]):
            raise RuntimeError("This module does not currently support building for this platform for editor builds.")
        env_mono.Append(CPPDEFINES=["GD_MONO_HOT_RELOAD"])

    if env["platform"] == "web":
        rid = get_rid(env["platform"], env["arch"])

        this_script_dir = os.path.dirname(os.path.realpath(__file__))
        module_dir = os.path.abspath(os.path.join(this_script_dir, os.pardir))
        get_runtime_pack_project_path = os.path.join(module_dir, "runtime", "GetRuntimePack")

        mono_runtime_copy_path = os.path.join(get_runtime_pack_project_path, "bin", "mono_runtime")
        try:
            shutil.rmtree(mono_runtime_copy_path)
        except FileNotFoundError:
            # It's fine if this directory doesn't exist.
            pass

        # The generated interop tables must match the GodotSharp assembly that exported games use, so the project
        # needs the real one. It's built by `build_assemblies.py` (in `<godot_output_dir>/GodotSharp/Api/Release`).
        godot_sharp_dll = os.path.abspath(
            os.path.join(module_dir, os.pardir, os.pardir, "bin", "GodotSharp", "Api", "Release", "GodotSharp.dll")
        )
        if not os.path.isfile(godot_sharp_dll):
            raise RuntimeError(
                "Web export templates with C# need '" + godot_sharp_dll + "'. Build the C# API first: run "
                "`godot --headless --generate-mono-glue modules/mono/glue` with a mono editor build, then "
                "`python modules/mono/build_scripts/build_assemblies.py --godot-output-dir bin --godot-platform=linuxbsd`."
            )

        import subprocess
        exit_code = subprocess.call(
            [
                "dotnet", "publish",
                get_runtime_pack_project_path,
                "-r", "browser-wasm",
                "--self-contained",
                "-c", "Release",
                "-p:GodotSharpDll=" + godot_sharp_dll,
            ]
        )
        if exit_code != 0:
            raise RuntimeError("Couldn't retrieve Mono runtime pack for '" + rid + "'.")

        with open(os.path.join(get_runtime_pack_project_path, "bin", rid, "runtime-pack-dir.txt")) as f:
            mono_runtime_path = os.path.join(f.readline().strip(), "runtimes", rid, "native")
            shutil.copytree(mono_runtime_path, mono_runtime_copy_path)
            mono_runtime_path = mono_runtime_copy_path

        # The default Mono runtime uses WASM exceptions.
        env.Append(CCFLAGS=["-fwasm-exceptions"])
        env.Append(LINKFLAGS=["-fwasm-exceptions"])

        env_mono.Prepend(CPPPATH=os.path.join(mono_runtime_path, "include", "mono-2.0"))

        env_mono.Append(LIBPATH=[mono_runtime_path])

        # Mono libraries.
        add_mono_library(env, "libmonosgen-2.0.a", mono_runtime_path)
        add_mono_library(env, "libmono-ee-interp.a", mono_runtime_path)
        add_mono_library(env, "libSystem.Native.a", mono_runtime_path)
        add_mono_library(env, "libSystem.Globalization.Native.a", mono_runtime_path)
        add_mono_library(env, "libSystem.IO.Compression.Native.a", mono_runtime_path)
        add_mono_library(env, "libmono-wasm-simd.a", mono_runtime_path)
        add_mono_library(env, "libmono-icall-table.a", mono_runtime_path)
        # The pinvoke table references the globalization functions even in invariant mode (they are never called).
        add_mono_library(env, "libicuuc.a", mono_runtime_path)
        add_mono_library(env, "libicudata.a", mono_runtime_path)
        add_mono_library(env, "libicui18n.a", mono_runtime_path)
        add_mono_library(env, "libz.a", mono_runtime_path)

        # Mono components. Exported games don't need debugging, tracing or hot reload, use the stubs. The IL generator is
        # needed for marshalling delegates (callables, signals).
        add_mono_component(env, "debugger", mono_runtime_path, is_stub=True)
        add_mono_component(env, "diagnostics_tracing", mono_runtime_path, is_stub=True)
        add_mono_component(env, "hot_reload", mono_runtime_path, is_stub=True)
        add_mono_component(env, "marshal-ilgen", mono_runtime_path)

        # WASM additional sources.
        env_thirdparty = env_mono.Clone()
        env_thirdparty.disable_warnings()
        # No ICU data and no time zone database are loaded: the invariant mode is used (see `Browser.targets`).
        env_thirdparty.Append(CPPDEFINES=["GEN_PINVOKE", "INVARIANT_GLOBALIZATION", "INVARIANT_TIMEZONE"])
        if env["dlink_enabled"]:
            env_thirdparty.Append(CPPDEFINES=["WASM_SUPPORTS_DLOPEN"])
        env_thirdparty.Prepend(CPPPATH=os.path.join(mono_runtime_path, "include", "wasm"))
        get_runtime_pack_project_includes = os.path.join(get_runtime_pack_project_path, "obj", "Release", "net10.0", rid, "wasm", "for-publish")
        env_thirdparty.Prepend(CPPPATH=os.path.join(get_runtime_pack_project_includes))
        env_thirdparty.add_source_files(
            env.modules_sources,
            [
                os.path.join(mono_runtime_path, "src", "runtime.c"),
                os.path.join(mono_runtime_path, "src", "driver.c"),
                os.path.join(mono_runtime_path, "src", "corebindings.c"),
                os.path.join(mono_runtime_path, "src", "pinvoke.c"),
            ],
        )

        # Exception handling support for the runtime, replaces `libmono-wasm-eh-wasm.a` (see the file for the reason).
        env_eh = env_mono.Clone()
        env_eh["CXXFLAGS"] = [flag for flag in env_eh["CXXFLAGS"] if flag != "-fno-exceptions"]
        env_eh.Append(CXXFLAGS=["-fwasm-exceptions"])
        env_eh.add_source_files(env.modules_sources, os.path.join(module_dir, "runtime", "wasm", "llvm_runtime.cpp"))

        # The JavaScript functions that the runtime imports. The runtime pack has its own (`dotnet.es6.lib.js`) but
        # those need the JavaScript runtime of .NET (`dotnet.js`), see the file for details.
        env.AddJSLibraries([os.path.join(module_dir, "runtime", "wasm", "library_godot_mono.js")])
        env.Append(EXPORTED_FUNCTIONS=["_mono_wasm_execute_timer", "_mono_background_exec"])


"""
Get the .NET runtime identifier for the given Godot platform and architecture names.
"""
def get_rid(platform: str, arch: str):
    # Web runtime identifier is always browser-wasm.
    if platform == "web":
        return "browser-wasm"

    # Platform renames.
    if platform == "macos":
        platform = "osx"
    elif platform == "linuxbsd":
        platform = "linux"

    # Arch renames.
    if arch == "x86_32":
        arch = "x86"
    elif arch == "x86_64":
        arch = "x64"
    elif arch == "arm32":
        arch = "arm"

    return platform + "-" + arch


"""
Link mono components statically (use the stubs to load them dynamically at runtime).
See: https://github.com/dotnet/runtime/blob/main/docs/design/mono/components.md
"""
def add_mono_component(env, name: str, mono_runtime_path: str, is_stub: bool = False):
    stub_suffix = "-stub" if is_stub else ""
    component_filename = "libmono-component-" + name + stub_suffix + "-static.a"
    add_mono_library(env, component_filename, mono_runtime_path)


"""
Link mono library archive (.a) statically.
"""
def add_mono_library(env, filename: str, mono_runtime_path: str):
    assert(filename.endswith(".a"))
    env.Append(
        LINKFLAGS=[
            "-Wl,-whole-archive",
            os.path.join(mono_runtime_path, filename),
            "-Wl,-no-whole-archive",
        ]
    )
