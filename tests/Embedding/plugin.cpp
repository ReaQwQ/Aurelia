#include <aurelia.hpp>

namespace {
aurelia::AureliaContext* context = nullptr;
#ifdef AURELIA_TEST_SVG
aurelia::SvgHandle svg;
int releases = 0;
#endif
}

extern "C" __declspec(dllexport) int initializePlugin(ImGuiContext* borrowed) noexcept {
    if (context) return 0;
    try {
        auto* instance = new aurelia::AureliaContext();
        try {
            instance->initialize(borrowed);
            instance->notify("Plugin is ready");
#ifdef AURELIA_TEST_SVG
            releases = 0;
            instance->svg().setTextureBackend({
                nullptr, [](void*, aurelia::SvgBitmap) noexcept -> ImTextureID { return 101; },
                [](void*, ImTextureID id) noexcept { if (id == 101) ++releases; }});
            svg = instance->svg().load(R"(<svg viewBox="0 0 8 8"><circle cx="4" cy="4" r="3"/></svg>)");
            if (!svg) { delete instance; return 0; }
#endif
        } catch (...) {
            delete instance;
            throw;
        }
        context = instance;
        return 1;
    } catch (...) {
        return 0;
    }
}

extern "C" __declspec(dllexport) int drawPlugin() noexcept {
    if (!context) return 0;
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context->imguiContext());
    const bool ownsFrame = context->ownsImGuiContext();
    if (ownsFrame) {
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {640, 480};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        ImGui::NewFrame();
    }
    int result = 0;
    try {
        aurelia::AureliaContext::FrameScope frame(*context);
        context->drawNotifications({{0, 0}, {640, 480}});
        result = 1;
#ifdef AURELIA_TEST_SVG
        context->foreground().svg(svg, {{40, 40}, {60, 60}});
        if (!context->svg().unload(svg) || releases != 0 || context->svg().stats().textures != 1)
            result = 0;
#endif
    } catch (...) {}
    if (ownsFrame) ImGui::Render();
    ImGui::SetCurrentContext(previous);
    return result;
}

#ifdef AURELIA_TEST_SVG
extern "C" __declspec(dllexport) int finishPluginFrame() noexcept {
    try {
        context->svg().finishFrame();
        return releases == 1 && context->svg().stats().textures == 0;
    } catch (...) {
        return 0;
    }
}
#endif

extern "C" __declspec(dllexport) void shutdownPlugin() noexcept {
    delete context;
    context = nullptr;
}
