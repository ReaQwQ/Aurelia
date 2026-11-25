#pragma once
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace aurelia::popup {
enum class Phase { Closed, Opening, Open, Closing };
struct Motion {
    Phase phase = Phase::Closed;
    float progress = 0.0f; // linear 0..1; apply easing in painter
    bool visible = false;
    bool interactive = false; // false when closing: don't use as a hit target
};
// Context-owned lifecycle for visual popup transitions. This is independent
// of ImGui's BeginPopup/EndPopup and does not itself draw or capture input.
class MotionStore {
public:
    void beginFrame(float deltaSeconds);
    [[nodiscard]] Motion update(std::uint64_t id, bool wantsOpen,
                                float durationSeconds = 0.16f, bool enabled = true);
    void clear() noexcept;
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
private:
    struct Entry { float progress = 0; std::uint64_t seen = 0; bool wantsOpen = false; };
    std::unordered_map<std::uint64_t, Entry> entries_;
    std::uint64_t frame_ = 0;
    float dt_ = 0;
    bool ready_ = false;
};
} // namespace aurelia::popup
