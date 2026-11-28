#include <Aurelia/context.hpp>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace Aurelia {
namespace {

ImVec2 scaled(ImVec2 value, float scale) {
    if (value.x < 0 || value.y < 0 || !std::isfinite(value.x*scale) || !std::isfinite(value.y*scale))
        throw std::invalid_argument("Aurelia: invalid scroll area dimensions");
    return {value.x*scale,value.y*scale};
}

bool popupBoundary(const ImGuiWindow& window) {
    return (window.Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildMenu | ImGuiWindowFlags_Tooltip)) != 0;
}

ImGuiWindow* wheelParent(ImGuiWindow* window) {
    if (!window || popupBoundary(*window) || !(window->Flags & ImGuiWindowFlags_ChildWindow))
        return nullptr;
    return window->ParentWindow;
}

bool onWheelPath(ImGuiWindow* child, const ImGuiWindow* ancestor) {
    for (auto* window = child; window; window = wheelParent(window))
        if (window == ancestor) return true;
    return false;
}

bool draggingScrollbar(const ImGuiContext& g, ImGuiWindow* window, int axis) {
    return g.ActiveId && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
        g.ActiveId == ImGui::GetWindowScrollbarID(window,static_cast<ImGuiAxis>(axis));
}

float bounded(float value, float end) {
    return (std::clamp)(value,0.0f,end);
}

void setNativeScroll(ImGuiWindow* window, int axis, float value) {
    if (axis == ImGuiAxis_X) ImGui::SetScrollX(window,value);
    else ImGui::SetScrollY(window,value);
}

} // namespace

void AureliaContext::pushScrollbarStyle(float width) const {
    const auto& colors = theme_.colors;
    const auto& bar = theme_.scrollbar;
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,width);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding,theme_.metrics.rounding*scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize,(std::max)(1.0f,bar.minThumbLength*scale_));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,bar.trackColor);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,bar.thumbColor);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered,colors.focus);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive,colors.accent);
}

void AureliaContext::popScrollbarStyle() {
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
}

void AureliaContext::routeScrollWheel() {
    if (scroll_.scrollAreas.empty()) return;
    auto& g = *imgui_;
    const auto& io = g.IO;
    if (io.KeyCtrl || (io.MouseWheel == 0 && io.MouseWheelH == 0)) return;
    ImGuiWindow* hovered = g.HoveredWindow;
    ImGuiWindow* native = g.WheelingWindowScrolledFrame == g.FrameCount ? g.WheelingWindow : nullptr;
    ImVec2 wheel = io.MouseWheelRequestAxisSwap ? ImVec2{io.MouseWheel,0} : ImVec2{io.MouseWheelH,io.MouseWheel};
    int nativeAxis = ImGuiAxis_None;
    if (native) {
        const bool x = wheel.x != 0 && native->ScrollMax.x > 0;
        const bool y = wheel.y != 0 && native->ScrollMax.y > 0;
        if (x && y) nativeAxis = g.WheelingAxisAvg.x > g.WheelingAxisAvg.y ? ImGuiAxis_X : ImGuiAxis_Y;
        else nativeAxis = x ? ImGuiAxis_X : y ? ImGuiAxis_Y : ImGuiAxis_None;
    }
    auto tracked = [&](ImGuiWindow* window) -> ScrollAreaState* {
        if (window->Flags & ImGuiWindowFlags_NoMouseInputs) return nullptr;
        auto entry = scroll_.scrollAreas.find(window->ChildId ? window->ChildId : window->ID);
        return entry != scroll_.scrollAreas.end() && entry->second.owner == window &&
            entry->second.lastSeen + 1 == frameSerial_ ? &entry->second : nullptr;
    };

    // Native ImGui applies wheel targets during NewFrame, before Aurelia begins.
    // Replace that target only when routing through an Aurelia child, or when
    // a popup has interrupted a wheel lock on an underlying window.
    if (nativeAxis != ImGuiAxis_None && !onWheelPath(hovered,native)) {
        bool blocked = !hovered && !g.OpenPopupStack.empty();
        for (auto* window = hovered; window; window = wheelParent(window))
            blocked |= popupBoundary(*window) || tracked(window);
        if (blocked) {
            native->ScrollTarget[nativeAxis] = FLT_MAX;
            g.WheelingWindowReleaseTimer = 0;
            native = nullptr;
            nativeAxis = ImGuiAxis_None;
        }
    }
    if (!hovered) return;
    for (int axis = 0; axis < 2; ++axis) {
        float remaining = wheel[axis];
        const auto key = io.MouseWheelRequestAxisSwap || axis == ImGuiAxis_Y ? ImGuiKey_MouseWheelY : ImGuiKey_MouseWheelX;
        const auto keyOwner = ImGui::GetKeyOwner(key);
        if (remaining == 0 || (keyOwner != ImGuiKeyOwner_NoOwner && keyOwner != hovered->ID &&
            (!g.WheelingWindow || keyOwner != g.WheelingWindow->ID)))
            continue;

        bool routed = false;
        for (auto* window = hovered; window && remaining != 0; window = wheelParent(window)) {
            auto* state = tracked(window);
            if (!state) {
                if (popupBoundary(*window)) break;
                if ((window->Flags & (ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMouseInputs)) ||
                    window->ScrollMax[axis] <= 0) continue;
                if (routed) {
                    const auto extent = axis == ImGuiAxis_X ? window->InnerRect.GetWidth() : window->InnerRect.GetHeight();
                    const float step = std::trunc((std::min)((axis == ImGuiAxis_X ? 2 : 5)*window->FontRefSize,extent*0.67f));
                    setNativeScroll(window,axis,window->Scroll[axis]-remaining*step);
                }
                break;
            }
            if (!routed && native && nativeAxis == axis) native->ScrollTarget[axis] = FLT_MAX;
            routed = true;
            if (axis == ImGuiAxis_X ? !state->horizontal : !state->vertical) continue;
            if (draggingScrollbar(g,window,axis)) break;
            const float max = window->ScrollMax[axis];
            const float start = bounded(state->target[axis],max);
            const float target = bounded(start-remaining*state->step,max);
            state->target[axis] = target;
            if (target == start-remaining*state->step) break;
            remaining -= (start-target)/state->step;
        }
    }
}

