#pragma once
#include <Aurelia/Layout/layout.hpp>
#include <Aurelia/Layout/layout_tree.hpp>
#include <Aurelia/controls.hpp>
#include <Aurelia/control_options.hpp>
#include <span>
#include <initializer_list>
#include <optional>
#include <concepts>
#include <bit>
#include <array>
#include <utility>
#include <Aurelia/Renderer/ImGui/renderer.hpp>
#include <Aurelia/animation.hpp>
#include <Aurelia/popup_motion.hpp>
#include <Aurelia/toast.hpp>
#include <Aurelia/window.hpp>
#include <Aurelia/scrollbar.hpp>
#include <Aurelia/Extensions/SVG/Core/svg.hpp>
#include <string>
#include <unordered_map>
#include <memory>
#include <type_traits>
#include <vector>
#include <stdexcept>

struct ImGuiWindow;

namespace Aurelia {

// One instance per independent Aurelia state domain. Use on the host UI thread.
class AureliaContext;
namespace Extensions::Inspector { class Capture; }

struct FrameInfo {
    ImVec2 displaySize, framebufferScale;
    float deltaTime, fps;
    double time;
    int frameIndex;
};

struct WindowInfo {
    ImVec2 position, size, cursorScreenPosition, contentAvailable;
};

// A checked borrow, valid on the UI thread in the originating frame.
class DrawView {
public:
    [[nodiscard]] ImDrawList& native() const;
    void line(ImVec2 start, ImVec2 end, ImU32 color, float thickness = 1) const;
    void rect(Rect bounds, ImU32 color, float rounding = 0, float thickness = 1) const;
    void filledRect(Rect bounds, ImU32 color, float rounding = 0) const;
    void text(ImVec2 position, std::string_view text, ImU32 color) const;
    void svg(const SvgHandle& handle, Rect bounds, ImU32 tint = IM_COL32_WHITE) const;

private:
    friend class AureliaContext;
    DrawView(const AureliaContext&, ImDrawList&, ImGuiWindow*);
    const AureliaContext* context_;
    std::weak_ptr<void> lifetime_;
    ImDrawList* list_;
    ImGuiWindow* window_;
    std::uint64_t frame_;
    int beginCount_;
    int nativeFrame_;
};

struct FlowOptions {
    float gap = 8;
    ImVec2 padding{};
    float height = 0;
    std::span<const Size> columns{};
    std::string_view key{};
};
struct SlotGridOptions {
    std::size_t columns = 1, rows = 1;
    float rowHeight = 32;
    float gap = 8;
    ImVec2 padding{};
    std::string_view key{};
};
struct StyleOptions {
    std::optional<ImU32> accent;
    std::optional<float> rounding;
};
struct TextMeasureOptions {
    float wrapWidth = 0;
    FontRole font = FontRole::Body;
    float fontSize = 0;
};

template<class T> struct SelectItem { T value; std::string_view label; };
template<class T> concept SelectValue = std::integral<T> || std::is_enum_v<T> || std::same_as<T,std::string>;

// Non-owning active context; null outside beginFrame/endFrame.
[[nodiscard]] AureliaContext* GetContext() noexcept;

class AureliaContext {
    class ManagedFrame {
    public:
        explicit ManagedFrame(AureliaContext& ui);
        ~ManagedFrame() noexcept;
        void start();
        ImDrawData& finish();
    private:
        AureliaContext& ui_;
        ImGuiContext* previous_;
        ImGuiContext* target_;
        int nativeFrame_;
    };

public:
    AureliaContext();
    explicit AureliaContext(ImGuiContext* imgui);
    ~AureliaContext() noexcept;

    // Null creates an owned ImGui context. A borrowed context must outlive Aurelia.
    // Initialization preserves the current ImGui context.
    void initialize(ImGuiContext* imgui = nullptr);
    // Call after renderer callbacks finish. During a callback this leaves the context active.
    void shutdown() noexcept;
    [[nodiscard]] ImGuiContext* imguiContext() const noexcept { return imgui_; }
    [[nodiscard]] bool ownsImGuiContext() const noexcept { return ownsImGui_; }

    AureliaContext(const AureliaContext&) = delete;
    AureliaContext& operator=(const AureliaContext&) = delete;
    AureliaContext(AureliaContext&&) = delete;
    AureliaContext& operator=(AureliaContext&&) = delete;

