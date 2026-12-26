def can_build(env, platform):
    # Quality levels only make sense with 3D rendering.
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return ["RenderQuality"]


def get_doc_path():
    return "doc_classes"
