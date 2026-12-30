def is_enabled():
    from SCons.Script import ARGUMENTS

    # Godot-Noa: network servers are editor-only by default. Export templates
    # only contain this module when built with module_httpserver_enabled=yes.
    return ARGUMENTS.get("target", "editor") == "editor"


def can_build(env, platform):
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "HTTPServer",
        "HTTPRequestContext",
        "HTTPResponse",
        "SSEConnection",
    ]


def get_doc_path():
    return "doc_classes"
