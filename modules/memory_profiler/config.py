def can_build(env, platform):
    # Only for the editor and debug templates. Release builds of a game do not contain it.
    return env.debug_features


def configure(env):
    pass


def get_doc_classes():
    return [
        "MemoryProfiler",
    ]


def get_doc_path():
    return "doc_classes"