    // Call between ImGui::NewFrame() and ImGui::Render(). Does not call either.
    void beginFrame();
    [[nodiscard]] ImDrawList& drawList() const;
    [[nodiscard]] FrameInfo frameInfo() const;
    void setInspector(Extensions::Inspector::Capture*);
    [[nodiscard]] WindowInfo currentWindow() const;
    [[nodiscard]] ImVec2 mousePosition() const;
    [[nodiscard]] ImVec2 mouseDelta() const;
    [[nodiscard]] bool mouseDown(ImGuiMouseButton button) const;
    [[nodiscard]] bool mousePressed(ImGuiMouseButton button) const;
    [[nodiscard]] bool keyDown(ImGuiKey key) const;
    [[nodiscard]] DrawView background() const;
    [[nodiscard]] DrawView foreground() const;
    [[nodiscard]] DrawView draw() const;
    [[nodiscard]] SvgCache& svg();
    void endFrame();
    // Closes remaining Aurelia scopes without painting their end-of-panel effects.
    // Call before ImGui::EndFrame()/Render(), with the same current ImGui context.
    void cancelFrame() noexcept;

    class FrameScope {
    public:
        explicit FrameScope(AureliaContext& context);
        ~FrameScope() noexcept;
        FrameScope(const FrameScope&) = delete;
        FrameScope& operator=(const FrameScope&) = delete;
    private:
        AureliaContext& context_;
        std::weak_ptr<void> lifetime_;
        std::uint64_t frame_;
    };

    class WindowScope {
    public:
        WindowScope(AureliaContext& context, const char* id, const WindowOptions& options);
        ~WindowScope() noexcept;
        explicit operator bool() const noexcept { return visible_; }
        WindowScope(const WindowScope&) = delete;
        WindowScope& operator=(const WindowScope&) = delete;
    private:
        friend class AureliaContext;
        WindowScope(AureliaContext&, const AppWindowOptions&, const char*);
        AureliaContext& context_;
        std::weak_ptr<void> lifetime_;
        std::uint64_t frame_;
        bool visible_;
        std::uint64_t serial_;
    };

    class PanelScope {
    public:
        PanelScope(AureliaContext& context, const char* id, ImVec2 size = {},
                   ScrollbarOptions scrollbar = {});
        ~PanelScope() noexcept;
        // Paints the end-of-panel effects and propagates any error.
        void finish();
        explicit operator bool() const noexcept { return visible_; }
        PanelScope(const PanelScope&) = delete;
        PanelScope& operator=(const PanelScope&) = delete;
    private:
        friend class AureliaContext;
        PanelScope(AureliaContext&, const ScrollAreaOptions&, const char*);
        AureliaContext& context_;
        std::weak_ptr<void> lifetime_;
        std::uint64_t frame_;
        bool visible_;
        std::uint64_t serial_;
        std::size_t depth_;
        bool open_ = true;
    };

    [[nodiscard]] FrameScope frame() { return FrameScope(*this); }
    [[nodiscard]] WindowScope window(const char* id, const WindowOptions& options) {
        return WindowScope(*this,id,options);
    }
    [[nodiscard]] WindowScope window(const char* id) {
        if (windows_.dockSpaceOpen) return appWindow(id);
        return window(id,WindowOptions{.size={480,320}});
    }
    [[nodiscard]] WindowScope appWindow(const char* title, const AppWindowOptions& options = {}) {
        return WindowScope(*this,options,title);
    }
    template<class Options> requires std::same_as<std::remove_cvref_t<Options>,AppWindowOptions>
    [[nodiscard]] WindowScope window(const char* title, Options&& options) {
        return appWindow(title,options);
    }
    [[nodiscard]] PanelScope panel(const char* id, ImVec2 size = {}, ScrollbarOptions scrollbar = {}) {
        return PanelScope(*this,id,size,scrollbar);
    }
    [[nodiscard]] PanelScope scrollArea(const char* id, const ScrollAreaOptions& options = {}) {
        return PanelScope(*this,options,id);
    }

