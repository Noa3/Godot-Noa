def can_build(env, platform):
    # Blend shapes and bones of 3D characters.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the node.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "FaceExpression",
        "FaceRig3D",
    ]


def get_doc_path():
    return "doc_classes"
