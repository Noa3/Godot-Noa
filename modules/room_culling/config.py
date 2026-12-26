def can_build(env, platform):
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of its classes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "Room3D",
        "Portal3D",
        "RoomCulling3D",
    ]


def get_doc_path():
    return "doc_classes"
