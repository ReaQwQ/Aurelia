#include <Notifications/toast.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aurelia {
float Toast::opacity() const noexcept {
    // Scale the ramps for very short notifications so they still get an opaque
    // middle interval instead of entering and exiting simultaneously.
    const float enterDuration = (std::min)(0.18f, duration * 0.25f);
    const float exitDuration = (std::min)(0.30f, duration * 0.25f);
    const float enter = ease(Easing::OutCubic, enterDuration > 0 ? age / enterDuration : 1.0f);
    const float exit = ease(Easing::InCubic, exitDuration > 0 ? (duration-age) / exitDuration : 1.0f);
    return (std::clamp)((std::min)(enter,exit),0.0f,1.0f);
}
float Toast::slideProgress() const noexcept {
    const float enterDuration = (std::min)(0.18f, duration * 0.25f);
    return ease(Easing::OutCubic, enterDuration > 0 ? age / enterDuration : 1.0f);
}
void ToastManager::push(std::string_view message, float seconds) {
    push(message,seconds,ToastTone::Info);
}
void ToastManager::push(std::string_view message, float seconds, ToastTone tone) {
    if (message.empty() || !std::isfinite(seconds) || seconds <= 0)
        throw std::invalid_argument("Aurelia: toast requires text and positive lifetime");
    auto found = std::find_if(entries_.begin(),entries_.end(),[&](const Toast& t) { return t.message == message && t.tone == tone; });
    if (found != entries_.end()) { found->age = 0; found->duration = seconds; return; }
    entries_.push_back(Toast{std::string(message),0.0f,seconds,tone});
    if (entries_.size() > 3) entries_.erase(entries_.begin());
}
void ToastManager::tick(float dt) {
    if (!std::isfinite(dt) || dt < 0) throw std::invalid_argument("Aurelia: invalid toast delta time");
    for (auto& entry : entries_) entry.age += dt;
    std::erase_if(entries_,[](const Toast& t) { return t.age >= t.duration; });
}
} // namespace aurelia
