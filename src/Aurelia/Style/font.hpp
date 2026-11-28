#pragma once
#include <imgui.h>
#include <array>
#include <cstddef>

namespace Aurelia {
enum class FontRole : std::size_t { Body, BodyMedium, Heading, Mono, Small, Display, Title, Label, Count };

// FontManager keeps non-owning pointers; the host's ImFontAtlas owns the fonts.
class FontManager {
public:
    void registerFont(FontRole role, ImFont* font) noexcept {
        const auto index = static_cast<std::size_t>(role);
        if (index < fonts_.size()) fonts_[index] = font;
    }
    [[nodiscard]] ImFont* get(FontRole role) const noexcept {
        const auto index = static_cast<std::size_t>(role);
        if (index >= fonts_.size()) return nullptr;
        if (fonts_[index]) return fonts_[index];
        if (role == FontRole::Display || role == FontRole::Title)
            return fonts_[static_cast<std::size_t>(FontRole::Heading)];
        if (role == FontRole::Label)
            return fonts_[static_cast<std::size_t>(FontRole::BodyMedium)];
        return nullptr;
    }
    void clear() noexcept { fonts_.fill(nullptr); }
    // Call after ImGui::CreateContext, before renderer backend initialization.
    // Windows: Segoe UI / Segoe UI Semibold / Consolas from the host OS.
    // Returns false if no system font was available (ImGui's built-in fallback).
    [[nodiscard]] bool loadSystemFonts(ImFontAtlas& atlas);
private:
    std::array<ImFont*, static_cast<std::size_t>(FontRole::Count)> fonts_{};
};
} // namespace Aurelia
