import os
import sys
from typing import TYPE_CHECKING

from platform_methods import detect_arch, validate_arch

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment

# STUB. The external platform template. It builds a headless program on a POSIX PC (Linux or BSD), so that the build
# wiring (this file, SCsub, the export and api folders) can be checked without any console toolchain.
# A real port replaces: can_build() (is the toolchain there), get_opts(), get_flags() and configure() (compiler, linker,
# libraries, defines of its platform). Keep the function names; the build system calls them.


def get_name():
    return "ExternalStub"


def can_build():
    # PORT: check that the platform's toolchain and SDK are installed (by environment variable or path), and say nothing
    # about them anywhere in a public repository.
    return os.name == "posix" and sys.platform != "darwin"


def get_opts():
    # PORT: options of the platform, as SCons variables. The stub has none.
    return []


def get_doc_classes():
    return [
        "EditorExportPlatformExternalStub",
    ]


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        # The stub draws nothing: no graphics API. PORT: set what the platform has.
        "arch": detect_arch(),
        "vulkan": False,
        "opengl3": False,
        "d3d12": False,
        "metal": False,
        "accesskit": False,
        "supported": [],
    }


def configure(env: "SConsEnvironment"):
    validate_arch(env["arch"], get_name(), ["x86_64", "arm64", "x86_32", "arm32", "rv64", "ppc64", "loongarch64"])

    # PORT: toolchain. The stub uses the compiler SCons finds on the PC.
    env.Append(CCFLAGS=["-ffp-contract=off", "-pipe", "-fPIE"])
    env.Append(LINKFLAGS=["-pie"])
    # The engine finds platform_config.h through this include path, so every platform must add its own folder.
    env.Prepend(CPPPATH=["#platform/externalstub"])
    env.Append(CPPDEFINES=["UNIX_ENABLED", "EXTERNALSTUB_ENABLED"])
    env.Append(LIBS=["pthread", "dl"])

    # core/SCsub builds zstd's x86-64 assembly only for the platforms it lists by name. A platform that is not in that
    # list must switch the assembly off, or the link fails with "undefined reference to ..._fast_asm_loop".
    env.Append(CPPDEFINES=["ZSTD_DISABLE_ASM"])
