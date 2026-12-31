def can_build(env, platform):
    # The queue measures texture size on screen through the 3D camera (Viewport::get_camera_3d()).
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the node.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["TextureUpscaler", "TextureUpscaleQueue", "TextureUpscaleBatch"]


def get_doc_path():
    return "doc_classes"
