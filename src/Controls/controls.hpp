#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aurelia::controls {

struct Range { float low = 0.0f, high = 0.0f; };
enum class Handle : std::uint8_t { Low, High };

// Pure calculations shared by mouse, keyboard and CPU-only tests. A track's
// endpoints are screen-space coordinates, but its values are ordinary floats.
[[nodiscard]] float valueAt(float pointer, float start, float end,
                            float minimum, float maximum);
[[nodiscard]] float fraction(float value, float minimum, float maximum);
[[nodiscard]] Handle nearestHandle(float pointer, float start, float end,
                                   Range values, float minimum, float maximum);
[[nodiscard]] Range setHandle(Range values, Handle handle, float value,
                              float minimum, float maximum);
// Strict locale-independent numeric text; rejects NaN, INF, trailing garbage.
// Finite out-of-range values clamp; malformed values never touch application state.
[[nodiscard]] std::optional<float> parseNumber(std::string_view text, float minimum, float maximum);
[[nodiscard]] std::string formatNumber(float value, int decimals);
void validateDecimals(int decimals);
void validateBounds(float minimum, float maximum);
void validateRange(Range values, float minimum, float maximum);

} // namespace aurelia::controls
