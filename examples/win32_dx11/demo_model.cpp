#include "demo_model.hpp"
#include <stdexcept>
namespace {
constexpr std::array<const char*,5> categories{
    "Visuals", "Players", "World", "Inventory", "Miscellaneous"
};
constexpr std::array<const char*,7> visuals{
    "Appearance","Screen","Colors","Typography","Motion","Interface","Accessibility"
};
constexpr std::array<const char*,6> players{
    "Profiles","Names","Groups","Badges","Presence","Privacy"
};
constexpr std::array<const char*,11> world{
    "Global","Dust II","Overpass","Mirage","Main Menu","Anubis",
    "Inferno","Nuke","Train","Ancient","Vertigo"
};
constexpr std::array<const char*,5> inventory{
    "Overview","Collections","Favorites","Tags","Layout"
};
constexpr std::array<const char*,6> misc{
    "General","Notifications","Performance","Shortcuts","Updates","About"
};
constexpr std::array<const char*,13> worldSettings{
    "Nightmode","Fullbright","Exposure","Sunlight","Sky","Fog","Bloom",
    "Vignette","Local Contrast","Color Correction","Depth of Field","Weather","Removals"
};
constexpr std::array<const char*,13> generalSettings{
    "Compact layout","Smooth motion","Accent highlights","Soft borders","Dark palette",
    "Show tooltips","Use thumbnails","Rounded corners","Menu sounds","Color accents",
    "Reduced motion","Detailed labels","Remember selection"
};
std::span<const char* const> pagesFor(int category) {
    switch (category) {
    case 0: return visuals;
    case 1: return players;
    case 2: return world;
    case 3: return inventory;
    default: return misc;
    }
}
}
DemoModel::DemoModel() {
    pages_[2] = 1; // Match visual-reference initial selection: Dust II.
    values_[2][1][4] = true; // Initial Sky state only; the user can turn it off.
}
std::span<const char* const> DemoModel::categories() const noexcept { return ::categories; }
std::span<const char* const> DemoModel::pages() const noexcept { return pagesFor(category_); }
std::span<const char* const> DemoModel::pagesForCategory(int index) const {
    if (index < 0 || index >= categoryCount) throw std::out_of_range("Unknown category");
    return pagesFor(index);
}
int DemoModel::pageOf(int index) const {
    if (index < 0 || index >= categoryCount) throw std::out_of_range("Unknown category");
    return pages_[index];
}
std::span<const char* const> DemoModel::settings() const noexcept {
    return category_ == 2 ? std::span<const char* const>{worldSettings} :
                            std::span<const char* const>{generalSettings};
}
bool DemoModel::selectCategory(int index) {
    if (index < 0 || index >= categoryCount) throw std::out_of_range("Unknown category");
    if (index == category_) return false;
    category_ = index;
    return true;
}
bool DemoModel::selectPage(int index) {
    if (index < 0 || index >= static_cast<int>(pages().size()))
        throw std::out_of_range("Unknown page");
    if (index == pages_[category_]) return false;
    pages_[category_] = index;
    return true;
}
bool& DemoModel::value(int setting) {
    if (setting < 0 || setting >= settingsCount) throw std::out_of_range("Unknown setting");
    return values_[category_][page()][setting];
}
bool DemoModel::value(int setting) const {
    if (setting < 0 || setting >= settingsCount) throw std::out_of_range("Unknown setting");
    return values_[category_][page()][setting];
}
