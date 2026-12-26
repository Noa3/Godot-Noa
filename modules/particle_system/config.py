def can_build(env, platform):
    # ParticleSystem3D is a GPUParticles3D.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the node (needs the module opt-in of the build system).
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["ParticleSystem3D", "ParticleBurst", "ParticlePool"]


def get_doc_path():
    return "doc_classes"
