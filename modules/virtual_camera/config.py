def can_build(env, platform):
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "CameraBrain2D",
        "CameraBrain3D",
        "PixelPerfectCamera2D",
        "VirtualCamera2D",
        "VirtualCamera3D",
    ]


def get_doc_path():
    return "doc_classes"
