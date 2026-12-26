def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the game does not record itself (MovieCapture is not used).
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "LiveRecorder",
        "MovieCapture",
    ]


def get_doc_path():
    return "doc_classes"
