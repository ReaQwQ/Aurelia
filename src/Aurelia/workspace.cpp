#include <Aurelia/context.hpp>
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>

#if AURELIA_IMGUI_DOCKING && (!defined(IMGUI_HAS_DOCK) || !defined(IMGUI_HAS_VIEWPORT))
#error AURELIA_IMGUI_DOCKING requires Dear ImGui v1.92.9b-docking headers and library
#endif

namespace Aurelia {
namespace {

class CurrentContext {
public:
    explicit CurrentContext(ImGuiContext* context) : previous_(ImGui::GetCurrentContext()) {
        ImGui::SetCurrentContext(context);
    }
    ~CurrentContext() { ImGui::SetCurrentContext(previous_); }
private:
    ImGuiContext* previous_;
};

ImGuiID stableId(std::string_view id) {
    if (id.empty() || id.find('\0') != std::string_view::npos)
        throw std::invalid_argument("Aurelia: a nonempty stable ID is required");
    return ImHashStr(id.data(),id.size());
}

ImVec2 dimensions(ImVec2 value, float scale) {
    if (value.x < 0 || value.y < 0 || !std::isfinite(value.x*scale) || !std::isfinite(value.y*scale))
        throw std::invalid_argument("Aurelia: invalid workspace dimensions");
    return {value.x*scale,value.y*scale};
}

class WorkspaceStyle {
public:
    WorkspaceStyle(const Theme& theme, float scale, ImU32 background, ImU32 border) {
        const auto& p = theme.colors;
        color(ImGuiCol_WindowBg,background);
        color(ImGuiCol_Border,border);
        color(ImGuiCol_Text,p.text);
        color(ImGuiCol_TitleBg,p.button);
        color(ImGuiCol_TitleBgActive,p.buttonHeld);
        color(ImGuiCol_TitleBgCollapsed,p.panel);
        color(ImGuiCol_ButtonHovered,p.buttonHovered);
        color(ImGuiCol_ButtonActive,p.buttonHeld);
        color(ImGuiCol_ResizeGrip,p.border);
        color(ImGuiCol_ResizeGripHovered,p.focus);
        color(ImGuiCol_ResizeGripActive,p.accent);
#if AURELIA_IMGUI_DOCKING
        color(ImGuiCol_Tab,p.button);
        color(ImGuiCol_TabHovered,p.buttonHovered);
        color(ImGuiCol_TabSelected,p.selected);
        color(ImGuiCol_TabSelectedOverline,p.accent);
        color(ImGuiCol_TabDimmed,p.panel);
        color(ImGuiCol_TabDimmedSelected,p.button);
        color(ImGuiCol_TabDimmedSelectedOverline,p.border);
        color(ImGuiCol_DockingEmptyBg,p.background);
        color(ImGuiCol_DockingPreview,p.accent);
        color(ImGuiCol_Separator,p.border);
        color(ImGuiCol_SeparatorHovered,p.focus);
        color(ImGuiCol_SeparatorActive,p.accent);
        var(ImGuiStyleVar_DockingSeparatorSize,theme.metrics.splitterThickness*scale);
        var(ImGuiStyleVar_TabRounding,theme.metrics.rounding*scale);
#endif
        var(ImGuiStyleVar_FramePadding,{theme.metrics.itemSpacing*2*scale,theme.metrics.titleBarPadding*scale});
    }
    ~WorkspaceStyle() {
        ImGui::PopStyleVar(vars_);
        ImGui::PopStyleColor(colors_);
    }
    template<class T> void var(ImGuiStyleVar key, T value) {
        ImGui::PushStyleVar(key,value);
        ++vars_;
    }
    void var(ImGuiStyleVar key, ImVec2 value) { var<ImVec2>(key,value); }
private:
    void color(ImGuiCol key, ImU32 value) {
        ImGui::PushStyleColor(key,value);
        ++colors_;
    }
    int vars_ = 0, colors_ = 0;
};

#if AURELIA_IMGUI_DOCKING
constexpr std::size_t maxDockNodes = 127;

void validateDockLayout(const DockSpaceOptions& options) {
    std::array<bool,maxDockNodes> leaves{};
    leaves[0] = true;
    for (const auto& split : options.splits) {
        if (split.node >= leaves.size()/2 || !leaves[split.node] ||
            !(split.ratio > 0 && split.ratio < 1) ||
            static_cast<unsigned>(split.direction) > static_cast<unsigned>(DockDirection::Down))
            throw std::invalid_argument("Aurelia: invalid dock split");
        leaves[split.node] = false;
        leaves[2*split.node+1] = leaves[2*split.node+2] = true;
    }
    for (const auto& placement : options.windows) {
        (void)stableId(placement.windowId);
        if (placement.node >= leaves.size() || !leaves[placement.node])
            throw std::invalid_argument("Aurelia: dock placement needs a leaf node");
    }
}

void buildDockLayout(ImGuiID root, ImVec2 pos, ImVec2 size, ImGuiDockNodeFlags flags,
                     const DockSpaceOptions& options, std::string& label) {
    validateDockLayout(options);
    for (const auto& placement : options.windows)
        label.reserve(placement.windowId.size()+3);
    ImGui::DockBuilderRemoveNode(root);
    ImGui::DockBuilderAddNode(root,flags | ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(root,pos);
    ImGui::DockBuilderSetNodeSize(root,size);
    std::array<ImGuiID,maxDockNodes> nodes{};
    nodes[0] = root;
    constexpr ImGuiDir directions[] = {ImGuiDir_Left,ImGuiDir_Right,ImGuiDir_Up,ImGuiDir_Down};
    for (const auto& split : options.splits)
        ImGui::DockBuilderSplitNode(nodes[split.node],directions[static_cast<unsigned>(split.direction)],
                                   split.ratio,&nodes[2*split.node+1],&nodes[2*split.node+2]);
    for (const auto& placement : options.windows) {
        label.assign("###").append(placement.windowId);
        ImGui::DockBuilderDockWindow(label.c_str(),nodes[placement.node]);
    }
    ImGui::DockBuilderFinish(root);
}
#endif

} // namespace

ImGuiMouseCursor AureliaContext::resizeTopCorner(ImGuiID id, ImVec2 minimum, ImVec2 maximum) {
    auto& g = *imgui_;
    auto& drag = windows_.cornerResize;
    const bool held = drag.window == id && g.ActiveId == drag.grip;
    auto* window = held ? g.ActiveIdWindow : g.HoveredWindow;
    if (!window || window->ID != id || !window->WasActive || window->Collapsed || !g.IO.ConfigWindowsResizeFromEdges ||
        window->AutoFitFramesX > 0 || window->AutoFitFramesY > 0)
        return ImGuiMouseCursor_None;
#if AURELIA_IMGUI_DOCKING
    if (window->DockId) return ImGuiMouseCursor_None;
#endif

    // The pinned ImGui version submits the two lower grips and four edges.
    // Claim the small upper corners before Begin's native border hit tests.
    const auto mouse = g.IO.MousePos;
    if (held) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            ImGui::ClearActiveID();
            drag = {};
            return ImGuiMouseCursor_None;
        }
        ImGui::KeepAliveID(drag.grip);
        ImVec2 size{
            drag.size.x+(mouse.x-drag.mouse.x)*(drag.left ? -1 : 1),
            drag.size.y-(mouse.y-drag.mouse.y)
        };
        if (ImGui::IsMousePosValid()) {
            // Keep the opposite corner anchored when meeting size constraints.
            const auto& nativeMin = g.Style.WindowMinSize;
            minimum.x = (std::max)(minimum.x,nativeMin.x);
            const float decoration = window->TitleBarHeight+window->MenuBarHeight+
                (std::max)(0.0f,window->WindowRounding-1.0f);
            minimum.y = (std::max)({minimum.y,nativeMin.y,decoration});
            const auto constrain = [](float value, float lo, float hi) {
                return std::trunc((std::clamp)(value,lo,hi > 0 ? (std::max)(lo,hi) : FLT_MAX));
            };
            size = {constrain(size.x,minimum.x,maximum.x),constrain(size.y,minimum.y,maximum.y)};
            const ImVec2 pos{drag.left ? drag.position.x+drag.size.x-size.x : drag.position.x,
                             drag.position.y+drag.size.y-size.y};
            ImGui::SetNextWindowPos(pos);
            ImGui::SetNextWindowSize(size);
        }
        return drag.left ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW;
    }
    if (g.ActiveId || g.HoveredWindow != window || !ImGui::IsWindowContentHoverable(window))
        return ImGuiMouseCursor_None;

