def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use ContentPacks or the content classes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "ContentDownloadScreen",
        "ContentEntry",
        "ContentGroup",
        "ContentGroups",
        "ContentOperation",
        "ContentPacks",
        "ContentUnityImport",
    ]


def get_doc_path():
    return "doc_classes"
