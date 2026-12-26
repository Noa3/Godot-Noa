def can_build(env, platform):
    # Particle effects are 3D scene nodes that bundle GPUParticles3D emitters.
    return not env["disable_3d"]


def configure(env):
    pass


def can_disable_if_unused():
    # A slim build leaves the module out when the project uses none of its classes (see SLIM_EXPORT.md).
    return True


def get_doc_classes():
    return [
        "ParticleEffect",
        "ParticleEffect3D",
        "ParticleEffectEmitter",
    ]


def get_doc_path():
    return "doc_classes"
