#include <aurelia.hpp>

namespace {
aurelia::AureliaContext* context = nullptr;
}

extern "C" __declspec(dllexport) int initializePlugin(ImGuiContext* borrowed) noexcept {
    if (context) return 0;
    try {
        auto* instance = new aurelia::AureliaContext();
        try {
            instance->initialize(borrowed);
            instance->notify("Plugin is ready");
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
    } catch (...) {}
    if (ownsFrame) ImGui::Render();
    ImGui::SetCurrentContext(previous);
    return result;
}

extern "C" __declspec(dllexport) void shutdownPlugin() noexcept {
    delete context;
    context = nullptr;
}
