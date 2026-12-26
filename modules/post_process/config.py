def can_build(env, platform):
    # Post-processing runs as a compositor effect on the 3D renderers (Forward+ and Mobile).
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "PostProcess",
        "PostProcessChromaticAberration",
        "PostProcessFilmGrain",
        "PostProcessGodRays",
        "PostProcessLocalExposure",
        "PostProcessOverride",
        "PostProcessProfile",
        "PostProcessShaderEffect",
        "PostProcessVignette",
        "PostProcessVolume3D",
    ]


def get_doc_path():
    return "doc_classes"


# Post-processing is on by default. Disable at build time with: module_post_process_enabled=no
