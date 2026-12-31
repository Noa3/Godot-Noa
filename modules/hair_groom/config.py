def can_build(env, platform):
    # Hair grooms become ribbon meshes for StrandHairMaterial, a 3D material.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the class.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "HairGroom",
        "HairGroom3D",
        "HairGroomSimulation",
    ]


def get_doc_path():
    return "doc_classes"
