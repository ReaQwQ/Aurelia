#include <Aurelia/context.hpp>
#include <Aurelia/Extensions/inspector.hpp>
#include <Aurelia/Renderer/draw.hpp>
#include <Aurelia/Renderer/ImGui/control_visuals.hpp>
#include <imgui_internal.h>  // v1.92.9b: logical tooltip target and inherited item flags
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cfloat>
#include <exception>
#include <charconv>
#include <memory_resource>
#include <unordered_set>

static_assert(std::string_view{IMGUI_VERSION} == "1.92.9b",
              "Aurelia requires Dear ImGui v1.92.9b");

namespace Aurelia {
namespace {
thread_local AureliaContext* activeContext = nullptr;
thread_local AureliaContext* managedContext = nullptr;
}

struct AureliaContext::FrameWidgetIds {
    std::pmr::unsynchronized_pool_resource pool;
    std::pmr::unordered_set<ImGuiID> ids{&pool};
};

struct AureliaContext::ItemSnapshot {
    ImGuiLastItemData item{};
    ImGuiWindow* window = nullptr;
    std::uint64_t frame = 0;
};

struct AureliaContext::ScopeState {
    ScopeKind kind;
    ImGuiWindow* owner;
    std::uint64_t serial;
    bool closed = false;
    Rect bounds{};
    ImU32 accent = 0;
    float rounding = 0;
    std::optional<FontRole> font;
    std::size_t first = 0, count = 0;
    ImGuiID layoutId = 0;
};

struct AureliaContext::ScopedState {
    struct Slot { Rect rect; std::uint64_t key; bool used = false; };
    std::vector<ScopeState> stack;
    std::vector<Slot> slots;
    std::vector<Layout::FlexItem> flexItems;
    std::vector<float> flexSizes;
    std::vector<Rect> flexRects;
};

bool AureliaContext::effectivelyDisabled() const {
    return (imgui_->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
}
void AureliaContext::captureInputResponse(Response& response, const Rect* logicalBounds, bool remember) {
    auto* window = imgui_->CurrentWindow;
    if (window->SkipItems) {
        if (remember && lastItem_) lastItem_->frame = 0;
        return;
    }
    const auto& item = imgui_->LastItemData;
    const auto nativeId = item.ID;
    response.focused = nativeId != 0 && imgui_->NavId == nativeId;
    response.active = nativeId != 0 && imgui_->ActiveId == nativeId;
    const bool mayBeHovered = response.focused || (item.StatusFlags & ImGuiItemStatusFlags_HoveredRect) != 0;
    const bool mayBeDeactivated = (item.StatusFlags & ImGuiItemStatusFlags_HasDeactivated) != 0 ||
                                  (nativeId != 0 && imgui_->DeactivatedItemData.ID == nativeId);
    const auto& clip = window->ClipRect;
    const bool overlaps = logicalBounds ? ImRect(logicalBounds->min,logicalBounds->max).Overlaps(clip) :
                                          (item.StatusFlags & ImGuiItemStatusFlags_Visible) != 0;
    response.visible = overlaps && clip.Min.x < clip.Max.x && clip.Min.y < clip.Max.y;
    if (remember && lastItem_) {
        if (mayBeHovered) *lastItem_ = {item,window,frameSerial_};
        else lastItem_->frame = 0;
    }
    response.hovered = mayBeHovered && ImGui::IsItemHovered();
    response.activated = response.active && imgui_->ActiveIdPreviousFrame != nativeId;
    response.deactivated = mayBeDeactivated && ImGui::IsItemDeactivated();
}

Response AureliaContext::snapshot(ImGuiID id, Rect bounds, bool remember) {
    Response response{.id=WidgetID{id}};
    captureInputResponse(response,&bounds,remember);
    return response;
}

AureliaContext* GetContext() noexcept { return activeContext; }

AureliaContext::ManagedFrame::ManagedFrame(AureliaContext& ui)
    : ui_(ui), previous_(ImGui::GetCurrentContext()), target_(ui.imgui_), nativeFrame_(-1) {
    if (!target_) throw std::logic_error("Aurelia: context is not initialized");
    if (managedContext || activeContext || target_->WithinFrameScope)
        throw std::logic_error("Aurelia: cannot start a managed frame inside an active frame");
    managedContext = &ui_;
    ImGui::SetCurrentContext(target_);
}

void AureliaContext::ManagedFrame::start() {
    if (ImGui::GetCurrentContext() != target_ || target_->WithinFrameScope)
        throw std::logic_error("Aurelia: prepare must leave the target context selected and idle");
    ImGui::NewFrame();
    nativeFrame_ = target_->FrameCount;
    ui_.beginFrame();
}

ImDrawData& AureliaContext::ManagedFrame::finish() {
    if (ImGui::GetCurrentContext() != target_ || !target_->WithinFrameScope ||
        target_->FrameCount != nativeFrame_)
        throw std::logic_error("Aurelia: managed callback changed its native frame");
    ui_.endFrame();
    ImGui::Render();
    nativeFrame_ = -1;
    auto& data = *ImGui::GetDrawData();
    if (ui_.inspector_) ui_.inspector_->finish(data);
    return data;
}

AureliaContext::ManagedFrame::~ManagedFrame() noexcept {
    if (nativeFrame_ >= 0 && target_->FrameCount == nativeFrame_) {
        ImGui::SetCurrentContext(target_);
        ui_.cancelFrame();
        if (target_->WithinFrameScope) {
            ImGui::EndFrame();
            if (ui_.svg_) ui_.discardSvgFrame_(*ui_.svg_, nativeFrame_);
        }
    }
    ImGui::SetCurrentContext(previous_);
    managedContext = nullptr;
}

void AureliaContext::setInspector(Extensions::Inspector::Capture* capture) {
    requireIdleContext();
    inspector_ = capture;
}

void AureliaContext::inspectWindow(ImGuiWindow* window, std::string_view label) const noexcept {
    inspector_->addWindow(window->ID,window->ParentWindow ? window->ParentWindow->ID : 0,{window->Pos,{window->Pos.x+window->Size.x,window->Pos.y+window->Size.y}},
                           {window->WorkRect.Min,window->WorkRect.Max},label.empty() ? std::string_view{window->Name} : label);
}

void AureliaContext::inspectItem(std::string_view label, Rect bounds, const Response& response) const noexcept {
    auto* window = imgui_->CurrentWindow;
    inspectWindow(window);
    inspector_->addItem(window->ID,window->IDStack.back(),layout_.depth(),bounds,response,label);
}

FrameInfo AureliaContext::frameInfo() const {
    requireFrame();
    const auto& io = ImGui::GetIO();
    return {io.DisplaySize,io.DisplayFramebufferScale,io.DeltaTime,io.Framerate,
            ImGui::GetTime(),ImGui::GetFrameCount()};
}

WindowInfo AureliaContext::currentWindow() const {
    requireFrame();
    return {ImGui::GetWindowPos(),ImGui::GetWindowSize(),ImGui::GetCursorScreenPos(),
            ImGui::GetContentRegionAvail()};
}

ImVec2 AureliaContext::mousePosition() const { requireFrame(); return ImGui::GetMousePos(); }
ImVec2 AureliaContext::mouseDelta() const { requireFrame(); return ImGui::GetIO().MouseDelta; }
bool AureliaContext::mouseDown(ImGuiMouseButton button) const {
    requireFrame();
    if (button < 0 || button >= ImGuiMouseButton_COUNT) throw std::invalid_argument("Aurelia: invalid mouse button");
    return ImGui::IsMouseDown(button);
}
bool AureliaContext::mousePressed(ImGuiMouseButton button) const {
    requireFrame();
    if (button < 0 || button >= ImGuiMouseButton_COUNT) throw std::invalid_argument("Aurelia: invalid mouse button");
    return ImGui::IsMouseClicked(button);
}
bool AureliaContext::keyDown(ImGuiKey key) const {
    requireFrame();
    if (key < ImGuiKey_NamedKey_BEGIN || key >= ImGuiKey_NamedKey_END)
        throw std::invalid_argument("Aurelia: invalid key");
    return ImGui::IsKeyDown(key);
}

DrawView AureliaContext::background() const {
    requireFrame();
    return DrawView(*this,*ImGui::GetBackgroundDrawList(),nullptr);
}
DrawView AureliaContext::foreground() const {
    requireFrame();
    return DrawView(*this,*ImGui::GetForegroundDrawList(),nullptr);
}
DrawView AureliaContext::draw() const {
    requireFrame();
    return DrawView(*this,*ImGui::GetWindowDrawList(),imgui_->CurrentWindow);
}

DrawView::DrawView(const AureliaContext& ui, ImDrawList& list, ImGuiWindow* window)
    : context_(&ui), lifetime_(ui.lifetime_), list_(&list), window_(window), frame_(ui.frameSerial_),
      beginCount_(window ? window->BeginCount : 0), nativeFrame_(ui.imgui_->FrameCount) {}

ImDrawList& DrawView::native() const {
    if (lifetime_.expired() || !context_->isCurrentFrame(frame_) ||
        !context_->imgui_->WithinFrameScope || context_->imgui_->FrameCount != nativeFrame_ ||
        (window_ && (context_->imgui_->CurrentWindow != window_ || window_->BeginCount != beginCount_)))
        throw std::logic_error("Aurelia: draw view is outside its originating frame or window");
    return *list_;
}

void DrawView::line(ImVec2 start, ImVec2 end, ImU32 color, float thickness) const {
    if (!std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(end.x) || !std::isfinite(end.y))
        throw std::invalid_argument("Aurelia: invalid line endpoints");
    detail::validate(thickness,"Aurelia: invalid line thickness",false);
    native().AddLine(start,end,color,thickness);
}
void DrawView::rect(Rect bounds, ImU32 color, float rounding, float thickness) const {
    DrawTo<Shape::Rect | ShapeModifier::Round>(native(),bounds,Stroke{thickness,color},Rounded{rounding});
}
void DrawView::filledRect(Rect bounds, ImU32 color, float rounding) const {
    DrawTo<Shape::FilledRect | ShapeModifier::Round>(native(),bounds,Fill{color},Rounded{rounding});
}
void DrawView::text(ImVec2 position, std::string_view text, ImU32 color) const {
    DrawTo<Shape::Text>(native(),TextGeometry{position,text},Fill{color});
}

void AureliaContext::validateWidgetKey(const char* key) const {
    if (painting_) throw std::logic_error("Aurelia: renderer cannot register another Aurelia widget");
    if (!key || !*key) throw std::invalid_argument("Aurelia: widget needs a nonempty key");
}

void AureliaContext::insertWidgetId(ImGuiID id) {
    if (!frameWidgetIds_) frameWidgetIds_ = std::make_unique<FrameWidgetIds>();
    if (!frameWidgetIds_->ids.insert(id).second)
        throw std::logic_error("Aurelia: duplicate widget ID in the same frame/scope");
}

ImGuiID AureliaContext::claimWidgetId(const char* key) {
    validateWidgetKey(key);
    ImGui::PushID(this);
    const ImGuiID id = ImGui::GetID(key);
    ImGui::PopID();
    insertWidgetId(id);
    return id;
}

AureliaContext::InputResult AureliaContext::registerInput(
    const char* key, Rect hitBounds, bool interactive, bool disabled, bool stockFocus) {
    detail::validateRect(hitBounds);
    validateWidgetKey(key);
    const bool needsItem = interactive && hitBounds.width() != 0.0f && hitBounds.height() != 0.0f;
    if (needsItem && !lastItem_) lastItem_ = std::make_unique<ItemSnapshot>();

    // Reject duplicate IDs before registering input.
    ImGui::PushID(this);
    struct PopId { ~PopId() { ImGui::PopID(); } } popId;
    const ImGuiID rawId = ImGui::GetID(key);
    insertWidgetId(rawId);
    InputResult result{};
    result.response.id = WidgetID{rawId};
    result.disabled = disabled || effectivelyDisabled();
    if (!needsItem) {
        result.response.visible = ImGui::IsRectVisible(hitBounds.min,hitBounds.max);
        if (lastItem_) lastItem_->frame = 0;
        return result;
    }
    {
        ImGui::SetCursorScreenPos(hitBounds.min);
        // Disabled keeps an ImGui item for layout/accessibility but cannot activate.
        if (disabled) ImGui::BeginDisabled();
        // Native navigation stays intact. Stock painters supply the cursor
        // themselves, while custom painters retain the native highlight.
        const bool hideNative = stockFocus && imgui_->NavId == rawId;
        if (hideNative) ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0,0,0,0));
        result.pressed = ImGui::InvisibleButton(key, hitBounds.size(), ImGuiButtonFlags_EnableNav);
        if (hideNative) ImGui::PopStyleColor();
        captureInputResponse(result.response,nullptr,true);
        if (result.disabled) {
            result.pressed = false;
            result.response.hovered = result.response.active = result.response.focused = false;
            result.response.activated = false;
        }
        if (disabled) ImGui::EndDisabled();
    }
    // Interactive{false} intentionally makes no ImGui item. No ghost hover,
    // focus, click, or input blocking; only deterministic ID + draw are kept.
    return result;
}

