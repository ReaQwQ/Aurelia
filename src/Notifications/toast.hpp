#pragma once
#include <Animation/animation.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace aurelia {
enum class ToastTone { Info, Success, Warning, Error };

struct Toast {
    std::string message;
    float age = 0.0f;
    float duration = 2.0f;
    ToastTone tone = ToastTone::Info;
    [[nodiscard]] float opacity() const noexcept;
    // Entrance only; unlike opacity, exit does not slide the notification back.
    [[nodiscard]] float slideProgress() const noexcept;
};

// Small context-owned notification stack. Draw is separate; updates are deterministic.
class ToastManager {
public:
    void push(std::string_view message, float seconds = 2.0f);
    void push(std::string_view message, float seconds, ToastTone tone);
    void tick(float dt);
    [[nodiscard]] const std::vector<Toast>& entries() const noexcept { return entries_; }
    void clear() noexcept { entries_.clear(); }
private:
    std::vector<Toast> entries_;
};
} // namespace aurelia
