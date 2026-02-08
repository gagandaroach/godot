def can_build(env, platform):
    # Streamline SDK is Windows + Vulkan only
    return platform == "windows" and env.get("rendering_driver", "") != "opengl3"


def configure(env):
    pass


def get_doc_classes():
    return ["StreamlineManager"]


def get_doc_path():
    return "doc_classes"
