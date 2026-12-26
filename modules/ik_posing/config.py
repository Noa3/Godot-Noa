def can_build(env, platform):
    # Editor-only module: nothing in it is needed by exported games.
    return env.editor_build


def configure(env):
    pass


def get_doc_classes():
    return []


def get_doc_path():
    return ""
