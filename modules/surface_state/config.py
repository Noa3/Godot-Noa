def can_build(env, platform):
    # The map is read by 3D materials and written by compute shaders; the CPU fallback also runs without them.
    # It uses Texture2DRD, which only exists in builds with a RenderingDevice (not the web platform).
    return not env["disable_3d"] and env["rendering_device"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the node.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["SurfaceStateMap"]


def get_doc_path():
    return "doc_classes"
