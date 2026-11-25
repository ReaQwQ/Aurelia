#include <windows.h>
#include <cassert>
#ifdef AURELIA_TEST_SHARED_IMGUI
#include <imgui.h>
#else
struct ImGuiContext;
#endif

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    for (int cycle = 0; cycle < 2; ++cycle) {
        HMODULE plugin = LoadLibraryW(argv[1]);
        assert(plugin);
        const auto initialize = reinterpret_cast<int(*)(ImGuiContext*)>(GetProcAddress(plugin, "initializePlugin"));
        const auto draw = reinterpret_cast<int(*)()>(GetProcAddress(plugin, "drawPlugin"));
        const auto shutdown = reinterpret_cast<void(*)()>(GetProcAddress(plugin, "shutdownPlugin"));
        const auto finish = reinterpret_cast<int(*)()>(GetProcAddress(plugin, "finishPluginFrame"));
        assert(initialize && draw && shutdown);
#ifdef AURELIA_TEST_SHARED_IMGUI
        auto* host = ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {640, 480};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        ImGui::NewFrame();
#else
        ImGuiContext* host = nullptr;
#endif
        assert(initialize(host));
        assert(!initialize(host));
        assert(draw());
        if (finish) {
#ifdef AURELIA_TEST_SHARED_IMGUI
            ImGui::Render();
            assert(ImGui::GetDrawData());
#endif
            assert(finish());
        }
        shutdown();
        shutdown();
#ifdef AURELIA_TEST_SHARED_IMGUI
        assert(ImGui::GetCurrentContext() == host);
        if (!finish) ImGui::Render();
        assert(ImGui::GetDrawData());
        ImGui::DestroyContext(host);
#endif
        assert(FreeLibrary(plugin));
    }
}