Widget AureliaContext::registerDrawWidget(const char* key, Rect bounds, Rect hitBounds,
                                          bool interactive, bool disabled) {
    requireFrame();
    detail::validateRect(bounds);
    // Validate before claiming the ID so callers can retry.
    detail::validateRect(hitBounds);
    if (hitBounds.width() <= 0.0f || hitBounds.height() <= 0.0f)
        throw std::invalid_argument("Aurelia: empty hit area");
    const auto input = registerInput(key, hitBounds, interactive, disabled);
    Widget result{};
    result.id = WidgetID{input.response.id.value};
    result.bounds = bounds;
    result.hitBounds = hitBounds;
    result.isInteractive = interactive;
    result.isDisabled = input.disabled;
    result.response = input.response;
    result.isVisible = ImGui::IsRectVisible(bounds.min,bounds.max);
    result.response.visible = result.isVisible;
    result.response.clicked = input.pressed;
    result.isPressed = input.pressed;
    result.isHovered = input.response.hovered;
    result.isHeld = input.response.active;
    result.isFocused = input.response.focused;
    if (inspector_) inspectItem(key,bounds,result.response);
    return result;
}

ImDrawList& AureliaContext::drawList() const {
    requireFrame();
    return *ImGui::GetWindowDrawList();
}


AureliaContext::AureliaContext() = default;

AureliaContext::AureliaContext(ImGuiContext* imgui) {
    if (!imgui) throw std::invalid_argument("Aurelia: an existing ImGuiContext is required");
    initialize(imgui);
}

AureliaContext::~AureliaContext() noexcept {
    shutdown();
    if (activeContext == this) activeContext = nullptr;
    lifetime_.reset();
}