    const float extent = (std::max)(6.0f,8.0f*scale_);
    if (std::abs(mouse.y-window->Pos.y) > extent) return ImGuiMouseCursor_None;
    const bool left = std::abs(mouse.x-window->Pos.x) <= extent;
    if (!left && std::abs(mouse.x-window->Pos.x-window->Size.x) > extent)
        return ImGuiMouseCursor_None;
    const auto grip = ImHashStr(left ? "##aurelia_top_left" : "##aurelia_top_right",0,id);
    ImGui::SetHoveredID(grip);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left,ImGuiInputFlags_None,ImGuiKeyOwner_NoOwner)) {
        ImGui::FocusWindow(window);
        ImGui::SetActiveID(grip,window);
        ImGui::SetKeyOwner(ImGuiKey_MouseLeft,grip);
        drag = {id,grip,window->Pos,window->SizeFull,mouse,left};
    }
    return left ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW;
}

bool AureliaContext::beginAppWindow(const char* title, const AppWindowOptions& options) {
    requireFrame();
    if (painting_ || windowOpen_ || layout_.depth())
        throw std::logic_error("Aurelia: app windows must be submitted between other windows");
    if (!title || !*title) throw std::invalid_argument("Aurelia: missing window title");
    const ImGuiID id = stableId(options.id.empty() ? std::string_view(title) : options.id);
    auto visible = windows_.windowVisibility.find(id);
    if (options.closable || options.visible) visible = windows_.windowVisibility.try_emplace(id,true).first;
    if (options.visible) visible->second = *options.visible;
    if (visible != windows_.windowVisibility.end() && !visible->second) return false;

    const auto& m = theme_.metrics;
    const ImVec2 padding = dimensions(options.padding.value_or(ImVec2{m.paddingX,m.paddingY}),scale_);
    const ImVec2 initialSize = dimensions(options.size,scale_);
    const ImVec2 minimum = dimensions(options.minSize,scale_);
    const ImVec2 maximum = dimensions(options.maxSize,scale_);
    const ImVec2 content = dimensions(options.contentSize,scale_);
    const bool managedScroll = options.scroll && (options.smoothScroll || options.wheelStep.has_value());
    const float step = options.wheelStep.value_or(theme_.scrollbar.wheelStep)*scale_;
    const float radius = options.cornerRadius.value_or(m.rounding)*scale_;
    if (!(radius >= 0) || !std::isfinite(radius) ||
        (maximum.x > 0 && minimum.x > maximum.x) || (maximum.y > 0 && minimum.y > maximum.y) ||
        (options.fixedSize && options.autoSize) || (managedScroll && (!(step > 0) || !std::isfinite(step))))
        throw std::invalid_argument("Aurelia: invalid app window constraints");

    const auto* viewport = ImGui::GetMainViewport();
    ImVec2 position{};
    if (options.position) {
        position = {viewport->WorkPos.x+options.position->x*scale_,
                    viewport->WorkPos.y+options.position->y*scale_};
        if (!std::isfinite(position.x) || !std::isfinite(position.y))
            throw std::invalid_argument("Aurelia: invalid app window position");
    }
    const auto fixed = options.fixedSize ? dimensions(*options.fixedSize,scale_) : ImVec2{};
    if (options.fixedSize && (fixed.x <= 0 || fixed.y <= 0))
        throw std::invalid_argument("Aurelia: fixed window size must be positive");
    if (options.anchor && static_cast<unsigned>(*options.anchor) > static_cast<unsigned>(WindowAnchor::BottomRight))
        throw std::invalid_argument("Aurelia: invalid window anchor");
    const char* label = title;
    if (!options.id.empty()) {
        const std::string_view caption(title);
        windows_.windowLabel.assign(caption.substr(0,caption.find("##"))).append("###").append(options.id);
        label = windows_.windowLabel.c_str();
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_None;
    const bool movable = options.movable && !options.anchor && options.inputs;
    const bool dockable = options.dockable && !options.anchor;
    if (!movable || !options.titleBar) flags |= ImGuiWindowFlags_NoMove;
    if (!options.inputs) flags |= ImGuiWindowFlags_NoInputs;
    if (!options.resizable || options.fixedSize) flags |= ImGuiWindowFlags_NoResize;
    if (!options.collapsible) flags |= ImGuiWindowFlags_NoCollapse;
    if (!options.titleBar) flags |= ImGuiWindowFlags_NoTitleBar;
    if (options.autoSize) flags |= ImGuiWindowFlags_AlwaysAutoResize;
    if (!options.scroll || options.scrollbar == ScrollbarVisibility::Hidden) flags |= ImGuiWindowFlags_NoScrollbar;
    if (!options.scroll) flags |= ImGuiWindowFlags_NoScrollWithMouse;
    if (options.scroll && options.horizontalScroll) flags |= ImGuiWindowFlags_HorizontalScrollbar;
    if (options.scroll && options.scrollbar == ScrollbarVisibility::Always) {
        flags |= ImGuiWindowFlags_AlwaysVerticalScrollbar;
        if (options.horizontalScroll) flags |= ImGuiWindowFlags_AlwaysHorizontalScrollbar;
    }

    const unsigned optOut = (!options.persistPosition ? 1u : 0u) | (!options.persistSize ? 2u : 0u);
    if (optOut == 3 && !dockable) flags |= ImGuiWindowFlags_NoSavedSettings;
    if (optOut) windows_.windowGeometryOptOut.insert_or_assign(id,optOut);
    else if (!windows_.windowGeometryOptOut.empty()) windows_.windowGeometryOptOut.erase(id);

#if AURELIA_IMGUI_DOCKING
    if (!dockable) flags |= ImGuiWindowFlags_NoDocking;
    ImGuiWindowClass windowClass{};
    windowClass.ClassId = options.dockRegion.empty() ? windows_.dockRegion : stableId(options.dockRegion);
    if (windowClass.ClassId && dockable) {
        windowClass.DockingAllowUnclassed = false;
        ImGui::SetNextWindowClass(&windowClass);
    }
    if (options.mainViewportOnly) ImGui::SetNextWindowViewport(viewport->ID);
#endif
    if (options.anchor) {
        const auto value = static_cast<unsigned>(*options.anchor);
        const ImVec2 pivot{float(value%3)*0.5f,float(value/3)*0.5f};
        if (!options.position) position = viewport->WorkPos;
        ImGui::SetNextWindowPos({position.x+viewport->WorkSize.x*pivot.x,
                                 position.y+viewport->WorkSize.y*pivot.y},ImGuiCond_Always,pivot);
    } else if (options.position || !options.persistPosition) {
        if (!options.position) position = {viewport->WorkPos.x+60,viewport->WorkPos.y+60};
        ImGui::SetNextWindowPos(position,options.applyGeometry ? ImGuiCond_Always :
                                options.persistPosition ? ImGuiCond_FirstUseEver : ImGuiCond_Once);
#if AURELIA_IMGUI_DOCKING
        imgui_->NextWindowData.PosUndock = false;
#endif
    }
    if (options.fixedSize) ImGui::SetNextWindowSize(fixed);
    else if (!options.autoSize) ImGui::SetNextWindowSize(initialSize,options.applyGeometry ? ImGuiCond_Always :
        options.persistSize ? ImGuiCond_FirstUseEver : ImGuiCond_Once);
    if (!options.fixedSize && (minimum.x || minimum.y || maximum.x || maximum.y))
        ImGui::SetNextWindowSizeConstraints(minimum,{maximum.x > 0 ? maximum.x : FLT_MAX,
                                                    maximum.y > 0 ? maximum.y : FLT_MAX});
    if (content.x || content.y) ImGui::SetNextWindowContentSize(content);
    if (!options.scroll) ImGui::SetNextWindowScroll({0,0});
    ImVec2 nextScroll{};
    if (managedScroll) {
        nextScroll = prepareScroll(id,options.horizontalScroll,true,options.smoothScroll);
        ImGui::SetNextWindowScroll(nextScroll);
    }
    if (options.focus) ImGui::SetNextWindowFocus();
    const ImGuiMouseCursor corner = options.inputs && options.resizable && !options.fixedSize && !options.autoSize ?
        resizeTopCorner(id,minimum,maximum) : ImGuiMouseCursor_None;
    if (options.keepInWorkArea && !options.anchor && viewport->WorkSize.x > 0 && viewport->WorkSize.y > 0) {
        const auto* previous = ImGui::FindWindowByID(id);
        bool floating = true;
#if AURELIA_IMGUI_DOCKING
        floating = !previous || !previous->DockId;
#endif
        if (floating) {
            const auto& next = imgui_->NextWindowData;
            const bool forced = options.applyGeometry || (corner != ImGuiMouseCursor_None &&
                windows_.cornerResize.window == id && windows_.cornerResize.grip == imgui_->ActiveId);
            const ImVec2 pos = previous && !forced ? previous->Pos :
                (next.HasFlags & ImGuiNextWindowDataFlags_HasPos) ? next.PosVal : viewport->WorkPos;
            const ImVec2 size = options.fixedSize ? fixed :
                previous && !forced ? previous->SizeFull : next.SizeVal;
            const ImVec2 clamped{
                (std::clamp)(pos.x,viewport->WorkPos.x,viewport->WorkPos.x+(std::max)(0.0f,viewport->WorkSize.x-size.x)),
                (std::clamp)(pos.y,viewport->WorkPos.y,viewport->WorkPos.y+(std::max)(0.0f,viewport->WorkSize.y-size.y))
            };
            if (clamped.x != pos.x || clamped.y != pos.y) {
                ImGui::SetNextWindowPos(clamped);
#if AURELIA_IMGUI_DOCKING
                imgui_->NextWindowData.PosUndock = false;
#endif
            }
        }
    }
    const ImU32 background = options.background.value_or(theme_.colors.panel);
    const bool backdrop = options.backgroundVisible && options.backdropTexture != 0 &&
        options.backdropViewport.width() > 0 && options.backdropViewport.height() > 0;
    WorkspaceStyle style(theme_,scale_,options.backgroundVisible && !backdrop ? background : 0,
                         options.border.value_or(theme_.colors.border));
    style.var(ImGuiStyleVar_WindowPadding,padding);
    style.var(ImGuiStyleVar_WindowRounding,radius);
    style.var(ImGuiStyleVar_WindowBorderSize,options.borderVisible ? m.borderWidth*scale_ : 0.0f);
    pushScrollbarStyle(theme_.scrollbar.hitWidth*scale_);
    ImGui::PushFont(fonts_.get(FontRole::Body),theme_.typography.body);
    const float borderHitPadding = imgui_->WindowsBorderHoverPadding;
    if (options.inputs && options.resizable && !options.fixedSize && !options.autoSize)
        imgui_->WindowsBorderHoverPadding = (std::max)(borderHitPadding,3.5f*scale_);
    const bool draw = ImGui::Begin(label,options.closable ? &visible->second : nullptr,flags);
    imgui_->WindowsBorderHoverPadding = borderHitPadding;
    popScrollbarStyle();
    if (corner != ImGuiMouseCursor_None) ImGui::SetMouseCursor(corner);

    windowOpen_ = true;
    windowOwner_ = imgui_->CurrentWindow;
    if (inspector_) inspectWindow(windowOwner_,title);
    windowOwner_->BgClickFlags &= ~ImGuiWindowBgClickFlags_Move;
    if (managedScroll)
        updateScroll(id,windowOwner_,nextScroll,options.horizontalScroll,true,step);
    windowSerial_ = ++scopeSerial_;
    appWindowFont_ = true;
    appWindowMovable_ = movable;
    if (draw && backdrop) {
        const auto& scene = options.backdropViewport;
        const auto bounds = inset({windowOwner_->Pos,
            {windowOwner_->Pos.x+windowOwner_->Size.x,windowOwner_->Pos.y+windowOwner_->Size.y}},
            windowOwner_->WindowBorderSize);
        Rect body = bounds;
        body.min.y += windowOwner_->TitleBarHeight;
        body.max.x -= windowOwner_->ScrollbarSizes.x;
        body.max.y -= windowOwner_->ScrollbarSizes.y;
        if (body.width() > 0 && body.height() > 0) {
            const auto uv = [&](ImVec2 p) {
                return ImVec2{(std::clamp)((p.x-scene.min.x)/scene.width(),0.0f,1.0f),
                              (std::clamp)((p.y-scene.min.y)/scene.height(),0.0f,1.0f)};
            };
            auto* list = ImGui::GetWindowDrawList();
            list->PushClipRect(windowOwner_->OuterRectClipped.Min,windowOwner_->OuterRectClipped.Max,false);
            const auto corners = windowOwner_->TitleBarHeight > 0 ? ImDrawFlags_RoundCornersBottom : ImDrawFlags_RoundCornersAll;
            list->AddImageRounded(options.backdropTexture,body.min,body.max,uv(body.min),uv(body.max),
                                  ImGui::GetColorU32(IM_COL32_WHITE),radius,corners);
            list->AddRectFilled(body.min,body.max,ImGui::GetColorU32(background),radius,corners);
            list->PopClipRect();
        }
    }
    autoWindowWidth_ = options.autoSize && content.x == 0;
#if AURELIA_IMGUI_DOCKING
    autoWindowWidth_ = autoWindowWidth_ && !ImGui::IsWindowDocked();
#endif
    const float widthLimit = maximum.x > 0 ? (std::min)(maximum.x,viewport->WorkSize.x) : viewport->WorkSize.x;
    autoWindowWidthLimit_ = (std::max)(0.0f,widthLimit-2*padding.x);
    return draw && (!options.closable || visible->second);
}

AureliaContext::DockSpaceScope::DockSpaceScope(AureliaContext& context, const char* id,
                                              const DockSpaceOptions& options)
    : context_(context), lifetime_(context.lifetime_), frame_(context.frameSerial_),
      enabled_(context.beginDockSpace(id,options)) {}

AureliaContext::DockSpaceScope::~DockSpaceScope() noexcept {
    if (!lifetime_.expired() && context_.isCurrentFrame(frame_)) {
        context_.windows_.dockRegion = 0;
        context_.windows_.dockSpaceOpen = false;
    }
}

bool AureliaContext::beginDockSpace(const char* id, const DockSpaceOptions& options) {
    requireFrame();
    if (painting_ || windowOpen_ || layout_.depth() || windows_.dockSpaceOpen)
        throw std::logic_error("Aurelia: dockSpace must be a top-level scope");
    const auto root = stableId(id ? std::string_view(id) : std::string_view{});
#if AURELIA_IMGUI_DOCKING
    if (workspaceFeatures().docking) {
        const auto* viewport = ImGui::GetMainViewport();
        ImVec2 pos = viewport->WorkPos;
        ImVec2 size = viewport->WorkSize;
        if (options.bounds) {
            const auto& bounds = *options.bounds;
            pos.x += bounds.min.x*scale_;
            pos.y += bounds.min.y*scale_;
            size = dimensions(bounds.size(),scale_);
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || size.x <= 0 || size.y <= 0)
                throw std::invalid_argument("Aurelia: invalid dockSpace bounds");
        }
        size.x = (std::max)(size.x,1.0f);
        size.y = (std::max)(size.y,1.0f);
        ImGuiDockNodeFlags flags = ImGuiDockNodeFlags_None;
        if (!options.allowSplit) flags |= ImGuiDockNodeFlags_NoDockingSplit;
        if (!options.allowCentralDocking) flags |= ImGuiDockNodeFlags_NoDockingOverCentralNode;
        if (!options.allowUndock) flags |= ImGuiDockNodeFlags_NoUndocking;
        if (!options.resizeSplitters) flags |= ImGuiDockNodeFlags_NoResize;
        if (options.reset || !ImGui::DockBuilderGetNode(root))
            buildDockLayout(root,pos,size,flags,options,windows_.windowLabel);

        ImGuiWindowClass windowClass{};
        windowClass.ClassId = options.restrictWindows ? root : 0;
        windowClass.DockingAllowUnclassed = !options.restrictWindows;
        char hostName[40];
        ImFormatString(hostName,sizeof(hostName),"##AureliaDockSpace_%08X",root);
        WorkspaceStyle style(theme_,scale_,theme_.colors.background,theme_.colors.border);
        style.var(ImGuiStyleVar_WindowPadding,ImVec2{0,0});
        style.var(ImGuiStyleVar_WindowRounding,0.0f);
        style.var(ImGuiStyleVar_WindowBorderSize,0.0f);
        ImGui::PushFont(fonts_.get(FontRole::Body),theme_.typography.body);
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(size);
        ImGui::SetNextWindowViewport(viewport->ID);
        const bool visible = ImGui::Begin(hostName,nullptr,ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
        ImGui::DockSpace(root,{},visible ? flags : flags | ImGuiDockNodeFlags_KeepAliveOnly,&windowClass);
        ImGui::End();
        ImGui::PopFont();
        windows_.dockRegion = windowClass.ClassId;
        windows_.dockSpaceOpen = true;
        return true;
    }
#else
    (void)root;
    (void)options;
#endif
    windows_.dockSpaceOpen = true;
    return false;
}

WorkspaceFeatures AureliaContext::supportedWorkspaceFeatures() noexcept {
    return {AURELIA_IMGUI_DOCKING != 0,AURELIA_IMGUI_DOCKING != 0};
}

WorkspaceFeatures AureliaContext::workspaceFeatures() const noexcept {
#if AURELIA_IMGUI_DOCKING
    if (imgui_) {
        const auto flags = imgui_->IO.ConfigFlags;
        return {(flags & ImGuiConfigFlags_DockingEnable) != 0,(flags & ImGuiConfigFlags_ViewportsEnable) != 0};
    }
#endif
    return {};
}

void AureliaContext::requireIdleContext() const {
    if (!imgui_ || frameActive_ || imgui_->WithinFrameScope)
        throw std::logic_error("Aurelia: workspace operation requires an idle ImGui context");
}

void AureliaContext::setWorkspaceFeatures(WorkspaceFeatures features) {
    requireIdleContext();
    if (!ownsImGui_) throw std::logic_error("Aurelia: the host configures borrowed ImGui contexts");
#if AURELIA_IMGUI_DOCKING
    auto& flags = imgui_->IO.ConfigFlags;
    flags &= ~(ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_ViewportsEnable);
    if (features.docking) flags |= ImGuiConfigFlags_DockingEnable;
    if (features.multiViewport) flags |= ImGuiConfigFlags_ViewportsEnable;
#else
    if (features.docking || features.multiViewport)
        throw std::logic_error("Aurelia: workspace features require AURELIA_IMGUI_DOCKING");
#endif
}

WorkspaceLayout AureliaContext::saveWorkspaceLayout() const {
    requireIdleContext();
    CurrentContext current(imgui_);
    WorkspaceLayout result;
    std::size_t size = 0;
    const char* ini = ImGui::SaveIniSettingsToMemory(&size);
    result.imguiIni.assign(ini,size);
    result.visibility.reserve(windows_.windowVisibility.size());
    for (const auto& [id,visible] : windows_.windowVisibility) result.visibility.push_back({id,visible});
    std::ranges::sort(result.visibility,{},&WindowVisibility::id);
    return result;
}

void AureliaContext::restoreWorkspaceLayout(const WorkspaceLayout& layout) {
    requireIdleContext();
    decltype(windows_.windowVisibility) visibility;
    visibility.reserve(layout.visibility.size());
    for (const auto& window : layout.visibility) visibility.insert_or_assign(window.id,window.visible);
    CurrentContext current(imgui_);
    struct Geometry { ImGuiWindow* window; ImVec2 pos, size; unsigned optOut; };
    std::vector<Geometry> geometry;
    geometry.reserve(windows_.windowGeometryOptOut.size());
    for (const auto& [id,optOut] : windows_.windowGeometryOptOut)
        if (auto* window = ImGui::FindWindowByID(id))
            geometry.push_back({window,window->Pos,window->SizeFull,optOut});
    ImGui::ClearIniSettings();
    ImGui::LoadIniSettingsFromMemory(layout.imguiIni.c_str(),layout.imguiIni.size());
    for (const auto& saved : geometry) {
        if (saved.optOut & 1u) ImGui::SetWindowPos(saved.window,saved.pos);
        if (saved.optOut & 2u) ImGui::SetWindowSize(saved.window,saved.size);
    }
    windows_.windowVisibility.swap(visibility);
}

void AureliaContext::setWindowVisible(std::string_view id, bool visible) {
    if (!imgui_ || painting_) throw std::logic_error("Aurelia: cannot change window visibility");
    windows_.windowVisibility.insert_or_assign(stableId(id),visible);
}

bool AureliaContext::windowVisible(std::string_view id) const {
    const auto it = windows_.windowVisibility.find(stableId(id));
    return it == windows_.windowVisibility.end() || it->second;
}

} // namespace Aurelia
