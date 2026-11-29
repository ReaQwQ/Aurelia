#include "demo_model.hpp"
#include <stdexcept>
namespace {
constexpr std::array<const char*,5> categories{
    "Appearance", "Accounts", "Preview", "Library", "Application"
};
constexpr std::array<const char*,7> appearance{
    "Appearance","Screen","Colors","Typography","Motion","Interface","Accessibility"
};
constexpr std::array<const char*,6> accounts{
    "Profiles","Names","Groups","Badges","Presence","Privacy"
};
constexpr std::array<const char*,11> preview{
    "General","Soft daylight","Golden hour","Cloudy","Interior","Overcast",
    "Evening","Warm","Cool","Neutral","High contrast"
};
constexpr std::array<const char*,5> library{
    "Overview","Collections","Favorites","Tags","Layout"
};
constexpr std::array<const char*,6> application{
    "General","Notifications","Performance","Shortcuts","Updates","About"
};
constexpr std::array<const char*,13> previewSettings{
    "Auto exposure","White balance","Show guides","Show preview","Soft highlights","Ambient light","Bloom",
    "Vignette","Local contrast","Color correction","Depth of field","Grain","Reduce noise"
};
constexpr std::array<const char*,13> generalSettings{
    "Compact layout","Smooth motion","Accent highlights","Soft borders","Dark palette",
    "Show tooltips","Use thumbnails","Rounded corners","Menu sounds","Color accents",
    "Reduced motion","Detailed labels","Remember selection"
};
std::span<const char* const> pagesFor(int category) {
    switch (category) {
    case 0: return appearance;
    case 1: return accounts;
    case 2: return preview;
    case 3: return library;
    default: return application;
    }
}
}
DemoModel::DemoModel() {
    pages_[2] = 1;
    values_[2][1][4] = true;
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
    return category_ == 2 ? std::span<const char* const>{previewSettings} :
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