void AureliaContext::initialize(ImGuiContext* imgui) {
    if (imgui_) throw std::logic_error("Aurelia: context already initialized");
    if (!lifetime_) lifetime_ = std::make_shared<int>(0);
    if (imgui) {
        imgui_ = imgui;
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    try {
        imgui_ = ImGui::CreateContext();
    } catch (...) {
        // ImGui selects a newly constructed context before initializing it.
        auto* partial = ImGui::GetCurrentContext();
        if (partial && partial != previous) ImGui::DestroyContext(partial);
        ImGui::SetCurrentContext(previous);
        throw;
    }
    ImGui::SetCurrentContext(previous);
    ownsImGui_ = true;
}

void AureliaContext::shutdown() noexcept {
    if (!imgui_ || painting_ || managedContext == this) return;
    auto* previous = ImGui::GetCurrentContext();
    if (frameActive_) {
        ImGui::SetCurrentContext(imgui_);
        cancelFrame();
        ImGui::SetCurrentContext(previous);
        if (frameActive_) return;
    }
    fonts_.clear();
    svg_.reset();
    inspector_ = nullptr;
    layout_.clear();
    windows_.windowDragStates.clear();
    windows_.windowVisibility.clear();
    windows_.windowGeometryOptOut.clear();
    windows_.windowLabel.clear();
    windows_.cornerResize = {};
    scroll_.panelScrollStates.clear();
    scroll_.scrollAreas.clear();
    editing_.numericEdits.clear();
    frameWidgetIds_.reset();
    lastItem_.reset();
    editing_.selectScratch.clear();
    std::vector<char>{}.swap(editing_.textScratch);
    editing_.activeSelect = 0;
    editing_.selectFrame = 0;
    scoped_.reset();
    scopedFont_.reset();
    rootLayout_ = false;
    lifetime_.reset();
    editing_.dragEdit = {};
    editing_.capturingKeybind = editing_.rangeActiveId = editing_.rangeKeyboardId = 0;
    editing_.keybindSeenThisFrame = false;
    editing_.rangeActiveHandle = Controls::Handle::Low;
    animations_.clear();
    popupMotions_.clear();
    notifications_.clear();
    if (ownsImGui_) {
        ImGui::DestroyContext(imgui_);
        if (previous != imgui_) ImGui::SetCurrentContext(previous);
    }
    imgui_ = nullptr;
    ownsImGui_ = false;
}

AureliaContext::FrameScope::FrameScope(AureliaContext& context) : context_(context), lifetime_(context.lifetime_) {
    context_.beginFrame();
    frame_ = context_.frameSerial_;
}

AureliaContext::FrameScope::~FrameScope() noexcept {
    if (!lifetime_.expired() && context_.isCurrentFrame(frame_)) context_.cancelFrame();
}

AureliaContext::WindowScope::WindowScope(AureliaContext& context, const char* id,
                                        const WindowOptions& options)
    : context_(context), lifetime_(context.lifetime_), frame_(context.frameSerial_), visible_(context.beginWindow(id, options)), serial_(context.windowSerial_) {}

AureliaContext::WindowScope::WindowScope(AureliaContext& context, const AppWindowOptions& options,
                                        const char* title)
    : context_(context), lifetime_(context.lifetime_), frame_(context.frameSerial_),
      visible_(context.beginAppWindow(title,options)),
      serial_(context.windowOpen_ ? context.windowSerial_ : 0) {}

AureliaContext::WindowScope::~WindowScope() noexcept {
    if (!lifetime_.expired() && !context_.painting_ && context_.isCurrentFrame(frame_) &&
        context_.windowOpen_ && context_.windowSerial_ == serial_ && context_.scroll_.panelScrollFrames.empty() &&
        context_.windowOwner_ == context_.imgui_->CurrentWindow) {
        context_.unwindWindowScopes();
        context_.endWindow();
    }
}

AureliaContext::PanelScope::PanelScope(AureliaContext& context, const char* id,
                                      ImVec2 size, ScrollbarOptions scrollbar)
    : context_(context), lifetime_(context.lifetime_), frame_(context.frameSerial_),
      visible_(context.beginPanel(id, size, scrollbar)),
      serial_(context.scroll_.panelScrollFrames.back().serial), depth_(context.layout_.depth()) {}

AureliaContext::PanelScope::PanelScope(AureliaContext& context, const ScrollAreaOptions& options, const char* id)
    : context_(context), lifetime_(context.lifetime_), frame_(context.frameSerial_),
      visible_(context.beginScrollArea(id,options)),
      serial_(context.scroll_.panelScrollFrames.back().serial), depth_(context.layout_.depth()) {}

AureliaContext::PanelScope::~PanelScope() noexcept {
    if (!open_ || lifetime_.expired() || context_.painting_ || !context_.isCurrentFrame(frame_) || (context_.layout_.depth() != depth_ || context_.scroll_.panelScrollFrames.empty() || context_.scroll_.panelScrollFrames.back().serial != serial_ ||
        context_.scroll_.panelScrollFrames.back().owner != context_.imgui_->CurrentWindow)) return;
    if (std::uncaught_exceptions()) {
        context_.closePanel();
        return;
    }
    // endPanel closes both stacks even when evaluating the scrollbar fails.
    try { finish(); } catch (...) {}
}

void AureliaContext::PanelScope::finish() {
    if (!open_) return;
    if (lifetime_.expired()) throw std::logic_error("Aurelia: panel context ended");
    if (context_.painting_) throw std::logic_error("Aurelia: renderers cannot finish panels");
    if (!context_.isCurrentFrame(frame_) || (context_.layout_.depth() != depth_ || context_.scroll_.panelScrollFrames.empty() || context_.scroll_.panelScrollFrames.back().serial != serial_ ||
        context_.scroll_.panelScrollFrames.back().owner != context_.imgui_->CurrentWindow))
        throw std::logic_error("Aurelia: panel scopes must finish in reverse order in their own frame");
    if (context_.scroll_.panelScrollFrames.back().scrollArea) context_.closePanel();
    else context_.endPanel();
    open_ = false;
}

bool AureliaContext::isCurrentFrame(std::uint64_t frame) const noexcept {
    return frameActive_ && frame == frameSerial_ && ImGui::GetCurrentContext() == imgui_;
}

void AureliaContext::requireFrame() const {
    if (!frameActive_) throw std::logic_error("Aurelia: call beginFrame() first");
    if (ImGui::GetCurrentContext() != imgui_)
        throw std::logic_error("Aurelia: current ImGuiContext does not match");
}

void AureliaContext::requirePanel() {
    requireFrame();
    if (layout_.depth() != 0) return;
    if (!windowOpen_) throw std::logic_error("Aurelia: widget needs an open window or panel");
    const auto pos = ImGui::GetCursorScreenPos();
    auto size = ImGui::GetContentRegionAvail();
    if (autoWindowWidth_) size.x = autoWindowWidthLimit_;
    const Rect bounds{pos,{pos.x+(std::max)(size.x,0.0f),pos.y+(std::max)(size.y,0.0f)}};
    const float spacing = theme_.metrics.itemSpacing*scale_;
    if (autoWindowWidth_) layout_.pushIntrinsic(bounds,spacing,320*scale_);
    else layout_.push(bounds,{},spacing);
    rootLayout_ = true;
}

bool AureliaContext::inputDiffersFromOriginal(std::string_view value) const {
    const auto* edit = ImGui::GetInputTextState(ImGui::GetItemID());
    return !edit || edit->TextToRevertTo.empty() || value != edit->TextToRevertTo.Data;
}
Rect AureliaContext::layoutArea() { requirePanel(); return layout_.area(); }

void AureliaContext::prepareItem() {
    if (!lastItem_) lastItem_ = std::make_unique<ItemSnapshot>();
}


AureliaContext::Scope::Scope(AureliaContext& context, std::uint64_t serial, bool visible)
    : context_(&context), lifetime_(context.lifetime_), serial_(serial), visible_(visible) {}
AureliaContext::Scope::Scope(Scope&& other) noexcept
    : context_(std::exchange(other.context_,nullptr)), lifetime_(std::move(other.lifetime_)),
      serial_(other.serial_), visible_(std::exchange(other.visible_,false)) {}
AureliaContext::Scope::~Scope() noexcept {
    if (context_ && !lifetime_.expired()) context_->finishScope(serial_);
}

AureliaContext::ScopeState& AureliaContext::openScope(ScopeKind kind,std::string_view key) {
    requireFrame();
    if (painting_) throw std::logic_error("Aurelia: renderer cannot open a scope");
    if (!scoped_) scoped_ = std::make_unique<ScopedState>();
    auto& entry = scoped_->stack.emplace_back(ScopeState{kind,imgui_->CurrentWindow,++scopeSerial_});
    if (kind == ScopeKind::Slots) {
        if (!key.empty()) entry.layoutId = ImGui::GetID(key.data(),key.data()+key.size());
        else {
            ImGui::PushID(static_cast<int>(slotSequence_++));
            entry.layoutId = ImGui::GetID("##aurelia_slots");
            ImGui::PopID();
        }
    }
    return entry;
}

void AureliaContext::finishScope(std::uint64_t serial) noexcept {
    if (!scoped_ || scoped_->stack.empty() || painting_ || !frameActive_ ||
        ImGui::GetCurrentContext() != imgui_) return;
    auto& stack = scoped_->stack;
    if (stack.back().serial == serial) stack.back().closed = true;
    else {
        for (auto& entry : stack)
            if (entry.serial == serial) { entry.closed = true; break; }
    }
    while (!stack.empty() && stack.back().closed && stack.back().owner == imgui_->CurrentWindow) {
        const auto entry = stack.back();
        stack.pop_back();
        switch (entry.kind) {
        case ScopeKind::Id: ImGui::PopID(); break;
        case ScopeKind::Disabled: ImGui::EndDisabled(); break;
        case ScopeKind::Style:
            theme_.colors.accent = entry.accent;
            theme_.metrics.rounding = entry.rounding;
            break;
        case ScopeKind::Font: ImGui::PopFont(); scopedFont_ = entry.font; break;
        case ScopeKind::Clip: ImGui::PopClipRect(); break;
        case ScopeKind::DrawClip: ImGui::GetWindowDrawList()->PopClipRect(); break;
        case ScopeKind::DragRegion: finishDragRegion(); break;
        case ScopeKind::Flow: {
            const auto used = layout_.usedSize();
            layout_.pop();
            layout_.extendLast(used.y);
            ImGui::SetCursorScreenPos(entry.bounds.min);
            ImGui::Dummy(used);
            ImGui::EndGroup();
            break;
        }
        case ScopeKind::Slots:
            scoped_->slots.resize(entry.first);
            ImGui::PopClipRect();
            ImGui::SetCursorScreenPos(entry.bounds.min);
            ImGui::Dummy(entry.bounds.size());
            ImGui::EndGroup();
            break;
        case ScopeKind::Cell:
            layout_.pop();
            ImGui::PopClipRect();
            ImGui::PopID();
            ImGui::SetCursorScreenPos(entry.bounds.min);
            ImGui::Dummy(entry.bounds.size());
            ImGui::EndGroup();
            break;
        }
    }
}
void AureliaContext::unwindWindowScopes() noexcept {
    while (scoped_ && !scoped_->stack.empty() && scoped_->stack.back().owner == imgui_->CurrentWindow)
        finishScope(scoped_->stack.back().serial);
}

AureliaContext::Scope AureliaContext::id(std::string_view value) {
    if (value.empty()) throw std::invalid_argument("Aurelia: scoped ID cannot be empty");
    const auto serial = openScope(ScopeKind::Id).serial;
    ImGui::PushID(value.data(),value.data()+value.size());
    return Scope(*this,serial,true);
}

AureliaContext::Scope AureliaContext::dragRegion(std::string_view key) {
    requireFrame();
    if (!appWindowFont_ || imgui_->CurrentWindow != windowOwner_)
        throw std::logic_error("Aurelia: dragRegion needs the app window's root content");
    if (key.empty()) throw std::invalid_argument("Aurelia: dragRegion needs a nonempty ID");
    const auto serial = openScope(ScopeKind::DragRegion).serial;
    ImGui::PushID(key.data(),key.data()+key.size());
    ImGui::BeginGroup();
    return Scope(*this,serial,true);
}

void AureliaContext::finishDragRegion() noexcept {
    ImGui::EndGroup();
    ImGui::PopID();
    auto& g = *imgui_;
    auto* window = windowOwner_;
    if (std::uncaught_exceptions() || !appWindowMovable_ || g.ActiveId || g.HoveredId || g.HoveredIdIsDisabled ||
        !ImGui::IsWindowHovered() || !ImGui::IsItemHovered()) return;
#if AURELIA_IMGUI_DOCKING
    if (window->DockIsActive) return;
#endif
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left,ImGuiInputFlags_None,ImGuiKeyOwner_NoOwner)) {
        const auto flags = window->Flags;
        window->Flags &= ~ImGuiWindowFlags_NoMove;
        ImGui::StartMouseMovingWindow(window);
        window->Flags = flags;
    }
}
AureliaContext::Scope AureliaContext::id(std::uint64_t value) {
    char key[19] = {'#','u',':'};
    const auto end = std::to_chars(key+3,key+sizeof(key),value,16).ptr;
    return id(std::string_view(key,end));
}
AureliaContext::Scope AureliaContext::disabled(bool value) {
    const auto serial = openScope(ScopeKind::Disabled).serial;
    ImGui::BeginDisabled(value);
    return Scope(*this,serial,true);
}
AureliaContext::Scope AureliaContext::style(StyleOptions options) {
    if (options.rounding && (!std::isfinite(*options.rounding*scale_) || *options.rounding < 0))
        throw std::invalid_argument("Aurelia: invalid scoped rounding");
    auto& entry = openScope(ScopeKind::Style);
    entry.accent = theme_.colors.accent;
    entry.rounding = theme_.metrics.rounding;
    theme_.colors.accent = options.accent.value_or(entry.accent);
    theme_.metrics.rounding = options.rounding.value_or(entry.rounding);
    return Scope(*this,entry.serial,true);
}
AureliaContext::Scope AureliaContext::font(FontRole role) {
    if (role >= FontRole::Count) throw std::invalid_argument("Aurelia: invalid font role");
    auto& entry = openScope(ScopeKind::Font);
    entry.font = scopedFont_;
    scopedFont_ = role;
    ImGui::PushFont(fonts_.get(role),theme_.typography.size(role));
    return Scope(*this,entry.serial,true);
}
AureliaContext::Scope AureliaContext::clip(Rect bounds,bool input) {
    detail::validateRect(bounds);
    const auto serial = openScope(input ? ScopeKind::Clip : ScopeKind::DrawClip).serial;
    if (input) ImGui::PushClipRect(bounds.min,bounds.max,true);
    else ImGui::GetWindowDrawList()->PushClipRect(bounds.min,bounds.max,true);
    return Scope(*this,serial,true);
}

