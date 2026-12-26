def can_build(env, platform):
    # Draws 3D into a viewport, so it needs the 3D part of the engine.
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "Model2D",
    ]


def get_doc_path():
    return "doc_classes"
