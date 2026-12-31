def can_build(env, platform):
    # Post-processing runs as a compositor effect on the 3D renderers (Forward+ and Mobile).
    return not env["disable_3d"] and env["rendering_device"]


def configure(env):
    pass


def can_disable_if_unused():
    # A slim build leaves the module out when the project uses none of its classes (see SLIM_EXPORT.md).
    return True


def get_doc_classes():
    return [
        "PostProcess",
        "PostProcessAmbientOcclusion",
        "PostProcessDepthOfField",
        "PostProcessChromaticAberration",
        "PostProcessFilmGrain",
        "PostProcessLocalExposure",
        "PostProcessMotionBlur",
        "PostProcessOverride",
        "PostProcessProfile",
        "PostProcessShaderEffect",
        "PostProcessVignette",
        "PostProcessVolume3D",
    ]


def get_doc_path():
    return "doc_classes"


# Post-processing is on by default. Disable at build time with: module_post_process_enabled=no