AureliaContext::Scope AureliaContext::flow(FlowOptions options,bool horizontal) {
    requirePanel();
    if (!std::isfinite(options.gap*scale_) || options.gap < 0 ||
        !std::isfinite(options.height*scale_) || options.height < 0 ||
        !std::isfinite(options.padding.x*scale_) || options.padding.x < 0 ||
        !std::isfinite(options.padding.y*scale_) || options.padding.y < 0)
        throw std::invalid_argument("Aurelia: invalid flow layout options");
    if (!horizontal && !options.columns.empty())
        throw std::invalid_argument("Aurelia: columns belong to a row");
    const auto space = layout_.remainingHeight();
    if (options.columns.empty()) {
        auto& entry = openScope(ScopeKind::Flow);
        try {
            entry.bounds = layout_.allocate(0);
            entry.bounds.max.y += options.height > 0 ? options.height*scale_ : space;
            layout_.push(entry.bounds,{options.padding.x*scale_,options.padding.y*scale_},
                         options.gap*scale_,horizontal,128*scale_);
        } catch (...) { scoped_->stack.pop_back(); throw; }
        ImGui::BeginGroup();
        return Scope(*this,entry.serial,true);
    }
    if (options.columns.size() > 4096) throw std::invalid_argument("Aurelia: too many row slots");
    if (!scoped_) scoped_ = std::make_unique<ScopedState>();
    auto& items = scoped_->flexItems;
    items.clear();
    items.reserve(options.columns.size());
    for (const auto size : options.columns) {
        if (size.mode == Size::Mode::Fixed && std::isfinite(size.value*scale_) && size.value >= 0)
            items.push_back({.basis=size.value*scale_});
        else if (size.mode == Size::Mode::Fill && std::isfinite(size.value) && size.value > 0)
            items.push_back({.grow=size.value});
        else throw std::invalid_argument("Aurelia: row slots require Fixed or weighted Fill");
    }
    const float height = options.height > 0 ? options.height*scale_ : theme_.metrics.buttonHeight*scale_;
    auto& entry = openScope(ScopeKind::Slots,options.key);
    entry.first = scoped_->slots.size();
    try {
        entry.bounds = layout_.allocate(height);
        auto& rects = scoped_->flexRects;
        Layout::detail::flexInto(entry.bounds,items,{Layout::Axis::Row,options.gap*scale_,
            {options.padding.x*scale_,options.padding.y*scale_},Layout::Align::Stretch},scoped_->flexSizes,rects);
        scoped_->slots.reserve(entry.first+rects.size());
        for (const auto& rect : rects) scoped_->slots.push_back({rect,scoped_->slots.size()-entry.first+1});
        entry.count = rects.size();
    } catch (...) {
        scoped_->slots.resize(entry.first);
        scoped_->stack.pop_back();
        throw;
    }
    ImGui::BeginGroup();
    ImGui::PushClipRect(entry.bounds.min,entry.bounds.max,true);
    return Scope(*this,entry.serial,true);
}
AureliaContext::Scope AureliaContext::row(FlowOptions options) { return flow(options,true); }
AureliaContext::Scope AureliaContext::column(FlowOptions options) { return flow(options,false); }

AureliaContext::Scope AureliaContext::grid(SlotGridOptions options) {
    requirePanel();
    if (options.columns == 0 || options.rows == 0 || options.columns > 4096/options.rows ||
        !std::isfinite(options.rowHeight*scale_) || options.rowHeight < 0 ||
        !std::isfinite(options.gap*scale_) || options.gap < 0 ||
        !std::isfinite(options.padding.x*scale_) || options.padding.x < 0 ||
        !std::isfinite(options.padding.y*scale_) || options.padding.y < 0)
        throw std::invalid_argument("Aurelia: invalid grid options");
    const auto count = options.columns*options.rows;
    const float height = (options.rows*options.rowHeight+(options.rows-1)*options.gap+2*options.padding.y)*scale_;
    if (!scoped_) scoped_ = std::make_unique<ScopedState>();
    auto& items = scoped_->flexItems;
    items.assign(options.columns,Layout::FlexItem{.grow=1.0f});
    auto& entry = openScope(ScopeKind::Slots,options.key);
    entry.first = scoped_->slots.size();
    try {
        entry.bounds = layout_.allocate(height);
        const float rowHeight = options.rowHeight*scale_;
        const float paddingY = options.padding.y*scale_;
        const float spacing = options.gap*scale_;
        auto track = entry.bounds;
        track.min.y += paddingY;
        track.max.y = track.min.y + rowHeight;
        auto& rects = scoped_->flexRects;
        Layout::detail::flexInto(track,items,{Layout::Axis::Row,spacing,
            {options.padding.x*scale_,0},Layout::Align::Stretch},scoped_->flexSizes,rects);
        scoped_->slots.reserve(entry.first+count);
        for (std::size_t row = 0; row < options.rows; ++row) {
            const float offset = row*(rowHeight+spacing);
            for (auto rect : rects) {
                rect.min.y += offset;
                rect.max.y += offset;
                scoped_->slots.push_back({rect,scoped_->slots.size()-entry.first+1});
            }
        }
        entry.count = count;
    } catch (...) {
        scoped_->slots.resize(entry.first);
        scoped_->stack.pop_back();
        throw;
    }
    ImGui::BeginGroup();
    ImGui::PushClipRect(entry.bounds.min,entry.bounds.max,true);
    return Scope(*this,entry.serial,true);
}

AureliaContext::Scope AureliaContext::measured(const Layout::TreeResult& result) {
    requirePanel();
    for (const auto& node : result.nodes) detail::validateRect(node.rect);
    char key[32]{'m',':'};
    const auto end = std::to_chars(key+2,key+sizeof(key),result.nodes.empty() ? 0 : result.nodes.front().id,16).ptr;
    auto& entry = openScope(ScopeKind::Slots,std::string_view(key,end));
    entry.first = scoped_->slots.size();
    try {
        entry.bounds = layout_.allocate(result.contentSize.y);
        scoped_->slots.reserve(entry.first+result.nodes.size());
        for (const auto& node : result.nodes)
            if (node.leaf) scoped_->slots.push_back({node.rect,node.id});
        entry.count = scoped_->slots.size()-entry.first;
    } catch (...) {
        scoped_->slots.resize(entry.first);
        scoped_->stack.pop_back();
        throw;
    }
    ImGui::BeginGroup();
    ImGui::PushClipRect(entry.bounds.min,entry.bounds.max,true);
    return Scope(*this,entry.serial,true);
}

AureliaContext::Scope AureliaContext::cell(std::size_t index) {
    requireFrame();
    if (!scoped_) throw std::logic_error("Aurelia: cell requires a slot layout");
    auto parent = std::find_if(scoped_->stack.rbegin(),scoped_->stack.rend(),[](const auto& e) {
        return e.kind == ScopeKind::Slots || e.kind == ScopeKind::Cell || e.kind == ScopeKind::Flow;
    });
    if (parent == scoped_->stack.rend() || parent->kind != ScopeKind::Slots ||
        parent->owner != imgui_->CurrentWindow)
        throw std::logic_error("Aurelia: cell requires a slot layout");
    if (index >= parent->count) throw std::out_of_range("Aurelia: cell index");
    auto& slot = scoped_->slots[parent->first+index];
    if (slot.used) throw std::logic_error("Aurelia: cell already used");
    const auto layoutId = parent->layoutId;
    auto& entry = openScope(ScopeKind::Cell);
    entry.bounds = slot.rect;
    try { layout_.push(slot.rect,{},theme_.metrics.itemSpacing*scale_); }
    catch (...) { scoped_->stack.pop_back(); throw; }
    slot.used = true;
    ImGui::BeginGroup();
    char key[40];
    auto end = std::to_chars(key,key+sizeof(key),layoutId,16).ptr;
    *end++ = ':';
    end = std::to_chars(end,key+sizeof(key),slot.key,16).ptr;
    ImGui::PushID(key,end);
    ImGui::PushClipRect(slot.rect.min,slot.rect.max,true);
    ImGui::SetCursorScreenPos(slot.rect.min);
    return Scope(*this,entry.serial,slot.rect.width() > 0 && slot.rect.height() > 0 &&
                 ImGui::IsRectVisible(slot.rect.min,slot.rect.max));
}

PaintContext AureliaContext::paintContext() const {
    return PaintContext{*ImGui::GetWindowDrawList(), theme_, fonts_, scale_};
}

void AureliaContext::beginFrame() {
    if (!imgui_) throw std::logic_error("Aurelia: context is not initialized");
    if (frameActive_) throw std::logic_error("Aurelia: beginFrame() called twice");
    if (ImGui::GetCurrentContext() != imgui_)
        throw std::logic_error("Aurelia: current ImGuiContext does not match");
    if (layout_.depth() != 0 || !scroll_.panelScrollFrames.empty())
        throw std::logic_error("Aurelia: unbalanced panels from prior frame");
    if (windowOpen_) throw std::logic_error("Aurelia: unbalanced Window from prior frame");
    if (activeContext) throw std::logic_error("Aurelia: another context is already active");
    // Validate dt before marking a frame active, so errors are recoverable.
    const float delta = ImGui::GetIO().DeltaTime;
    if (!std::isfinite(delta) || delta < 0) throw std::invalid_argument("Aurelia: invalid frame delta");
    const float motionDelta = (std::min)(delta,0.1f) * theme_.motion.speed;
    animations_.beginFrame(motionDelta);
    popupMotions_.beginFrame(motionDelta);
    notifications_.tick(ImGui::GetIO().DeltaTime);
    if (frameWidgetIds_) frameWidgetIds_->ids.clear();
    if (editing_.dragEdit.seen != frameSerial_) editing_.dragEdit = {};
    if (editing_.selectFrame != frameSerial_) editing_.activeSelect = 0;
    ++frameSerial_;
    routeScrollWheel();
    slotSequence_ = 0;
    if (frameSerial_ % 240 == 0) {
        const auto expired = [this](const auto& entry) {
            return frameSerial_ - entry.second.lastSeen > 180;
        };
        std::erase_if(scroll_.panelScrollStates, expired);
        std::erase_if(editing_.numericEdits, expired);
        std::erase_if(windows_.windowDragStates, expired);
        std::erase_if(scroll_.scrollAreas,[this](const auto& entry) {
            return frameSerial_ - entry.second.lastSeen > 180;
        });
    }
    editing_.keybindSeenThisFrame = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) editing_.rangeActiveId = 0;
    activeContext = this;
    frameActive_ = true;
    if (inspector_) inspector_->begin(ImGui::GetFrameCount());
}

