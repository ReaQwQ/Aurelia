#pragma once
#include <Aurelia/Style/theme.hpp>
namespace aurelia {
// Layout/presentation choice, not application state or renderer backend choice.
enum class UIMode { Modern, Classic };
[[nodiscard]] Theme makeModeTheme(UIMode mode);
} // namespace aurelia
