#pragma once
#include <array>
#include <span>

// Pure demo state: independent of ImGui, Win32 and the renderer, therefore testable.
class DemoModel {
public:
    static constexpr int categoryCount = 5;
    static constexpr int maxPages = 11;
    static constexpr int settingsCount = 13;
    DemoModel();
    [[nodiscard]] int category() const noexcept { return category_; }
    [[nodiscard]] int page() const noexcept { return pages_[category_]; }
    [[nodiscard]] std::span<const char* const> categories() const noexcept;
    [[nodiscard]] std::span<const char* const> pages() const noexcept;
    [[nodiscard]] std::span<const char* const> pagesForCategory(int index) const;
    [[nodiscard]] int pageOf(int index) const;
    [[nodiscard]] std::span<const char* const> settings() const noexcept;
    // Returns true only when the selection changed; each category remembers its page.
    bool selectCategory(int index);
    bool selectPage(int index);
    [[nodiscard]] bool& value(int setting);
    [[nodiscard]] bool value(int setting) const;
private:
    int category_ = 2;
    std::array<int,categoryCount> pages_{};
    std::array<std::array<std::array<bool,settingsCount>,maxPages>,categoryCount> values_{};
};
