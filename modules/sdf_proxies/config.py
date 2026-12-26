def can_build(env, platform):
    # The proxies are used by the SDF far shadows of the 3D renderer.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use SDFShadowProxy3D.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["SDFShadowProxy3D"]


def get_doc_path():
    return "doc_classes"