    class [[nodiscard]] DockSpaceScope {
    public:
        ~DockSpaceScope() noexcept;
        DockSpaceScope(const DockSpaceScope&) = delete;
        DockSpaceScope& operator=(const DockSpaceScope&) = delete;
        explicit operator bool() const noexcept { return enabled_; }
    private:
        friend class AureliaContext;
        DockSpaceScope(AureliaContext&, const char*, const DockSpaceOptions&);
        AureliaContext& context_;
        std::weak_ptr<void> lifetime_;
        std::uint64_t frame_;
        bool enabled_;
    };
    [[nodiscard]] DockSpaceScope dockSpace(const char* id, const DockSpaceOptions& options = {}) {
        return DockSpaceScope(*this,id,options);
    }

    // Set features on an idle owned context. Hosts configure borrowed ImGui contexts.
    [[nodiscard]] static WorkspaceFeatures supportedWorkspaceFeatures() noexcept;
    [[nodiscard]] WorkspaceFeatures workspaceFeatures() const noexcept;
    void setWorkspaceFeatures(WorkspaceFeatures features);
    [[nodiscard]] WorkspaceLayout saveWorkspaceLayout() const;
    void restoreWorkspaceLayout(const WorkspaceLayout& layout);
    void setWindowVisible(std::string_view stableId, bool visible);
    [[nodiscard]] bool windowVisible(std::string_view stableId) const;

    // Call inside a scroll area. Position and alignment use content units and [0,1].
    [[nodiscard]] ScrollState scrollState() const;
    void scrollToPosition(ImVec2 position, bool smooth = true);
    void scrollToTop(bool smooth = true);
    void scrollToBottom(bool smooth = true);
    // Uses the last submitted item in this scroll area (native or Aurelia).
    void scrollToItem(float alignment = 0.5f);

    template<std::invocable F> void frame(F&& body) {
        auto scope = frame();
        std::invoke(std::forward<F>(body));
    }

