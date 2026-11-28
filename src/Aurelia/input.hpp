#pragma once
#include <imgui.h>
#include <array>
#include <bit>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

namespace Aurelia {

struct Command {
    const char* id;
    const char* label;
    ImGuiKeyChord shortcut = 0;
    void (*invoke)(void*) = nullptr;
    void* user = nullptr;
    bool enabled = true;
};

// Supply the same host-owned command span to the router and palette.
bool routeShortcuts(std::span<const Command>, ImGuiInputFlags flags = ImGuiInputFlags_RouteFocused);

struct CommandPalette {
    std::array<char,128> query{};
    // Returns true when an enabled command was executed.
    bool draw(const char* popupId, bool open, std::span<const Command> commands);
};

template<class T> requires std::is_trivially_copyable_v<T>
bool dragSource(const char* type, const T& value, std::string_view preview) {
    if (!ImGui::BeginDragDropSource()) return false;
    struct End { ~End() { ImGui::EndDragDropSource(); } } end;
    ImGui::SetDragDropPayload(type,&value,sizeof(T),ImGuiCond_Once);
    if (!preview.empty()) ImGui::TextUnformatted(preview.data(),preview.data()+preview.size());
    return true;
}

template<class T> requires std::is_trivially_copyable_v<T>
std::optional<T> dropTarget(const char* type) {
    if (!ImGui::BeginDragDropTarget()) return {};
    struct End { ~End() { ImGui::EndDragDropTarget(); } } end;
    const auto* payload = ImGui::AcceptDragDropPayload(type);
    if (!payload || !payload->IsDelivery() || payload->DataSize != sizeof(T)) return {};
    std::array<unsigned char,sizeof(T)> bytes;
    std::memcpy(bytes.data(),payload->Data,sizeof(T));
    return std::bit_cast<T>(bytes);
}
}
