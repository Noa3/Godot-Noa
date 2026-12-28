def can_build(env, platform):
    # Origin shifting moves Node3D nodes.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of its classes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "WorldPosition",
        "FloatingOrigin",
        "WorldAnchor3D",
        "ProjectileTracer3D",
        "WorldSpace3D",
        "WorldSpaceLayer3D",
        "CellSource",
        "WorldStreamer3D",
    ]


def get_doc_path():
    return "doc_classes"
