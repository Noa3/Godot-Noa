def can_build(env, platform):
    # Particle effects are 3D scene nodes that bundle GPUParticles3D emitters.
    return not env["disable_3d"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "ParticleEffect",
        "ParticleEffect3D",
        "ParticleEffectEmitter",
    ]


def get_doc_path():
    return "doc_classes"
