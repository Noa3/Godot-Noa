def can_build(env, platform):
    # Supported architectures and platforms depend on the Embree library.
    if env["arch"] == "arm64" and platform == "windows" and env.msvc:
        return False
    if env["arch"] in ["x86_64", "arm64", "wasm32"]:
        return True
    if env["arch"] == "x86_32" and platform == "windows":
        return True
    return False


def get_opts(platform):
    from SCons.Variables import BoolVariable

    return [
        BoolVariable(
            "embree_avx2",
            "Godot-Noa: build Embree's AVX and AVX2 kernels next to the SSE2 ones on x86_64 desktop (about 3.7 MB more, faster rays on CPUs with AVX2)",
            True,
        ),
    ]


def configure(env):
    pass