void AureliaContext::endFrame() {
    if (painting_) throw std::logic_error("Aurelia: renderers cannot end a frame");
    requireFrame();
    if (layout_.depth() != 0 || !scroll_.panelScrollFrames.empty())
        throw std::logic_error("Aurelia: missing endPanel() call");
    if (windowOpen_) throw std::logic_error("Aurelia: missing endWindow() call");
    if (windows_.dockSpaceOpen) throw std::logic_error("Aurelia: unclosed dockSpace scope");
    if (scoped_ && !scoped_->stack.empty()) throw std::logic_error("Aurelia: unclosed scope");
    if (!editing_.keybindSeenThisFrame) editing_.capturingKeybind = 0;
    if (inspector_) inspector_->end(animations_);
    frameActive_ = false;
    activeContext = nullptr;
}

void AureliaContext::cancelFrame() noexcept {
    if (painting_ || !frameActive_ || ImGui::GetCurrentContext() != imgui_) return;
    while (!scroll_.panelScrollFrames.empty()) {
        if (scroll_.panelScrollFrames.back().owner != imgui_->CurrentWindow) return;
        closePanel();
    }
    if (windowOpen_ && windowOwner_ != imgui_->CurrentWindow) return;
    unwindWindowScopes();
    if (windowOpen_) endWindow();
    windows_.dockSpaceOpen = false;
    windows_.dockRegion = 0;
    if (!editing_.keybindSeenThisFrame) editing_.capturingKeybind = 0;
    if (inspector_) inspector_->end(animations_);
    frameActive_ = false;
    activeContext = nullptr;
}

namespace {
bool specified(ImVec2 size) { return size.x != 0 || size.y != 0; }
} // namespace

bool AureliaContext::beginWindow(const char* id, const WindowOptions& requested) {
    if (painting_) throw std::logic_error("Aurelia: renderers cannot change window or panel scopes");
    requireFrame();
    if (windowOpen_ || layout_.depth() != 0)
        throw std::logic_error("Aurelia: nested Window or panel still open");
    if (!id || !*id) throw std::invalid_argument("Aurelia Window: missing ID");
    auto options = requested;
    const bool sized = specified(options.size) || options.width || options.height ||
                       specified(options.minSize) || specified(options.maxSize);
    const bool autoWidth = options.width && options.width->mode == Size::Mode::Content;
    const bool autoHeight = options.height && options.height->mode == Size::Mode::Content;
    ImVec2 minSize = options.minSize;
    ImVec2 maxSize = options.maxSize;
    if (sized) {
        auto* viewport = ImGui::GetMainViewport();
        const auto resolve = [](std::optional<Size> axis, float fixed, float available, float fallback) {
            if (!std::isfinite(fixed) || fixed < 0)
                throw std::invalid_argument("Aurelia: invalid window size");
            if (!axis) return fixed > 0 ? fixed : fallback;
            switch (axis->mode) {
            case Size::Mode::Fixed:
                if (std::isfinite(axis->value) && axis->value > 0) return axis->value;
                break;
            case Size::Mode::Content: return fixed > 0 ? fixed : fallback;
            case Size::Mode::Fill: return available;
            }
            throw std::invalid_argument("Aurelia: invalid window size axis");
        };
        const auto limit = [](float value,float lo,float hi) {
            if (!std::isfinite(lo) || lo < 0 || !std::isfinite(hi) || hi < 0 ||
                (hi > 0 && hi < lo))
                throw std::invalid_argument("Aurelia: invalid window size limits");
            return (std::clamp)(value,lo,hi > 0 ? hi : FLT_MAX);
        };
        const ImVec2 work = viewport->WorkSize;
        const ImVec2 size{
            limit(resolve(options.width,options.size.x,work.x,480),minSize.x,maxSize.x),
            limit(resolve(options.height,options.size.y,work.y,320),minSize.y,maxSize.y)
        };
        const auto legacy = options.bounds.size();
        const bool positioned = legacy.x > 0 && legacy.y > 0;
        const ImVec2 pos = positioned ? options.bounds.min : viewport->WorkPos;
        options.bounds = {pos,{pos.x+size.x,pos.y+size.y}};
        if (options.title.empty()) options.title = visibleLabel(id);
        if (options.resizable) {
            if (minSize.x > 0) options.minimumSize.x = minSize.x/scale_;
            if (minSize.y > 0) options.minimumSize.y = minSize.y/scale_;
            options.minimumSize.x = (std::min)(options.minimumSize.x,size.x/scale_);
            options.minimumSize.y = (std::min)(options.minimumSize.y,size.y/scale_);
        }
    }

    detail::validateRect(options.bounds);
    if (!std::isfinite(options.bounds.width()) || !std::isfinite(options.bounds.height()) ||
        options.bounds.width() <= 0 || options.bounds.height() <= 0 ||
        !std::isfinite(options.appearance.rounding) || options.appearance.rounding < 0)
        throw std::invalid_argument("Aurelia Window: invalid size or rounding");

    ImVec2 size = options.bounds.size();
    const float padding = 14.0f * scale_;
    const float headerHeight = options.dragHandleHeight * scale_;
    if ((options.draggable || options.open) && (!std::isfinite(headerHeight) ||
        options.dragHandleHeight < 22.0f || headerHeight + 2.0f * padding >= size.y ||
        size.x <= 2.0f * padding))
        throw std::invalid_argument("Aurelia Window: drag handle does not fit inside window");

    // Validate before Begin so an exception can't unbalance the ImGui stack.
    if (options.resizable && (!std::isfinite(options.minimumSize.x*scale_) ||
        !std::isfinite(options.minimumSize.y*scale_) || options.minimumSize.x <= 0 ||
        options.minimumSize.y <= 0 || options.minimumSize.x*scale_ > size.x ||
        options.minimumSize.y*scale_ > size.y))
        throw std::invalid_argument("Aurelia Window: invalid minimum size");
    const bool hasBackdrop = options.appearance.backdropTexture != 0;
    const auto* mainViewport = ImGui::GetMainViewport();
    const Rect viewport = hasBackdrop ? options.appearance.textureViewport :
        Rect{mainViewport->Pos,{mainViewport->Pos.x+mainViewport->Size.x,
                                mainViewport->Pos.y+mainViewport->Size.y}};
    const bool hasViewport = hasBackdrop || (std::isfinite(viewport.width()) &&
        std::isfinite(viewport.height()) && viewport.width() > 0 && viewport.height() > 0);
    if (hasBackdrop) {
        (void)windowUV({viewport.min,{viewport.min.x + size.x, viewport.min.y + size.y}},viewport);
    }

    ImVec2 position = options.bounds.min;
    WindowDragState* drag = nullptr;
    if (options.draggable || options.resizable) {
        // Keyed state is owned by the Aurelia context, not by the painter.
        // Never derive IDs from the current frame number or window position.
        auto [it, inserted] = windows_.windowDragStates.try_emplace(
            id, WindowDragState{options.bounds.min, size, false});
        (void)inserted;
        drag = &it->second;
        drag->lastSeen = frameSerial_;
        if (options.resizable && !sized) size = drag->size;
        if (options.draggable && drag->dragging && !imgui_->IO.AppFocusLost && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const auto mouse = ImGui::GetMousePos();
            if (ImGui::IsMousePosValid(&mouse)) {
                const ImVec2 requested{mouse.x - drag->grabOffset.x, mouse.y - drag->grabOffset.y};
                if (std::isfinite(requested.x) && std::isfinite(requested.y))
                    drag->position = requested;
            }
        } else {
            drag->dragging = false;
        }
        if (hasViewport)
            drag->position = clampWindowPosition(drag->position, size, viewport);
        position = drag->position;
    } else {
        windows_.windowDragStates.erase(id);
    }

    // The actual UV is calculated after Begin() from ImGui's pixel-rounded
    // position and size. A native resize may temporarily cross viewport edges;
    // do not throw between Begin/End or while the user is resizing.
    WindowUV uv{};

    // NoMove leaves dragging to our handle regardless of ConfigWindowsMoveFromTitleBarOnly.
    ImGui::SetNextWindowPos(position, options.resizable && !options.draggable
                                    ? ImGuiCond_Once : ImGuiCond_Always);
    ImGui::SetNextWindowSize({autoWidth ? 0.0f : size.x,autoHeight ? 0.0f : size.y},
        options.resizable && !autoWidth && !autoHeight ? ImGuiCond_Once : ImGuiCond_Always);
    if (sized) {
        const float headerMin = options.draggable || options.open ? headerHeight+2*padding+1 : 0.0f;
        minSize.x = (std::max)(minSize.x,(options.draggable || options.open) ? 2*padding+1 : 0.0f);
        minSize.y = (std::max)(minSize.y,headerMin);
        maxSize.x = maxSize.x > 0 ? (std::max)(minSize.x,maxSize.x) : FLT_MAX;
        maxSize.y = maxSize.y > 0 ? (std::max)(minSize.y,maxSize.y) : FLT_MAX;
        ImGui::SetNextWindowSizeConstraints(minSize,maxSize);
    } else if (options.resizable) {
        const ImVec2 minimum{options.minimumSize.x*scale_,options.minimumSize.y*scale_};
        // Never let the header become smaller than its input targets.
        const ImVec2 safeMin{(std::max)(minimum.x,150.0f*scale_),
                             (std::max)(minimum.y,headerHeight+2.0f*padding+1.0f)};
        const ImVec2 maxSize{hasViewport ? (std::max)(safeMin.x,viewport.width()) : FLT_MAX,
                             hasViewport ? (std::max)(safeMin.y,viewport.height()) : FLT_MAX};
        ImGui::SetNextWindowSizeConstraints(safeMin,maxSize);
    }
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, options.appearance.rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGuiWindowFlags flags = options.flags | ImGuiWindowFlags_NoMove;
    if (autoWidth || autoHeight) flags |= ImGuiWindowFlags_AlwaysAutoResize;
    if (options.resizable)
        flags = static_cast<ImGuiWindowFlags>(flags & ~ImGuiWindowFlags_NoResize);
    const bool visible = ImGui::Begin(id, nullptr, flags);
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    windowOpen_ = true;
    windowOwner_ = imgui_->CurrentWindow;
    if (inspector_) inspectWindow(windowOwner_,options.title);
    windowSerial_ = ++scopeSerial_;
    if (visible) {
        const ImVec2 pos = ImGui::GetWindowPos();
        const ImVec2 actualSize = ImGui::GetWindowSize();
        const Rect bounds{pos,{pos.x+actualSize.x,pos.y+actualSize.y}};
        if (drag && options.resizable) {
            drag->position=pos;
            drag->size=actualSize;
        }
        if (hasBackdrop) {
            // Use ImGui's rounded position and avoid throwing after Begin().
            const auto normalized = [](float coord, float start, float length) {
                return (std::clamp)((coord-start)/length,0.0f,1.0f);
            };
            uv = {{normalized(bounds.min.x,viewport.min.x,viewport.width()),
                   normalized(bounds.min.y,viewport.min.y,viewport.height())},
                  {normalized(bounds.max.x,viewport.min.x,viewport.width()),
                   normalized(bounds.max.y,viewport.min.y,viewport.height())}};
        }
        Rect handle{};
        Rect closeBounds{};
        bool hovered = false;
        bool dragging = false;
        bool closeHovered = false;
        const bool hasHeader = options.draggable || options.open;
        if (hasHeader) {
            handle = {{pos.x + padding, pos.y + 7.0f * scale_},
                      {pos.x + actualSize.x - padding - (options.open ? 30.0f*scale_ : 0.0f),
                       pos.y + headerHeight - 5.0f * scale_}};
            ImGui::PushID(&windows_.windowDragStates);
            if (handle.width() > 0.0f && handle.height() > 0.0f) {
                ImGui::SetCursorScreenPos(handle.min);
                if (options.draggable) {
                    (void)ImGui::InvisibleButton("##aurelia_window_drag", handle.size());
                    hovered = ImGui::IsItemHovered();
                    const auto mouse = ImGui::GetMousePos();
                    if (drag && ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                        ImGui::IsMousePosValid(&mouse))
                        drag->grabOffset = {mouse.x-pos.x,mouse.y-pos.y};
                    dragging = ImGui::IsItemActive() && (drag->dragging || ImGui::IsItemActivated()) &&
                        !imgui_->IO.AppFocusLost && ImGui::IsMouseDown(ImGuiMouseButton_Left);
                } else {
                    ImGui::Dummy(handle.size());
                }
            }
            if (drag) drag->dragging = dragging;
            if (options.open) {
                closeBounds = {{pos.x+actualSize.x-padding-24.0f*scale_,pos.y+7.0f*scale_},
                               {pos.x+actualSize.x-padding,pos.y+headerHeight-5.0f*scale_}};
                ImGui::SetCursorScreenPos(closeBounds.min);
                if (ImGui::InvisibleButton("##aurelia_window_close",closeBounds.size()))
                    *options.open=false;
                closeHovered=ImGui::IsItemHovered();
            }
            ImGui::PopID();
            // A real item must anchor the content position even for empty
            // windows; cursor-only movement asserts at ImGui::End().
            const ImVec2 contentStart{pos.x + padding, pos.y + headerHeight + padding};
            ImGui::SetCursorScreenPos(contentStart);
            ImGui::Dummy({0.0f, 0.0f});
            ImGui::SetCursorScreenPos(contentStart);
        }
        auto painter = paintContext();
        try {
            paint(renderers_.window,painter, WindowPaintData{bounds,options.appearance,uv,
                handle,options.title,options.draggable,hovered,dragging,
                closeBounds,options.open!=nullptr,closeHovered,options.resizable});
        } catch (...) {
            endWindow();
            throw;
        }
    } else if (drag) {
        drag->dragging = false;
    }
    return visible;
}

