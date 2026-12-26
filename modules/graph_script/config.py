def can_build(env, platform):
    # Editor-only: the visual graph view is a tool for writing scripts.
    # Games and export templates do not contain any of it.
    return env.editor_build


def configure(env):
    pass


def get_doc_classes():
    return []


def get_doc_path():
    return ""
