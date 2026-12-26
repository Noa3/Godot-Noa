def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the nodes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "AudioShapePlayer2D",
        "AudioShapePlayer3D",
    ]


def get_doc_path():
    return "doc_classes"