void AureliaContext::endWindow() {
    if (painting_) throw std::logic_error("Aurelia: renderers cannot change window or panel scopes");
    requireFrame();
    if (!windowOpen_ || windowOwner_ != imgui_->CurrentWindow || !scroll_.panelScrollFrames.empty())
        throw std::logic_error("Aurelia: endWindow requires matching Begin and closed panels");
    if (scoped_ && !scoped_->stack.empty() && scoped_->stack.back().owner == imgui_->CurrentWindow)
        throw std::logic_error("Aurelia: close scopes before ending a window");
    if (inspector_) inspectWindow(windowOwner_);
    if (rootLayout_) { layout_.pop(); rootLayout_ = false; }
    ImGui::End();
    if (appWindowFont_) ImGui::PopFont();
    appWindowFont_ = false;
    appWindowMovable_ = false;
    autoWindowWidth_ = false;
    windowOpen_ = false;
    windowOwner_ = nullptr;
}

namespace {
void validateTheme(const Theme& theme, float scale) {
    const auto& m = theme.metrics;
    for (float value : {m.paddingX, m.paddingY, m.itemSpacing, m.rounding, m.borderWidth,
                        m.splitterThickness, m.titleBarPadding}) {
        if (!std::isfinite(value * scale) || value < 0)
            throw std::invalid_argument("Aurelia: invalid theme spacing");
    }
    const auto& t = theme.typography;
    for (float value : {m.buttonHeight, m.toggleHeight, m.textHeight, m.toggleWidth,
                        m.toggleTrackHeight, m.selectionHeight, m.controlHeight,
                        m.sliderHeight, m.rangeHeight, t.body, t.heading, t.mono, t.smallText, t.display, t.title, t.label}) {
        if (!std::isfinite(value * scale) || value <= 0)
            throw std::invalid_argument("Aurelia: invalid theme dimensions");
    }
    if (!std::isfinite(m.controlLabelRatio) || m.controlLabelRatio < 0 || m.controlLabelRatio > 1)
        throw std::invalid_argument("Aurelia: invalid theme label ratio");
    for (const auto& spring : {theme.motion.hover, theme.motion.toggle, theme.motion.selection}) {
        if (!std::isfinite(spring.stiffness) || spring.stiffness <= 0 ||
            !std::isfinite(spring.damping) || spring.damping < 0)
            throw std::invalid_argument("Aurelia: invalid theme spring");
    }
    if (!std::isfinite(theme.motion.speed) || theme.motion.speed <= 0 || theme.motion.speed > 4)
        throw std::invalid_argument("Aurelia: motion speed must be in (0,4]");
    Scroll::validate(theme.scrollbar, scale);
}
} // namespace

void AureliaContext::setTheme(const Theme& theme) {
    validateTheme(theme, scale_);
    theme_ = theme;
}

void AureliaContext::setScale(float value) {
    if (!std::isfinite(value) || value <= 0.0f)
        throw std::invalid_argument("Aurelia: scale must be finite and positive");
    validateTheme(theme_, value);
    scale_ = value;
}

namespace {
void applyRenderers(RendererRegistry& destination, const RendererRegistry& renderers) {
    if (renderers.button) destination.button = renderers.button;
    if (renderers.toggle) destination.toggle = renderers.toggle;
    if (renderers.panel) destination.panel = renderers.panel;
    if (renderers.text) destination.text = renderers.text;
    if (renderers.selection) destination.selection = renderers.selection;
    if (renderers.window) destination.window = renderers.window;
    if (renderers.controlLabel) destination.controlLabel = renderers.controlLabel;
    if (renderers.slider) destination.slider = renderers.slider;
    if (renderers.range) destination.range = renderers.range;
    if (renderers.keybind) destination.keybind = renderers.keybind;
    if (renderers.enumSelect) destination.enumSelect = renderers.enumSelect;
    if (renderers.colorPicker) destination.colorPicker = renderers.colorPicker;
}
} // namespace

void AureliaContext::setRenderers(const RendererRegistry& renderers) {
    if (painting_) throw std::logic_error("Aurelia: cannot replace an active renderer");
    auto replacement = makeDefaultRenderers();
    applyRenderers(replacement,renderers);
    renderers_ = std::move(replacement);
}

void AureliaContext::overrideRenderers(const RendererRegistry& renderers) {
    if (painting_) throw std::logic_error("Aurelia: cannot replace an active renderer");
    auto replacement = renderers_;
    applyRenderers(replacement,renderers);
    renderers_ = std::move(replacement);
}

std::string_view AureliaContext::visibleLabel(const char* label) {
    const std::string_view value{label};
    const std::size_t marker = value.find("##");
    return value.substr(0, marker);
}

