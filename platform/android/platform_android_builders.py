"""Functions used to generate source files during build time"""

import subprocess
import sys


def generate_android_binaries(target, source, env):
    gradle_process = []

    if sys.platform.startswith("win"):
        gradle_process = [
            "cmd",
            "/c",
            "gradlew.bat",
        ]
    else:
        gradle_process = ["./gradlew"]

    if env["target"] == "editor":
        gradle_process += ["generateGodotEditor", "generateGodotHorizonOSEditor", "generateGodotPicoOSEditor"]
    else:
        if env["module_mono_enabled"]:
            gradle_process += ["generateGodotMonoTemplates"]
        else:
            gradle_process += ["generateGodotTemplates"]
    gradle_process += ["--quiet"]

    if env["debug_symbols"] and not env["separate_debug_symbols"]:
        gradle_process += ["-PdoNotStrip=true"]

    if env["android_minify"] and env["target"] != "editor":
        # Godot-Noa: R8 code shrinking for the template APK. Only code, not resources: the exporter looks up the
        # launcher icons and strings in the APK by their original names, so resources must stay as they are.
        gradle_process += ["-Penable_minification=true"]

    subprocess.run(
        gradle_process,
        cwd="platform/android/java",
    )
