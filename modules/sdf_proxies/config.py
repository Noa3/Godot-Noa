def can_build(env, platform):
    # The proxies are used by the SDF far shadows of the 3D renderer.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use SDFShadowProxy3D.
    return True


def must_keep(env):
    # The automatic proxies of BBLight (project setting bblight/dynamic_objects) need this module without any class being used.
    # A build profile keeps the "bblight" option only when the project turns BBLight on, so the exported game lights the same.
    return bool(env["bblight"])


def configure(env):
    pass


def get_doc_classes():
    return ["SDFShadowProxy3D"]


def get_doc_path():
    return "doc_classes"
