#pragma once

#include <string_view>

namespace aurelia::search {
// Pure geometry for a search field that grows symmetrically from its centre.
struct Span { float left = 0.0f; float right = 0.0f; [[nodiscard]] float width() const noexcept { return right-left; } };
[[nodiscard]] Span centered(float center, float fullWidth, float progress);
// Linear normalized progress. Ease it only for display, so reversing direction is continuous.
[[nodiscard]] float advance(float progress, bool open, float deltaSeconds, float durationSeconds);
// ASCII case-insensitive search for labels/keys (UTF-8 byte sequences match exactly).
[[nodiscard]] bool matches(std::string_view text, std::string_view query) noexcept;
} // namespace aurelia::search