bool AureliaContext::beginScrollArea(const char* id, const ScrollAreaOptions& options) {
    requireFrame();
    if (painting_ || imgui_->CurrentWindow->IsFallbackWindow)
        throw std::logic_error("Aurelia: scroll area needs a parent window outside a renderer");
    if (!id || !*id) throw std::invalid_argument("Aurelia: scroll area needs a nonempty ID");
    auto size = scaled(options.size,scale_);
    auto content = scaled(options.contentSize,scale_);
    const auto& m = theme_.metrics;
    const auto& bar = theme_.scrollbar;
    const auto padding = scaled(options.padding.value_or(ImVec2{m.paddingX,m.paddingY}),scale_);
    const float step = options.wheelStep.value_or(bar.wheelStep)*scale_;
    const float width = options.scrollbarWidth.value_or(bar.hitWidth)*scale_;
    if (!(step > 0) || !std::isfinite(step) || !(width > 0) || !std::isfinite(width))
        throw std::invalid_argument("Aurelia: invalid scroll area metrics");

    ImGui::PushID(this);
    const auto childId = ImGui::GetID(id);
    ImGui::PopID();
    const ImVec2 next = prepareScroll(childId,options.horizontal,options.vertical,options.smooth);
    // ImGui has no per-axis NoVerticalScrollbar flag.
    if (!options.vertical) content.y = 1;
    if (!options.horizontal) content.x = 0;

    if (layout_.depth()) {
        const auto bounds = layout_.allocate(size.y > 0 ? size.y : layout_.remainingHeight(),size.x);
        if (!size.x) size.x = (std::max)(1.0f,bounds.width());
        if (!size.y) size.y = (std::max)(1.0f,bounds.height());
        ImGui::SetCursorScreenPos(bounds.min);
    }
    if (content.x || content.y) ImGui::SetNextWindowContentSize(content);
    ImGui::SetNextWindowScroll(next);
    ImGuiWindowFlags flags = options.horizontal ? ImGuiWindowFlags_HorizontalScrollbar : 0;
    if (!options.keyboard) flags |= ImGuiWindowFlags_NoNav;
    if (!options.inputs) flags |= ImGuiWindowFlags_NoInputs;
    if (!options.backgroundVisible) flags |= ImGuiWindowFlags_NoBackground;
    if (options.scrollbar == ScrollbarVisibility::Hidden || (!options.horizontal && !options.vertical))
        flags |= ImGuiWindowFlags_NoScrollbar;
    if (options.scrollbar == ScrollbarVisibility::Always) {
        if (options.vertical) flags |= ImGuiWindowFlags_AlwaysVerticalScrollbar;
        if (options.horizontal) flags |= ImGuiWindowFlags_AlwaysHorizontalScrollbar;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,padding);
    ImGui::PushStyleColor(ImGuiCol_ChildBg,theme_.colors.color(ColorRole::Surface));
    pushScrollbarStyle(width);
    const bool visible = ImGui::BeginChild(childId,size,ImGuiChildFlags_AlwaysUseWindowPadding,flags);
    if (inspector_) inspectWindow(imgui_->CurrentWindow,id);
    popScrollbarStyle();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    auto* window = imgui_->CurrentWindow;
    updateScroll(childId,window,next,options.horizontal,options.vertical,step);

    const auto pos = ImGui::GetCursorScreenPos();
    auto avail = ImGui::GetContentRegionAvail();
    avail.y = window->InnerRect.GetHeight()-2*window->WindowPadding.y;
    try {
        scroll_.panelScrollFrames.push_back({childId,{},visible,++scopeSerial_,window,true});
        try {
            layout_.push({pos,{pos.x+(std::max)(0.0f,avail.x),pos.y+(std::max)(0.0f,avail.y)}},
                         {},m.itemSpacing*scale_);
        } catch (...) {
            scroll_.panelScrollFrames.pop_back();
            throw;
        }
    } catch (...) {
        ImGui::EndChild();
        throw;
    }
    return visible;
}

