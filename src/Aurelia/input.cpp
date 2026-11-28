#include <Aurelia/input.hpp>
#include <imgui_internal.h>
#include <Aurelia/search_reveal.hpp>

namespace Aurelia {

bool routeShortcuts(std::span<const Command> commands, ImGuiInputFlags flags) {
    const Command* selected = nullptr;
    for (const auto& command : commands) {
        if (!command.enabled || !command.invoke || !command.shortcut) continue;
        const bool pressed = ImGui::Shortcut(command.shortcut,flags);
        if (pressed && !selected) selected = &command;
    }
    if (!selected) return false;
    selected->invoke(selected->user);
    return true;
}

bool CommandPalette::draw(const char* popupId, bool open, std::span<const Command> commands) {
    if (open) {
        query[0] = '\0';
        ImGui::OpenPopup(popupId);
    }
    ImGui::SetNextWindowSizeConstraints({240,0},{640,480});
    if (!ImGui::BeginPopup(popupId)) return false;
    const Command* selected = nullptr;
    {
        struct End { ~End() { ImGui::EndPopup(); } } end;
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        const bool enter = ImGui::InputTextWithHint("##query","Search commands",query.data(),query.size(),
                                                   ImGuiInputTextFlags_EnterReturnsTrue);
        bool first = true;
        for (const auto& command : commands) {
            if (!command.id || !command.label || !Search::matches(command.label,query.data())) continue;
            ImGui::PushID(command.id);
            const bool enabled = command.enabled && command.invoke;
            const bool pressed = ImGui::Selectable(command.label,false,
                                                  enabled ? 0 : ImGuiSelectableFlags_Disabled);
            if (command.shortcut) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s",ImGui::GetKeyChordName(command.shortcut));
            }
            ImGui::PopID();
            if (enabled && (pressed || (enter && first))) selected = &command;
            if (enabled) first = false;
        }
        if (selected) ImGui::CloseCurrentPopup();
    }
    if (!selected) return false;
    selected->invoke(selected->user);
    return true;
}
}