bool AureliaContext::beginPanel(const char* id, ImVec2 size, ScrollbarOptions scrollbar) {
    if (painting_) throw std::logic_error("Aurelia: renderers cannot change window or panel scopes");
    requireFrame();
    if (!id || !*id) throw std::invalid_argument("Aurelia: panel needs a nonempty ID");
    if (!std::isfinite(size.x) || !std::isfinite(size.y) || size.x < 0.0f || size.y < 0.0f)
        throw std::invalid_argument("Aurelia: panel size must be finite and non-negative");
    if (scrollbar.custom || scrollbar.smoothWheel) Scroll::validate(theme_.scrollbar,scale_);

    const ImVec2 available = ImGui::GetContentRegionAvail();
    const bool nested = layout_.depth() != 0;
    Rect bounds{};
    if (nested) {
        bounds = layout_.allocate(size.y > 0.0f ? size.y : layout_.remainingHeight());
        size = {size.x > 0.0f ? size.x : bounds.width(), bounds.height()};
        bounds.max.x = bounds.min.x + size.x;
    } else {
        size = {size.x > 0.0f ? size.x : (std::max)(0.0f, available.x),
                size.y > 0.0f ? size.y : (std::max)(0.0f, available.y)};
        bounds.min = ImGui::GetCursorScreenPos();
        bounds.max = {bounds.min.x + size.x, bounds.min.y + size.y};
    }

    // Resolve the child ID before BeginChild changes the ID stack.
    ImGui::PushID(this);
    const WidgetId childId = ImGui::GetID(id);
    ImGui::PopID();

    auto painter = paintContext(); // Parent draw list: panel background is behind child contents.
    paint(renderers_.panel,painter, PanelPaintData{childId, bounds});

    if (nested) ImGui::SetCursorScreenPos(bounds.min);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (scrollbar.custom) {
        // Hide the native scrollbar paint while keeping its input and layout.
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,theme_.scrollbar.hitWidth*scale_);
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive,ImVec4(0,0,0,0));
    }
    const ImGuiWindowFlags scrollFlags = scrollbar.smoothWheel ? ImGuiWindowFlags_NoScrollWithMouse : 0;
    const bool visible = ImGui::BeginChild(childId, size, ImGuiChildFlags_None,
                                           ImGuiWindowFlags_NoBackground | scrollFlags);
    if (scrollbar.custom) { ImGui::PopStyleColor(4); ImGui::PopStyleVar(); }
    ImGui::PopStyleVar();

    if (inspector_) inspectWindow(imgui_->CurrentWindow,id);
    const ImVec2 childCursor = ImGui::GetCursorScreenPos();
    const ImVec2 childAvail = ImGui::GetContentRegionAvail();
    const ImVec2 childPadding{theme_.metrics.paddingX * scale_, theme_.metrics.paddingY * scale_};
    try {
        scroll_.panelScrollFrames.push_back({childId,scrollbar,visible,++scopeSerial_,imgui_->CurrentWindow});
        try {
            layout_.push({childCursor, {childCursor.x + (std::max)(0.0f, childAvail.x),
                                       childCursor.y + (std::max)(0.0f, childAvail.y)}},
                         childPadding, theme_.metrics.itemSpacing * scale_);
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

void AureliaContext::endPanel() {
    if (painting_) throw std::logic_error("Aurelia: renderers cannot change window or panel scopes");
    requireFrame();
    if (scroll_.panelScrollFrames.empty() || scroll_.panelScrollFrames.back().owner != imgui_->CurrentWindow)
        throw std::logic_error("Aurelia: no current panel to end");
    if (scroll_.panelScrollFrames.back().scrollArea)
        throw std::logic_error("Aurelia: finish this scroll area through its scope");
    if (scoped_ && !scoped_->stack.empty() && scoped_->stack.back().owner == imgui_->CurrentWindow)
        throw std::logic_error("Aurelia: close scopes before ending a panel");
    struct ClosePanel {
        AureliaContext& context;
        ~ClosePanel() { context.closePanel(); }
    } close{*this};
    const PanelScrollFrame panel=scroll_.panelScrollFrames.back();
    if (panel.visible && (panel.options.custom || panel.options.smoothWheel)) {
        auto& state=scroll_.panelScrollStates[panel.id];
        state.lastSeen=frameSerial_;
        const auto& style=theme_.scrollbar;
        const float s=scale_;
        const float maxScroll=(std::max)(0.0f,ImGui::GetScrollMaxY());
        const float current=(std::clamp)(ImGui::GetScrollY(),0.0f,maxScroll);
        const ImVec2 pos=ImGui::GetWindowPos();
        const ImVec2 size=ImGui::GetWindowSize();
        const ImVec2 mouse=ImGui::GetIO().MousePos;
        const float gutter=style.hitWidth*s;
        const float xRight=pos.x+size.x;
        const bool windowHovered=ImGui::IsWindowHovered();
        const bool nearTrack=windowHovered && mouse.x>=xRight-gutter-2*s && mouse.x<=xRight &&
            mouse.y>=pos.y && mouse.y<=pos.y+size.y;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) state.dragging=false;
        if (nearTrack && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) state.dragging=true;
        if (!state.initialized) {
            state.target=current;
            state.thickness=style.thumbWidth*s;
            state.initialized=true;
        }
        state.target=(std::clamp)(state.target,0.0f,maxScroll);
        if (panel.options.smoothWheel) {
            if (state.dragging) state.target=current;
            else {
                const auto& io=ImGui::GetIO();
                if (windowHovered && !io.KeyCtrl && !io.KeyShift && io.MouseWheel!=0.0f)
                    state.target=(std::clamp)(state.target-io.MouseWheel*style.wheelStep*s,0.0f,maxScroll);
                const float next=Scroll::approach(current,state.target,io.DeltaTime,theme_.motion.enabled ? style.smoothSeconds : 0.0f);
                if (std::abs(next-current)>0.05f || std::abs(state.target-current)>0.05f)
                    ImGui::SetScrollY(next);
            }
        }
        if (panel.options.custom) {
            const float fadeTarget=maxScroll<=0.0f ? 0.0f :
                nearTrack || state.dragging ? style.hoverOpacity :
                panel.options.alwaysVisible || windowHovered ? style.idleOpacity : 0.0f;
            state.opacity=Scroll::approach(state.opacity,fadeTarget,ImGui::GetIO().DeltaTime,theme_.motion.enabled ? style.fadeSeconds : 0.0f);
            state.thickness=Scroll::approach(state.thickness,
                (nearTrack || state.dragging ? style.hoverThumbWidth : style.thumbWidth)*s,
                ImGui::GetIO().DeltaTime,theme_.motion.enabled ? style.fadeSeconds : 0.0f);
            const float inset=style.endInset*s;
            const float trackHeight=(std::max)(0.0f,size.y-2*inset);
            const auto thumb=Scroll::thumb(trackHeight,maxScroll,current,trackHeight,
                                           style.minThumbLength*s);
            if (thumb.length>0.0f && state.opacity>0.005f) {
                const float center=xRight-gutter*0.5f;
                const float width=(std::clamp)(state.thickness,(std::min)(1.0f,gutter),gutter);
                const ImVec2 trackMin{center-width*0.5f,pos.y+inset};
                const ImVec2 trackMax{center+width*0.5f,pos.y+inset+trackHeight};
                const auto alphaColor=[](std::uint32_t color,float alpha) -> ImU32 {
                    const unsigned a=static_cast<unsigned>(float((color>>24)&255u) *
                                    (std::clamp)(alpha,0.0f,1.0f) + 0.5f);
                    return (color&0x00ffffffu)|(a<<24);
                };
                auto* draw=ImGui::GetWindowDrawList();
                draw->PushClipRect(pos,{pos.x+size.x,pos.y+size.y},true);
                draw->AddRectFilled(trackMin,trackMax,
                    alphaColor(style.trackColor,state.opacity*0.55f),width*0.5f);
                draw->AddRectFilled({trackMin.x,trackMin.y+thumb.start},
                    {trackMax.x,trackMin.y+thumb.start+thumb.length},
                    alphaColor(style.thumbColor,state.opacity),width*0.5f);
                draw->PopClipRect();
            }
        }
    }
}

void AureliaContext::closePanel() noexcept {
    unwindWindowScopes();
    scroll_.panelScrollFrames.pop_back();
    layout_.pop();
    ImGui::EndChild();
}

Response AureliaContext::button(const char* label) { return button(label,{}); }

Response AureliaContext::button(const char* label, ButtonOptions options) {
    return buttonItem(label, options, 0, nullptr);
}

Response AureliaContext::buttonItem(const char* label, ButtonOptions options, float leadingWidth, Rect* drawnBounds) {
    requirePanel();
    if (!label || !*label) throw std::invalid_argument("Aurelia: button needs a nonempty label");
    const auto caption = visibleLabel(label);
    const Rect bounds = layout_.horizontal() || layout_.intrinsicWidth()
        ? layout_.allocate(theme_.metrics.buttonHeight*scale_,buttonMetrics(caption,options,leadingWidth).x)
        : layout_.allocate(theme_.metrics.buttonHeight*scale_);
    if (drawnBounds) *drawnBounds = bounds;
    const auto input = registerInput(label,bounds,true,options.disabled || options.loading,
        imgui_->NavCursorVisible && detail::stockButtonFocus(renderers_));
    const WidgetId id = input.response.id.value;
    const InteractionState state = input.interaction();
    const float hover = theme_.motion.enabled ? animations_.animate<Spring>(WidgetID{id}, "hover",
        state.hovered ? 1.0f : 0.0f, theme_.motion.hover) : (state.hovered ? 1.0f : 0.0f);
    auto painter = paintContext();
    auto paintOptions = options;
    paintOptions.disabled = input.disabled;
    paint(renderers_.button,painter, ButtonPaintData{id, bounds, caption, state, hover, paintOptions, leadingWidth});
    if (bounds.width() > 0 && !options.tooltip.empty()) tooltip(options.tooltip);
    auto response = input.response;
    response.clicked = input.pressed;
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}

Response AureliaContext::toggle(const char* label, bool* value) { return toggleItem(label,value,false); }

Response AureliaContext::checkbox(const char* label, bool& value) { return toggleItem(label,&value,true); }

Response AureliaContext::toggleItem(const char* label, bool* value, bool checkbox) {
    requirePanel();
    if (!label || !*label || !value)
        throw std::invalid_argument("Aurelia: toggle needs a label and non-null value");
    const Rect bounds = layout_.allocate(theme_.metrics.toggleHeight * scale_);
    const auto input = registerInput(label,bounds,true,false,
        imgui_->NavCursorVisible && detail::stockToggleFocus(renderers_));
    const WidgetId id = input.response.id.value;
    const InteractionState state = input.interaction();
    if (input.pressed) *value = !*value;

    const float rightInset = 2.0f * scale_;
    const float width = (std::min)(theme_.metrics.toggleWidth * scale_,
                                 (std::max)(0.0f, bounds.width() - rightInset));
    const Rect control{{bounds.max.x - rightInset - width, bounds.min.y},
                       {bounds.max.x - rightInset, bounds.max.y}};
    const float hover = theme_.motion.enabled ? animations_.animate<Spring>(WidgetID{id}, "hover",
        state.hovered ? 1.0f : 0.0f, theme_.motion.hover) : (state.hovered ? 1.0f : 0.0f);
    const float progress = theme_.motion.enabled ? animations_.animate<Spring>(WidgetID{id}, "toggle",
        *value ? 1.0f : 0.0f, theme_.motion.toggle) : (*value ? 1.0f : 0.0f);
    auto painter = paintContext();
    paint(renderers_.toggle,painter, TogglePaintData{id, bounds, control, visibleLabel(label), *value, state, hover, progress, checkbox,input.disabled});
    auto response = input.response;
    response.changed = response.committed = input.pressed;
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}

void AureliaContext::text(std::string_view value, FontRole role, float fontSize) {
    textItem(value,role,fontSize,false);
}
void AureliaContext::textWrapped(std::string_view value, FontRole role, float fontSize) {
    textItem(value,role,fontSize,true);
}
ImVec2 AureliaContext::textMetrics(std::string_view value,FontRole role,float fontSize,bool wrap,float width) const {
    if (role == FontRole::Body && scopedFont_) role = *scopedFont_;
    if (fontSize == 0) fontSize = theme_.typography.size(role);
    if (!std::isfinite(fontSize*scale_) || fontSize <= 0)
        throw std::invalid_argument("Aurelia: font size must be positive and finite");
    if (width == 0) width = layout_.depth() ? layout_.availableWidth() : (std::max)(0.0f,ImGui::GetContentRegionAvail().x);
    ImVec2 measured{0,fontSize*scale_};
    const bool intrinsicWidth = layout_.horizontal() || layout_.intrinsicWidth();
    if (!value.empty() && (wrap || intrinsicWidth)) {
        ImGui::PushFont(fonts_.get(role),fontSize);
        measured = ImGui::CalcTextSize(value.data(),value.data()+value.size(),false,
                                      wrap ? (std::max)(1.0f,width-2*scale_) : -1.0f);
        ImGui::PopFont();
    }
    return {intrinsicWidth && !wrap ? (std::min)(width,measured.x+4*scale_) : width,
            (std::max)(theme_.metrics.textHeight*scale_,measured.y+4*scale_)};
}
ImVec2 AureliaContext::measureText(std::string_view value,TextMeasureOptions options) const {
    requireFrame();
    if (!std::isfinite(options.wrapWidth*scale_) || options.wrapWidth < 0)
        throw std::invalid_argument("Aurelia: invalid wrap width");
    return textMetrics(value,options.font,options.fontSize,options.wrapWidth > 0,options.wrapWidth*scale_);
}
ImVec2 AureliaContext::buttonMetrics(std::string_view label, ButtonOptions options, float leadingWidth) const {
    float width = layout_.depth() ? layout_.availableWidth() : (std::max)(0.0f,ImGui::GetContentRegionAvail().x);
    if (layout_.horizontal() || layout_.intrinsicWidth()) {
        const auto* end = label.empty() ? "" : label.data()+label.size();
        ImGui::PushFont(fonts_.get(FontRole::Label),theme_.typography.label);
        const auto size = ImGui::CalcTextSize(label.empty() ? end : label.data(),end,false);
        ImGui::PopFont();
        width = (std::min)(width,size.x+(options.loading ? 56 : 24)*scale_+leadingWidth);
    }
    return {width,theme_.metrics.buttonHeight*scale_};
}
ImVec2 AureliaContext::measureButton(std::string_view label,ButtonOptions options) const {
    requireFrame();
    return buttonMetrics(label.substr(0,label.find("##")),options);
}
void AureliaContext::textItem(std::string_view value, FontRole role, float fontSize, bool wrap) {
    requirePanel();
    if (lastItem_) lastItem_->frame = 0;
    if (role == FontRole::Body && scopedFont_) role = *scopedFont_;
    if (fontSize == 0) fontSize = theme_.typography.size(role);
    const auto size = textMetrics(value,role,fontSize,wrap);
    const Rect bounds = layout_.allocate(size.y,size.x);
    ImGui::SetCursorScreenPos(bounds.min);
    ImGui::Dummy(bounds.size());
    auto painter = paintContext();
    paint(renderers_.text,painter,TextPaintData{bounds,value,role,fontSize,wrap});
}

void AureliaContext::spacer(float height) {
    requirePanel();
    if (lastItem_) lastItem_->frame = 0;
    const Rect bounds = layout_.allocate(height * scale_);
    ImGui::SetCursorScreenPos(bounds.min);
    ImGui::Dummy(bounds.size());
}

Rect AureliaContext::iconBounds(ImVec2 size) {
    requirePanel();
    if (lastItem_) lastItem_->frame = 0;
    auto bounds = layout_.allocate(size.y, size.x);
    bounds.max.x = (std::min)(bounds.max.x, bounds.min.x + size.x);
    ImGui::SetCursorScreenPos(bounds.min);
    ImGui::Dummy(bounds.size());
    return bounds;
}

void AureliaContext::separator() {
    requirePanel();
    if (lastItem_) lastItem_->frame = 0;
    const Rect bounds = layout_.allocate(scale_);
    ImGui::SetCursorScreenPos(bounds.min);
    ImGui::Dummy(bounds.size());
    ImGui::GetWindowDrawList()->AddLine(bounds.min,{bounds.max.x,bounds.min.y},theme_.colors.border);
}

void AureliaContext::sectionHeader(std::string_view title, std::string_view description) {
    text(title,FontRole::Heading);
    if (!description.empty()) textWrapped(description,FontRole::Small);
}

void AureliaContext::progressBar(float fraction, std::string_view label) {
    requirePanel();
    if (lastItem_) lastItem_->frame = 0;
    if (!std::isfinite(fraction) || fraction < 0 || fraction > 1)
        throw std::invalid_argument("Aurelia: progress must be in [0,1]");
    if (!label.empty()) text(label,FontRole::Label);
    const Rect bounds = layout_.allocate(8*scale_);
    ImGui::SetCursorScreenPos(bounds.min);
    ImGui::Dummy(bounds.size());
    if (bounds.width() == 0) return;
    auto& list = *ImGui::GetWindowDrawList();
    const float radius = 4*scale_;
    list.AddRectFilled(bounds.min,bounds.max,theme_.colors.button,radius);
    if (fraction > 0)
        list.AddRectFilled(bounds.min,{bounds.min.x+bounds.width()*fraction,bounds.max.y},
                           theme_.colors.accent,radius);
}

void AureliaContext::tooltip(std::string_view message) {
    requireFrame();
    if (message.empty() || !lastItem_ || lastItem_->frame != frameSerial_ ||
        lastItem_->window != imgui_->CurrentWindow) return;
    const auto native = imgui_->LastItemData;
    imgui_->LastItemData = lastItem_->item;
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled);
    imgui_->LastItemData = native;
    if (!hovered) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{10*scale_,7*scale_});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,theme_.metrics.rounding*0.6f*scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,theme_.metrics.borderWidth*scale_);
    ImGui::PushStyleColor(ImGuiCol_PopupBg,theme_.colors.overlay);
    ImGui::PushStyleColor(ImGuiCol_Border,theme_.colors.border);
    ImGui::PushStyleColor(ImGuiCol_Text,theme_.colors.text);
    if (ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize()*30);
        ImGui::TextUnformatted(message.data(),message.data()+message.size());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
}