ImVec2 AureliaContext::prepareScroll(ImGuiID id, bool horizontal, bool vertical, bool smooth) {
    auto& state = scroll_.scrollAreas[id];
    ImVec2 next{-1,-1};
    const bool continuing = state.owner && state.lastSeen + 1 == frameSerial_;
    for (int axis = 0; axis < 2; ++axis) {
        if (!(axis == ImGuiAxis_X ? horizontal : vertical)) {
            next[axis] = 0;
            state.target[axis] = state.precise[axis] = 0;
            continue;
        }
        if (!continuing) continue;
        auto* window = state.owner;
        if (window->ScrollTarget[axis] != FLT_MAX || draggingScrollbar(*imgui_,window,axis))
            continue;
        const float current = window->Scroll[axis];
        const float target = bounded(state.target[axis],window->ScrollMax[axis]);
        if (current == target && state.precise[axis] == target) continue;
        if (std::abs(state.precise[axis]-current) >= 1.0f) state.precise[axis] = current;
        const float seconds = smooth && theme_.motion.enabled ? theme_.scrollbar.smoothSeconds : 0;
        const float proposed = Scroll::approach(state.precise[axis],target,
                                               imgui_->IO.DeltaTime*theme_.motion.speed,seconds);
        state.precise[axis] = std::abs(proposed-target) < 0.5f ? target : proposed;
        next[axis] = state.precise[axis];
    }
    return next;
}

void AureliaContext::updateScroll(ImGuiID id, ImGuiWindow* window, ImVec2 next, bool horizontal,
                                  bool vertical, float step) {
    auto& state = scroll_.scrollAreas.at(id);
    for (int axis = 0; axis < 2; ++axis) {
        if (next[axis] < 0 || draggingScrollbar(*imgui_,window,axis))
            state.target[axis] = state.precise[axis] = window->Scroll[axis];
        state.target[axis] = bounded(state.target[axis],window->ScrollMax[axis]);
    }
    state.owner = window;
    state.horizontal = horizontal;
    state.vertical = vertical;
    state.step = step;
    state.lastSeen = frameSerial_;
}

const AureliaContext::ScrollAreaState& AureliaContext::currentScrollArea() const {
    requireFrame();
    auto* window = imgui_->CurrentWindow;
    const auto state = scroll_.scrollAreas.find(window->ChildId ? window->ChildId : window->ID);
    if (painting_ || state == scroll_.scrollAreas.end() || state->second.owner != window ||
        state->second.lastSeen != frameSerial_)
        throw std::logic_error("Aurelia: scroll operations need a current scroll area");
    return state->second;
}

ScrollState AureliaContext::scrollState() const {
    const auto& state = currentScrollArea();
    const auto max = state.owner->ScrollMax;
    return {state.owner->Scroll,state.target,{state.horizontal ? max.x : 0,state.vertical ? max.y : 0}};
}

void AureliaContext::scrollToPosition(ImVec2 position, bool smooth) {
    const auto& active = currentScrollArea();
    if (!std::isfinite(position.x) || !std::isfinite(position.y))
        throw std::invalid_argument("Aurelia: non-finite scroll position");
    auto& state = scroll_.scrollAreas.at(active.owner->ChildId ? active.owner->ChildId : active.owner->ID);
    const auto max = active.owner->ScrollMax;
    state.target = {state.horizontal ? bounded(position.x,max.x) : 0,
                    state.vertical ? bounded(position.y,max.y) : 0};
    if (!smooth) {
        ImGui::SetScrollX(state.target.x);
        ImGui::SetScrollY(state.target.y);
    }
}

void AureliaContext::scrollToTop(bool smooth) {
    scrollToPosition({scrollState().target.x,0},smooth);
}

void AureliaContext::scrollToBottom(bool smooth) {
    const auto state = scrollState();
    scrollToPosition({state.target.x,state.maximum.y},smooth);
}

void AureliaContext::scrollToItem(float alignment) {
    const auto& active = currentScrollArea();
    if (!(alignment >= 0 && alignment <= 1))
        throw std::invalid_argument("Aurelia: scroll item alignment must be in [0,1]");
    const auto& rect = imgui_->LastItemData.Rect;
    const auto& inner = active.owner->InnerRect;
    const auto current = active.owner->Scroll;
    scrollToPosition({
        current.x + std::lerp(rect.Min.x-inner.Min.x,rect.Max.x-inner.Max.x,alignment),
        current.y + std::lerp(rect.Min.y-inner.Min.y,rect.Max.y-inner.Max.y,alignment)
    });
}

} // namespace Aurelia
