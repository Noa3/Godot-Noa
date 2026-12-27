def can_build(env, platform):
    # The materials are for 3D meshes.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of the materials.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "EyeMaterial",
        "HairMaterial",
        "IridescentMaterial",
        "SheenMaterial",
        "ShaderPresetMaterial",
        "SkinMaterial",
        "SkinSweat",
        "StrandHairMaterial",
        "TranslucentMaterial",
    ]


def get_doc_path():
    return "doc_classes"