Response AureliaContext::selectionRow(const char* label, bool selected) {
    requirePanel();
    if (!label || !*label) throw std::invalid_argument("Aurelia: selection needs a label");
    const Rect bounds = layout_.allocate(theme_.metrics.selectionHeight * scale_);
    const auto input = registerInput(label,bounds,true,false,
        imgui_->NavCursorVisible && detail::stockSelectionFocus(renderers_));
    const WidgetId id = input.response.id.value;
    const InteractionState state = input.interaction();
    const float hover = theme_.motion.enabled ? animations_.animate<Spring>(WidgetID{id},"hover",
        state.hovered ? 1.0f : 0.0f,theme_.motion.hover) : (state.hovered ? 1.0f : 0.0f);
    const float active = theme_.motion.enabled ? animations_.animate<Spring>(WidgetID{id},"selected",
        selected ? 1.0f : 0.0f,theme_.motion.selection) : (selected ? 1.0f : 0.0f);
    auto painter = paintContext();
    paint(renderers_.selection,painter,SelectionPaintData{id,bounds,visibleLabel(label),state,hover,active,input.disabled});
    auto response = input.response;
    response.clicked = input.pressed;
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}

void AureliaContext::notify(std::string_view text, float seconds) {
    notify(text,seconds,ToastTone::Info);
}
void AureliaContext::notify(std::string_view text, float seconds, ToastTone tone) {
    if (!imgui_) throw std::logic_error("Aurelia: context is not initialized");
    notifications_.push(text,seconds,tone);
}
void AureliaContext::drawNotifications(Rect viewport) {
    requireFrame();
    detail::validateRect(viewport);
    ImDrawList& list = *ImGui::GetForegroundDrawList();
    const float s = scale_;
    const float height = 44*s;
    const float width = (std::min)(292*s,(std::max)(0.0f,viewport.width()-32*s));
    if (width < 36*s || viewport.height() < height + 20*s) return;
    float y = viewport.max.y - 20*s;
    for (auto it = notifications_.entries().rbegin();it != notifications_.entries().rend();++it) {
        const float alpha = theme_.motion.enabled ? it->opacity() : 1.0f;
        y -= height;
        if (y < viewport.min.y) break;
        const Rect box{{viewport.max.x-width-20*s,y},{viewport.max.x-20*s,y+height}};
        const float slide = theme_.motion.enabled ? (1-it->slideProgress())*12*s : 0.0f;
        const Rect moved{{box.min.x+slide,box.min.y},{box.max.x+slide,box.max.y}};
        DrawTo<Shape::FilledRect | ShapeModifier::Round>(list,moved,
            Fill{theme_.colors.overlay,alpha},Rounded{9*s});
        DrawTo<Shape::Rect | ShapeModifier::Round>(list,moved,
            Stroke{1*s,theme_.colors.border,alpha},Rounded{9*s});
        const ImU32 accent = it->tone == ToastTone::Success ? theme_.colors.success :
            it->tone == ToastTone::Warning ? theme_.colors.warning :
            it->tone == ToastTone::Error ? theme_.colors.error : theme_.colors.info;
        list.AddRectFilled({moved.min.x+11*s,moved.min.y+12*s},
                           {moved.min.x+14*s,moved.max.y-12*s},
                           detail::opacity(accent,alpha),2*s);
        ImGui::PushFont(fonts_.get(FontRole::Body),theme_.typography.body);
        const ImVec2 size = ImGui::CalcTextSize(it->message.c_str());
        const ImVec2 textPos{moved.min.x+24*s,moved.min.y+(height-size.y)*0.5f};
        list.PushClipRect(moved.min,moved.max,true);
        list.AddText(textPos,detail::opacity(theme_.colors.text,alpha),it->message.c_str());
        list.PopClipRect();
        ImGui::PopFont();
        y -= 8*s;
    }
}

} // namespace Aurelia
