def can_build(env, platform):
    # The sky is only used by 3D scenes.
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return ["AtmosphereSkyMaterial"]


def get_doc_path():
    return "doc_classes"
