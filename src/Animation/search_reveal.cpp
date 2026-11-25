#include <Animation/search_reveal.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aurelia::search {
Span centered(float center, float fullWidth, float progress) {
    if (!std::isfinite(center) || !std::isfinite(fullWidth) ||
        !std::isfinite(progress) || fullWidth < 0 || progress < 0 || progress > 1)
        throw std::invalid_argument("Aurelia: invalid centered search reveal");
    const float half = fullWidth * progress * 0.5f;
    return {center-half, center+half};
}
float advance(float progress, bool open, float dt, float duration) {
    if (!std::isfinite(progress) || progress < 0 || progress > 1 ||
        !std::isfinite(dt) || dt < 0 || !std::isfinite(duration) || duration <= 0)
        throw std::invalid_argument("Aurelia: invalid search reveal timing");
    return (std::clamp)(progress + (open ? 1.0f : -1.0f)*dt/duration, 0.0f, 1.0f);
}
namespace {
unsigned char asciiLower(unsigned char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a'-'A')) : c;
}
}
bool matches(std::string_view text, std::string_view query) noexcept {
    if (query.empty()) return true;
    if (text.size() < query.size()) return false;
    for (std::size_t i=0; i+query.size()<=text.size(); ++i) {
        bool match=true;
        for (std::size_t j=0;j<query.size();++j)
            if (asciiLower(static_cast<unsigned char>(text[i+j])) !=
                asciiLower(static_cast<unsigned char>(query[j]))) { match=false; break; }
        if (match) return true;
    }
    return false;
}
} // namespace aurelia::search