    // Backend hooks and UI run synchronously on the calling UI thread. The
    // submission hook borrows DrawData until the next native NewFrame().
    template<std::invocable Prepare, std::invocable<AureliaContext&> Body,
             std::invocable<ImDrawData&> Submit>
    void renderFrame(Prepare&& prepare, Body&& body, Submit&& submit) {
        ManagedFrame managed(*this);
        std::invoke(std::forward<Prepare>(prepare));
        managed.start();
        std::invoke(std::forward<Body>(body), *this);
        std::invoke(std::forward<Submit>(submit), managed.finish());
    }
    template<std::invocable F> void window(const char* name,F&& body) {
        if (auto scope = window(name); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void window(const char* name, const WindowOptions& options, F&& body) {
        if (auto scope = window(name,options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void appWindow(const char* title, const AppWindowOptions& options, F&& body) {
        if (auto scope = appWindow(title,options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void appWindow(const char* title, F&& body) {
        appWindow(title,{},std::forward<F>(body));
    }
    template<class Options, std::invocable F>
        requires std::same_as<std::remove_cvref_t<Options>,AppWindowOptions>
    void window(const char* title, Options&& options, F&& body) {
        appWindow(title,options,std::forward<F>(body));
    }
    template<std::invocable F> void dockSpace(const char* name, const DockSpaceOptions& options, F&& body) {
        auto scope = dockSpace(name,options);
        std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void dockSpace(const char* name, F&& body) {
        dockSpace(name,{},std::forward<F>(body));
    }
    template<std::invocable F> void scrollArea(const char* name, const ScrollAreaOptions& options, F&& body) {
        if (auto scope = scrollArea(name,options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void scrollArea(const char* name, F&& body) {
        scrollArea(name,{},std::forward<F>(body));
    }
    template<std::invocable F> void panel(const char* name, ImVec2 size, ScrollbarOptions bars, F&& body) {
        if (auto scope = panel(name,size,bars); scope) {
            std::invoke(std::forward<F>(body));
            scope.finish();
        }
    }
    template<std::invocable F> void panel(const char* name, F&& body) {
        panel(name,{}, {},std::forward<F>(body));
    }

    class [[nodiscard]] Scope {
    public:
        ~Scope() noexcept;
        Scope(Scope&& other) noexcept;
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        explicit operator bool() const noexcept { return visible_; }
    private:
        friend class AureliaContext;
        Scope(AureliaContext&,std::uint64_t,bool);
        AureliaContext* context_;
        std::weak_ptr<void> lifetime_;
        std::uint64_t serial_;
        bool visible_;
    };
    [[nodiscard]] Scope id(std::string_view value);
    [[nodiscard]] Scope id(std::uint64_t value);
    template<class T> requires std::is_enum_v<T>
    [[nodiscard]] Scope id(T value) { return id(static_cast<std::uint64_t>(value)); }
    [[nodiscard]] Scope disabled(bool value = true);
    [[nodiscard]] Scope style(StyleOptions options);
    [[nodiscard]] Scope font(FontRole role);
    [[nodiscard]] Scope clip(Rect bounds, bool input = true);
    [[nodiscard]] Scope dragRegion(std::string_view id);
    [[nodiscard]] Scope row(FlowOptions options = {});
    [[nodiscard]] Scope column(FlowOptions options = {});
    [[nodiscard]] Scope grid(SlotGridOptions options);
    [[nodiscard]] Scope measured(const Layout::TreeResult& result);
    [[nodiscard]] Scope cell(std::size_t index);

    template<class T, std::invocable F> void id(T&& value,F&& body) {
        auto scope = id(std::forward<T>(value)); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void disabled(bool value,F&& body) {
        auto scope = disabled(value); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void style(StyleOptions options,F&& body) {
        auto scope = style(options); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void font(FontRole role,F&& body) {
        auto scope = font(role); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void clip(Rect bounds,bool input,F&& body) {
        auto scope = clip(bounds,input); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void clip(Rect bounds,F&& body) {
        auto scope = clip(bounds); std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void dragRegion(std::string_view id, F&& body) {
        auto scope = dragRegion(id);
        std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void row(FlowOptions options,std::initializer_list<Size> columns,F&& body) {
        options.columns = std::span<const Size>(columns);
        row(options,std::forward<F>(body));
    }
    template<std::invocable F> void row(FlowOptions options,F&& body) {
        if (auto scope = row(options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void column(FlowOptions options,F&& body) {
        if (auto scope = column(options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void grid(SlotGridOptions options,F&& body) {
        if (auto scope = grid(options); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void measured(const Layout::TreeResult& layout,F&& body) {
        if (auto scope = measured(layout); scope) std::invoke(std::forward<F>(body));
    }
    template<std::invocable F> void cell(std::size_t index,F&& body) {
        if (auto scope = cell(index); scope) std::invoke(std::forward<F>(body));
    }
    [[nodiscard]] Rect layoutArea();
    [[nodiscard]] ImVec2 measureText(std::string_view value,TextMeasureOptions options = {}) const;
    [[nodiscard]] ImVec2 measureButton(std::string_view label,ButtonOptions options = {}) const;
    void heading(std::string_view value) { text(value,FontRole::Heading); }
    void caption(std::string_view value) { text(value,FontRole::Small); }

    // Explicit-context forms of the global Draw overloads. Geometry-only Draw
    // remains decorative; keyed Draw returns the frame's interaction snapshot.
    template<auto Spec, typename Geometry, typename Paint, typename... Extras>
        requires (std::is_same_v<Geometry,Rect> || std::is_same_v<Geometry,Circle> ||
                  std::is_same_v<Geometry,Triangle> || std::is_same_v<Geometry,TextGeometry>)
    void Draw(const Geometry& geometry, Paint paint, Extras... extras) {
        requireFrame();
        if (GetContext() != this) throw std::logic_error("Aurelia: inactive Draw context");
        DrawTo<Spec>(drawList(), geometry, paint, extras...);
    }

    template<auto Spec, typename Geometry, typename Paint, typename... Extras>
    [[nodiscard]] Widget Draw(const char* key, const Geometry& geometry, Paint paint, Extras... extras) {
        requireFrame();
        if (GetContext() != this) throw std::logic_error("Aurelia: inactive Draw context");
        return Aurelia::Draw<Spec>(key, geometry, paint, extras...);
    }

    // Must be inside an ImGui::Begin() window, or an already-open Aurelia panel.
    // A false return still requires endPanel(), as with ImGui::BeginChild().
    [[nodiscard]] bool beginPanel(const char* id, ImVec2 size = {},
                                  ScrollbarOptions scrollbar = {});
    void endPanel();

    // A decorated floating ImGui window. For draggable windows options.bounds.min
    // initializes the location; user movement persists in this context and only
    // the dedicated header can start a drag. Even false requires endWindow().
    [[nodiscard]] bool beginWindow(const char* id, const WindowOptions& options);
    void endWindow();

    Response button(const char* label);
    Response button(const char* label, ButtonOptions options);
    void icon(const SvgHandle& handle, SvgIconOptions options = {});
    Response iconButton(const char* label, const SvgHandle& handle, SvgButtonOptions options = {});
    Response checkbox(const char* label, bool& value);
    void progressBar(float fraction, std::string_view label = {});
    void spacer(float height);
    void separator();
    void sectionHeader(std::string_view title, std::string_view description = {});
    void tooltip(std::string_view message);
    Response toggle(const char* label, bool* value);
    Response selectionRow(const char* label, bool selected);

    // Returns true when the application-owned value changes. No pointer is retained.
    Response textInput(const char* label, std::string* value, TextInputOptions options);
    Response textInput(const char* label, std::string* value,
                                 std::size_t maxBytes = 256, bool disabled = false) {
        TextInputOptions o{}; o.maxBytes = maxBytes; o.disabled = disabled;
        return textInput(label, value, o);
    }
    Response slider(const char* label, float* value, float minimum,
                              float maximum, SliderOptions options);
    Response slider(const char* label, float* value, float minimum,
                              float maximum, bool disabled = false) {
        SliderOptions o{}; o.disabled = disabled; return slider(label,value,minimum,maximum,o);
    }
    Response rangeSlider(const char* label, float* low, float* high,
                                   float minimum, float maximum, RangeSliderOptions options);
    Response rangeSlider(const char* label, float* low, float* high,
                                   float minimum, float maximum, bool disabled = false) {
        RangeSliderOptions o{}; o.disabled = disabled;
        return rangeSlider(label,low,high,minimum,maximum,o);
    }
    Response enumSelect(const char* label, int* selected,
                                  std::span<const char* const> items, EnumSelectOptions options);
    Response enumSelect(const char* label, int* selected,
                                  std::span<const char* const> items, bool disabled = false) {
        EnumSelectOptions o{}; o.disabled = disabled;
        return enumSelect(label, selected, items, o);
    }
    Response enumSelect(const char* label, int* selected,
                                  std::initializer_list<const char*> items, EnumSelectOptions options) {
        return enumSelect(label, selected,
                          std::span<const char* const>{items.begin(),items.size()}, options);
    }
    Response enumSelect(const char* label, int* selected,
                                  std::initializer_list<const char*> items, bool disabled = false) {
        return enumSelect(label, selected,
                          std::span<const char* const>{items.begin(),items.size()}, disabled);
    }
    // RGBA channels are finite and normalized. The application owns the color.
    Response colorPicker(const char* label, ImVec4& rgba, ColorPickerOptions options = {});
    // Open from a widget response. The callback runs in a themed popup with its own layout.
    bool popup(WidgetID trigger, bool open, const std::function<void()>& body,
               ImVec2 size = {360, 360}, float motionSeconds = 0.16f);
    Response keybind(const char* label, ImGuiKey* key, KeybindOptions options);
    Response keybind(const char* label, ImGuiKey* key, bool disabled = false) {
        KeybindOptions o{}; o.disabled = disabled; return keybind(label,key,o);
    }
    Response toggle(const char* label, bool& value) { return toggle(label,&value); }
    Response textInput(const char* label, std::string& value, TextInputOptions options = {}) {
        return textInput(label,&value,options);
    }
    Response slider(const char* label, float& value, SliderOptions options = {}) {
        return slider(label,&value,options.min,options.max,options);
    }
    Response rangeSlider(const char* label, float& low, float& high, RangeSliderOptions options = {}) {
        return rangeSlider(label,&low,&high,options.min,options.max,options);
    }
    Response keybind(const char* label, ImGuiKey& key, KeybindOptions options = {}) {
        return keybind(label,&key,options);
    }

    template<SelectValue T>
    Response select(const char* label, T& value,
                    std::span<const SelectItem<std::type_identity_t<T>>> items,
                    EnumSelectOptions options = {}) {
        if (items.size() > 4096) throw std::invalid_argument("Aurelia: too many choices");
        requireFrame();
        int index = -1;
        std::array<int,32> localTable;
        const auto fitsLocal = items.size() <= 16;
        auto tableSize = std::bit_ceil((std::max)(std::size_t(2),items.size()*2));
        if (!fitsLocal) editing_.selectScratch.assign(tableSize,-1);
        else std::fill_n(localTable.begin(),tableSize,-1);
        auto* table = fitsLocal ? localTable.data() : editing_.selectScratch.data();
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& item = items[i];
            auto slot = std::hash<T>{}(item.value) & (tableSize-1);
            while (table[slot] != -1) {
                if (items[static_cast<std::size_t>(table[slot])].value == item.value)
                    throw std::invalid_argument("Aurelia: duplicate choice value");
                slot = (slot+1) & (tableSize-1);
            }
            table[slot] = static_cast<int>(i);
            if (item.value == value) index = static_cast<int>(i);
        }
        return selectIndex(label,index,items.data(),items.size(),
            [](const void* data, std::size_t i) { return static_cast<const SelectItem<T>*>(data)[i].label; },
            options,&value,[](void* destination,const void* data,std::size_t i) {
                *static_cast<T*>(destination) = static_cast<const SelectItem<T>*>(data)[i].value;
            });
    }
    template<SelectValue T>
    Response select(const char* label, T& value,
                    std::initializer_list<SelectItem<std::type_identity_t<T>>> items,
                    EnumSelectOptions options = {}) {
        return select(label,value,std::span<const SelectItem<T>>(items),options);
    }

    [[nodiscard]] bool isCapturingKeybind() const noexcept { return editing_.capturingKeybind != 0; }
    void notify(std::string_view text, float seconds = 2.0f);
    void notify(std::string_view text, float seconds, ToastTone tone);
    void drawNotifications(Rect viewport);
    [[nodiscard]] const ToastManager& notifications() const noexcept { return notifications_; }

    template<class Method, class T>
    [[nodiscard]] T animate(WidgetID id, std::string_view property, T target,
                            const typename Method::Config& config = {}) {
        requireFrame();
        return animations_.animate<Method>(id,property,target,config);
    }
    template<class Method, class T>
    [[nodiscard]] T animate(const Widget& widget, std::string_view property, T target,
                            const typename Method::Config& config = {}) {
        return animate<Method>(widget.id,property,target,config);
    }
    [[nodiscard]] const AnimationStore& animations() const noexcept { return animations_; }
    // Pure popup lifecycle for custom painters; does not call ImGui::OpenPopup,
    // manage focus or render an exiting popup. At most once per ID per frame.
    [[nodiscard]] Popup::Motion popupMotion(WidgetID id, bool wantsOpen,
                                            float durationSeconds = 0.16f) {
        requireFrame();
        return popupMotions_.update(id.value, wantsOpen, durationSeconds, theme_.motion.enabled);
    }
    void text(std::string_view value, FontRole role = FontRole::Body, float fontSize = 0.0f);
    void textWrapped(std::string_view value, FontRole role = FontRole::Body, float fontSize = 0.0f);

    void setTheme(const Theme& theme);
    [[nodiscard]] const Theme& theme() const noexcept { return theme_; }

    // set = reset to defaults, then apply nonempty slots. override = change only nonempty slots.
    void setRenderers(const RendererRegistry& renderers);
    void overrideRenderers(const RendererRegistry& renderers);
    [[nodiscard]] const RendererRegistry& renderers() const noexcept { return renderers_; }

    // Controls layout / decoration only. Align ImGui::GetStyle().FontScaleDpi separately.
    void setScale(float scale);
    [[nodiscard]] float scale() const noexcept { return scale_; }

    [[nodiscard]] FontManager& fonts() noexcept { return fonts_; }
    [[nodiscard]] const FontManager& fonts() const noexcept { return fonts_; }

private:
    friend Widget RegisterDrawWidget(const char*, Rect, Rect, bool, bool);
    friend class DrawView;
    friend void DrawTo(ImDrawList&, const SvgHandle&, Rect, ImU32);
    struct InputResult {
        Response response{};
        bool pressed = false;
        bool disabled = false;
        [[nodiscard]] InteractionState interaction() const noexcept {
            return {response.hovered,response.active,response.focused};
        }
    };
    // Share ID validation across widgets, native inputs and keyed Draw.
    void validateWidgetKey(const char* key) const;
    void insertWidgetId(ImGuiID id);
    [[nodiscard]] ImGuiID claimWidgetId(const char* key);
    [[nodiscard]] InputResult registerInput(const char* key, Rect hitBounds,
                                             bool interactive = true, bool disabled = false,
                                             bool stockFocus = false);
    [[nodiscard]] Widget registerDrawWidget(const char* key, Rect bounds, Rect hitBounds,
                                            bool interactive, bool disabled);
    using ChoiceLabel = std::string_view(*)(const void*,std::size_t);
    using ChoiceAssign = void(*)(void*,const void*,std::size_t);
    Response selectIndex(const char*,int&,const void*,std::size_t,ChoiceLabel,EnumSelectOptions,
                         void* destination = nullptr,ChoiceAssign assign = nullptr);
    void captureInputResponse(Response& response, const Rect* logicalBounds, bool remember);
    [[nodiscard]] Response snapshot(ImGuiID id, Rect bounds, bool remember = true);
    [[nodiscard]] bool effectivelyDisabled() const;
    void dragCommit(Response& response, bool disabled, float& first, float* second,
                    float startFirst, float startSecond, bool immediate, bool started);
    [[nodiscard]] std::optional<float> numericEditor(ImGuiID owner, const char* tag,
        Rect field, float current, float minimum, float maximum, int decimals,
        bool disabled, const ControlAppearance& appearance, Response& response);
    void textItem(std::string_view value, FontRole role, float fontSize, bool wrap);
    Response toggleItem(const char* label, bool* value, bool checkbox);
    [[nodiscard]] bool isCurrentFrame(std::uint64_t frame) const noexcept;
    void closePanel() noexcept;
    void requireFrame() const;
    void requirePanel();
    void prepareItem();
    [[nodiscard]] bool inputDiffersFromOriginal(std::string_view value) const;
    enum class ScopeKind { Id, Disabled, Style, Font, Clip, DrawClip, Flow, Slots, Cell, DragRegion };
    struct ScopeState;
    struct ScopedState;
    ScopeState& openScope(ScopeKind kind,std::string_view key = {});
    void finishScope(std::uint64_t serial) noexcept;
    void unwindWindowScopes() noexcept;
    void finishDragRegion() noexcept;
    [[nodiscard]] bool beginAppWindow(const char*, const AppWindowOptions&);
    [[nodiscard]] ImGuiMouseCursor resizeTopCorner(ImGuiID, ImVec2 minimum, ImVec2 maximum);
    [[nodiscard]] bool beginDockSpace(const char*, const DockSpaceOptions&);
    [[nodiscard]] bool beginScrollArea(const char*, const ScrollAreaOptions&);
    void routeScrollWheel();
    [[nodiscard]] ImVec2 prepareScroll(ImGuiID, bool horizontal, bool vertical, bool smooth);
    void updateScroll(ImGuiID, ImGuiWindow*, ImVec2 next, bool horizontal, bool vertical, float step);
    void pushScrollbarStyle(float width) const;
    static void popScrollbarStyle();
    void requireIdleContext() const;
    [[nodiscard]] Scope flow(FlowOptions options, bool horizontal);
    ImVec2 textMetrics(std::string_view,FontRole,float,bool,float width = 0) const;
    [[nodiscard]] ImVec2 buttonMetrics(std::string_view, ButtonOptions, float leadingWidth = 0) const;
    Response buttonItem(const char*, ButtonOptions, float leadingWidth, Rect* drawnBounds);
    [[nodiscard]] Rect iconBounds(ImVec2 size);
    std::shared_ptr<void> lifetime_;
    Extensions::Inspector::Capture* inspector_ = nullptr;
    void inspectItem(std::string_view, Rect, const Response&) const noexcept;
    void inspectWindow(ImGuiWindow*, std::string_view label = {}) const noexcept;
    std::shared_ptr<SvgCache> svg_;
    void (*discardSvgFrame_)(SvgCache&, int) noexcept = nullptr;
    std::unique_ptr<ScopedState> scoped_;
    std::optional<FontRole> scopedFont_;
    bool rootLayout_ = false;
    bool autoWindowWidth_ = false;
    float autoWindowWidthLimit_ = 0;
    bool appWindowFont_ = false;
    bool appWindowMovable_ = false;
    unsigned slotSequence_ = 0;
    template<class Data>
    void paint(const std::function<void(PaintContext&,const Data&)>& renderer,
               PaintContext& context, const std::type_identity_t<Data>& data) {
        struct Restore {
            bool& flag;
            bool prior;
            ~Restore() { flag = prior; }
        } restore{painting_,painting_};
        painting_ = true;
        renderer(context,data);
    }
    [[nodiscard]] PaintContext paintContext() const;
    [[nodiscard]] static std::string_view visibleLabel(const char* label);

    ImGuiContext* imgui_ = nullptr;
    bool ownsImGui_ = false;
    bool frameActive_ = false;
    std::uint64_t frameSerial_ = 0;
    bool windowOpen_ = false;
    ImGuiWindow* windowOwner_ = nullptr;
    std::uint64_t scopeSerial_ = 0, windowSerial_ = 0;
    struct WindowDragState { ImVec2 position{}; ImVec2 size{}; bool dragging = false; std::uint64_t lastSeen = 0; ImVec2 grabOffset{}; };
    struct CornerResize {
        ImGuiID window = 0, grip = 0;
        ImVec2 position{}, size{}, mouse{};
        bool left = false;
    };
    struct PanelScrollState {
        float target = 0.0f;
        float opacity = 0.0f;
        float thickness = 0.0f;
        bool initialized = false;
        bool dragging = false;
        std::uint64_t lastSeen = 0;
    };
    struct PanelScrollFrame {
        ImGuiID id = 0;
        ScrollbarOptions options{};
        bool visible = false;
        std::uint64_t serial = 0;
        ImGuiWindow* owner = nullptr;
        bool scrollArea = false;
    };
    struct ScrollAreaState {
        ImGuiWindow* owner = nullptr;
        ImVec2 target{}, precise{};
        bool horizontal = false, vertical = true;
        float step = 0;
        std::uint64_t lastSeen = 0;
    };
    [[nodiscard]] const ScrollAreaState& currentScrollArea() const;
    struct ItemSnapshot;
    std::unique_ptr<ItemSnapshot> lastItem_;
    struct DragEdit { ImGuiID id = 0; float first = 0, second = 0; bool cancelled = false; std::uint64_t seen = 0; };
    struct NumericEdit { std::string text; bool wasActive = false; std::uint64_t lastSeen = 0; };
    struct FrameWidgetIds;
    std::unique_ptr<FrameWidgetIds> frameWidgetIds_;
    float scale_ = 1.0f;
    Theme theme_{};
    FontManager fonts_{};
    LayoutSystem layout_{};
    RendererRegistry renderers_ = makeDefaultRenderers();
    bool painting_ = false;
    AnimationStore animations_{};
    Popup::MotionStore popupMotions_{};
    struct WindowState {
        std::unordered_map<std::string, WindowDragState> windowDragStates{};
        std::unordered_map<ImGuiID,bool> windowVisibility;
        std::unordered_map<ImGuiID,unsigned> windowGeometryOptOut;
        std::string windowLabel;
        CornerResize cornerResize;
        bool dockSpaceOpen = false;
        ImGuiID dockRegion = 0;
    } windows_;
    struct ScrollStorage {
        std::unordered_map<ImGuiID,ScrollAreaState> scrollAreas;
        std::unordered_map<ImGuiID, PanelScrollState> panelScrollStates{};
        std::vector<PanelScrollFrame> panelScrollFrames{};
    } scroll_;
    struct ControlState {
        DragEdit dragEdit;
        std::vector<int> selectScratch;
        std::vector<char> textScratch;
        ImGuiID activeSelect = 0;
        std::uint64_t selectFrame = 0;
        ImGuiID capturingKeybind = 0;
        bool keybindSeenThisFrame = false;
        ImGuiID rangeActiveId = 0;
        ImGuiID rangeKeyboardId = 0;
        Controls::Handle rangeActiveHandle = Controls::Handle::Low;
        std::unordered_map<ImGuiID, NumericEdit> numericEdits{};
        ImGuiID colorHueOwner = 0;
        float colorHue = 0;
        std::string colorHex;
        bool colorHexActive = false;
    } editing_;
    ToastManager notifications_{};
};

using Context = AureliaContext;

} // namespace Aurelia

namespace Aurelia {
// Convenience form uses the currently active AureliaContext.
template<class Method, class T>
[[nodiscard]] T Animate(const Widget& widget, std::string_view property, T target,
                        const typename Method::Config& config = {}) {
    auto* context = GetContext();
    if (!context) throw std::logic_error("Aurelia: Animate requires an active context");
    return context->animate<Method>(widget,property,target,config);
}
template<class Method, class T>
[[nodiscard]] T Animate(WidgetID id, std::string_view property, T target,
                        const typename Method::Config& config = {}) {
    auto* context = GetContext();
    if (!context) throw std::logic_error("Aurelia: Animate requires an active context");
    return context->animate<Method>(id,property,target,config);
}
} // namespace Aurelia
