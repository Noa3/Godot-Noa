def is_enabled():
    from SCons.Script import ARGUMENTS

    # Godot-Noa: network servers are editor-only by default. Export templates
    # only contain this module when built with module_justamcp_enabled=yes.
    return ARGUMENTS.get("target", "editor") == "editor"


def can_build(env, platform):
    # Uses EngineDebugger, which only exists with DEBUG_ENABLED.
    if env["target"] == "template_release":
        return False
    # Depending on websocket and mbedtls for networking
    env.module_add_dependencies("justamcp", ["websocket", "mbedtls"], True)
    env.module_add_dependencies("justamcp", ["httpserver"], False)
    # Editor-only modules: required in the editor catalog, optional in export templates.
    env.module_add_dependencies("justamcp", ["assettags"], True)
    env.module_add_dependencies("justamcp", ["semanticsearch"], True)
    env.module_add_dependencies("justamcp", ["remote_control"], True)
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "JustAMCPRuntime",
        "JustAMCPServer",
        "JustAMCPToolExecutor",
        "JustAMCPSceneTools",
        "JustAMCPResourceTools",
        "JustAMCPAnimationTools",
        "JustAMCPAnalysisTools",
        "JustAMCPAudioTools",
        "JustAMCPBatchTools",
        "JustAMCPDebuggerBridge",
        "JustAMCPDebuggerTools",
        "JustAMCPDocumentationTools",
        "JustAMCPErgonomicsTools",
        "JustAMCPExportTools",
        "JustAMCPInputTools",
        "JustAMCPMultiuserTools",
        "JustAMCPNodeTools",
        "JustAMCPParticleTools",
        "JustAMCPPhysicsTools",
        "JustAMCPProfilingTools",
        "JustAMCPProjectTools",
        "JustAMCPScene3DTools",
        "JustAMCPScriptTools",
        "JustAMCPShaderTools",
        "JustAMCPMcpSetupDialog",
        "JustAMCPSkillDialog",
        "JustAMCPSpriteFramesTools",
        "JustAMCPThemeTools",
        "JustAMCPTileMapTools",
        "JustAMCPPrompt",
        "JustAMCPPromptBlaziumContext",
        "JustAMCPPromptBlaziumWorkflow",
        "JustAMCPPromptEditorState",
        "JustAMCPPromptExecutor",
        "JustAMCPPromptProjectInfo",
        "JustAMCPResource",
        "JustAMCPResourceExecutor",
        "JustAMCPResourceProjectFile",
        "JustAMCPResourceUI",
        "JustAMCPTaskManager",
        "JustAMCPAssetTagsTools",
        "JustAMCPToolsetRegistry",
        "JustAMCPPromptAssetTaggingWorkflow",
        "JustAMCPToolCategoryBridge",
        "JustAMCPMCPAppsHost",
        "JustAMCPMCPClient",
        "JustAMCPMCPClientBridge",
        "JustAMCPSemanticSearchTools",
        "JustAMCPAIContextTools",
        "JustAMCPLlamaCppTools",
        "JustAMCPSherpaOnnxTools",
        "JustAMCPAIControllerTools",
    ]


def get_doc_path():
    return "doc_classes"
