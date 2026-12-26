def can_build(env, platform):
    # Only 3D rendering has a scaling factor that can follow the load.
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "DynamicResolution",
    ]


def get_doc_path():
    return "doc_classes"
