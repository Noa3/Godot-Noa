def can_build(env, platform):
    # Quake maps are 3D, and fgd/blazium_fgd_model_point_class.cpp uses GLTFDocument (the gltf module needs 3D).
    if env["disable_3d"]:
        return False
    env.module_add_dependencies("trenchbroom", ["gltf"])

    # Mold and gold both fail once this module is linked into the huge GCC sanitizer
    # editor binary. Skip on that CI matrix (same as luau_module).
    if platform == "linuxbsd" and env.get("linker") == "mold":
        if env.get("use_asan") or env.get("use_ubsan"):
            print("trenchbroom: disabled for mold+sanitizer builds (linker relocation limit on large editor binaries)")
            return False

    return True


def can_disable_if_unused():
    # Left out of slim export templates when the build profile disables all its classes.
    return True


def configure(env):
    env.Append(CPPDEFINES=["TRENCHBROOM_MODULE_ENABLED"])


def get_doc_classes():
    return [
        "TrenchbroomMap",
        "TrenchbroomMapSettings",
        "TrenchbroomDefaults",
        "TrenchbroomLocalConfig",
        "BlaziumFGDFile",
        "BlaziumFGDEntityClass",
        "BlaziumFGDBaseClass",
        "BlaziumFGDSolidClass",
        "BlaziumFGDPointClass",
        "BlaziumFGDModelPointClass",
        "BlaziumFGDPointClassDisplayDescriptor",
        "TrenchbroomGameConfig",
        "TrenchbroomTag",
        "NetRadiantCustomShader",
        "NetRadiantCustomGamePackConfig",
        "QuakeMapFile",
        "QuakeWadFile",
        "QuakePaletteFile",
        "ResourceImporterQuakeMap",
        "ResourceImporterQuakeWad",
        "ResourceImporterQuakePalette",
        "ResourceImporterQuakeWal",
        "TrenchbroomEditorPlugin",
    ]


def get_doc_path():
    return "doc_classes"
