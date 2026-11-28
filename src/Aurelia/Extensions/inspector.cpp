#include <Aurelia/Extensions/inspector.hpp>
#include <Aurelia/animation.hpp>
#include <algorithm>

namespace Aurelia::Extensions::Inspector {

void Capture::begin(int index) noexcept {
    usedItems_ = usedWindows_ = usedAnimations_ = 0;
    frame_ = Frame{.index=index};
    start_ = std::chrono::steady_clock::now();
}

void Capture::end(const AnimationStore& store) noexcept {
    frame_.animationStates = store.states_.size();
    frame_.uiMilliseconds = std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start_).count();
    for (const auto& [key,state] : store.states_) {
        if (usedAnimations_ == itemLimit_) break;
        try {
            if (usedAnimations_ == animations_.size()) animations_.emplace_back();
            auto& animation = animations_[usedAnimations_];
            animation.property.assign(key.property,0,256);
            animation.id = WidgetID{key.id};
            animation.spring = state.isSpring;
            animation.components = state.lanes;
            animation.value = state.value;
            animation.target = state.target;
            ++usedAnimations_;
        } catch (...) { break; }
    }
}

void Capture::finish(const ImDrawData& data) noexcept {
    frame_.drawLists = data.CmdLists.Size;
    frame_.vertices = data.TotalVtxCount;
    frame_.indices = data.TotalIdxCount;
    frame_.drawCommands = 0;
    for (const auto* list : data.CmdLists) frame_.drawCommands += list->CmdBuffer.Size;
    frame_.rendered = data.Valid;
}

void Capture::addItem(ImGuiID window, ImGuiID scope, std::size_t depth, Rect bounds,
                      const Response& response, std::string_view label) noexcept {
    if (usedItems_ < itemLimit_) {
        try {
            if (usedItems_ == items_.size()) items_.emplace_back();
            auto& item = items_[usedItems_];
            item.label.assign(label.substr(0,256));
            item.window = window;
            item.idScope = scope;
            item.bounds = bounds;
            item.layoutDepth = depth;
            item.response = response;
            ++usedItems_;
            return;
        } catch (...) {}
    }
    ++frame_.omittedItems;
}

void Capture::addWindow(ImGuiID id, ImGuiID parent, Rect bounds, Rect content, std::string_view title) noexcept {
    auto active = std::span{windows_}.first(usedWindows_);
    if (std::ranges::find(active,id,&Window::id) != active.end()) return;
    if (usedWindows_ < windowLimit_) {
        try {
            if (usedWindows_ == windows_.size()) windows_.emplace_back();
            auto& window = windows_[usedWindows_];
            window.title.assign(title.substr(0,256));
            window.id = id;
            window.parent = parent;
            window.bounds = bounds;
            window.content = content;
            ++usedWindows_;
            return;
        } catch (...) {}
    }
    ++frame_.omittedWindows;
}

}
