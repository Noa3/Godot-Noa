def can_build(env, platform):
    # Only for the editor and debug templates. Release builds of a game do not contain it.
    # It calls RenderingDevice directly, which does not exist in builds without it (web).
    return env.debug_features and env["rendering_device"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "CullingView",
        "FrameDebugger",
    ]


def get_doc_path():
    return "doc_classes"
