#include <Animation/popup_motion.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aurelia::popup {
void MotionStore::beginFrame(float dt) {
    if (!std::isfinite(dt) || dt < 0.0f)
        throw std::invalid_argument("Aurelia popup: invalid frame time");
    dt_ = dt; ready_ = true; ++frame_;
    if (frame_ % 240 == 0) {
        for (auto it=entries_.begin(); it!=entries_.end();) {
            if (frame_ - it->second.seen > 180) it=entries_.erase(it);
            else ++it;
        }
    }
}
Motion MotionStore::update(std::uint64_t id, bool open, float duration, bool enabled) {
    if (!ready_) throw std::logic_error("Aurelia popup: beginFrame required");
    if (!id || !std::isfinite(duration) || duration < 0.0f)
        throw std::invalid_argument("Aurelia popup: invalid id or duration");
    auto it = entries_.find(id);
    if (it == entries_.end() && !open) return {};
    if (it != entries_.end() && it->second.seen == frame_)
        throw std::logic_error("Aurelia popup: ID updated twice in one frame");
    auto& entry = entries_[id];
    entry.seen = frame_;
    entry.wantsOpen = open;
    if (!enabled || duration == 0.0f) entry.progress = open ? 1.0f : 0.0f;
    else entry.progress = (std::clamp)(entry.progress + (open ? dt_ : -dt_)/duration, 0.0f, 1.0f);
    const Motion motion{open ? (entry.progress >= 1.0f ? Phase::Open : Phase::Opening)
                             : (entry.progress <= 0.0f ? Phase::Closed : Phase::Closing),
                        entry.progress, entry.progress > 0.0f, open};
    if (motion.phase == Phase::Closed) entries_.erase(id);
    return motion;
}
void MotionStore::clear() noexcept { entries_.clear(); frame_=0; dt_=0; ready_=false; }
} // namespace aurelia::popup
