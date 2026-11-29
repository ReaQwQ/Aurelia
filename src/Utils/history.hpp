#pragma once
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Aurelia::Utils {

// Record already applied changes. Callbacks operate on data owned by the host.
class EditHistory {
public:
    using Action = std::function<void()>;
    EditHistory() = default;
    EditHistory(const EditHistory& other) : entries_(other.entries_), cursor_(other.cursor_) {}
    EditHistory(EditHistory&& other) { *this = std::move(other); }
    EditHistory& operator=(const EditHistory& other) {
        if (this == &other) return *this;
        requireIdle();
        EditHistory copy(other);
        entries_.swap(copy.entries_);
        cursor_ = copy.cursor_;
        return *this;
    }
    EditHistory& operator=(EditHistory&& other) {
        if (this == &other) return *this;
        requireIdle();
        other.requireIdle();
        entries_ = std::move(other.entries_);
        cursor_ = std::exchange(other.cursor_,0);
        other.entries_.clear();
        return *this;
    }
    void record(Action revert, Action reapply) {
        requireIdle();
        if (!revert || !reapply) throw std::invalid_argument("Aurelia: history needs both actions");
        if (cursor_ == entries_.size()) entries_.emplace_back(std::move(revert),std::move(reapply));
        else {
            entries_[cursor_] = {std::move(revert),std::move(reapply)};
            entries_.resize(cursor_+1);
        }
        ++cursor_;
    }
    bool undo() {
        requireIdle();
        if (!canUndo()) return false;
        play(entries_[cursor_-1].first);
        --cursor_;
        return true;
    }
    bool redo() {
        requireIdle();
        if (!canRedo()) return false;
        play(entries_[cursor_].second);
        ++cursor_;
        return true;
    }
    [[nodiscard]] bool canUndo() const noexcept { return cursor_ != 0; }
    [[nodiscard]] bool canRedo() const noexcept { return cursor_ < entries_.size(); }
    void clear() { requireIdle(); entries_.clear(); cursor_ = 0; }
private:
    void requireIdle() const {
        if (executing_) throw std::logic_error("Aurelia: cannot modify a history from its action");
    }
    void play(const Action& action) {
        struct Guard { bool& flag; ~Guard() { flag=false; } } guard{executing_};
        executing_ = true;
        action();
    }
    bool executing_ = false;
    std::vector<std::pair<Action,Action>> entries_;
    std::size_t cursor_ = 0;
};
}
