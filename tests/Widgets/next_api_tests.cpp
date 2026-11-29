#include <aurelia.hpp>
#include <imgui_internal.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <type_traits>

using namespace Aurelia;

namespace {
enum class Quality { Fast, Balanced, Complete };
constexpr SelectItem<Quality> choices[]{{Quality::Fast,"Same"},{Quality::Complete,"Same"}};

template<class E, class F>
bool rejects(F&& fn) {
    try { fn(); } catch (const E&) { return true; }
    return false;
}
}

int main() {
    static_assert(std::is_trivially_copyable_v<Response> && sizeof(Response) <= 16);
    static_assert(!std::is_convertible_v<Response,bool>);
    static_assert(!std::is_copy_constructible_v<Context::Scope>);
    static_assert(std::is_move_constructible_v<Context::Scope>);

    Context ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.DisplaySize={900,650};
    io.DeltaTime=1.0f/60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    const WindowOptions options{.bounds={{20,20},{690,600}},.draggable=false};
    const auto render = [&](auto&& fn) {
        ImGui::NewFrame();
        ui.frame([&] { ui.window("Next API",options,fn); });
        ImGui::Render();
        assert(ImGui::GetDrawData()->Valid);
    };

    WidgetID ids[2]{};
    bool checked=false;
    Quality quality=Quality::Balanced;
    int value=7;
    std::string name="missing";
    int callbacks=0;
    ImVec2 left{}, right{}, rowA{}, rowB{};
    Rect expected{};
    ImVec2 action{}, sliderMouse{}, sliderLeft{};
    const auto defaults=makeDefaultRenderers();
    RendererRegistry renderers{};
    renderers.button=[&](PaintContext& ctx,const ButtonPaintData& data) {
        if (data.label=="Left") left=data.bounds.min;
        if (data.label=="Right") right=data.bounds.min;
        if (data.label=="Row A") rowA=data.bounds.min;
        if (data.label=="Row B") rowB=data.bounds.min;
        if (data.label=="Apply") {
            action={data.bounds.min.x+20,data.bounds.min.y+12};
            assert(data.bounds.size().x==expected.size().x && data.bounds.size().y==expected.size().y);
        }
        defaults.button(ctx,data);
        if (data.label=="Apply") ImGui::Dummy({1,1}); // deliberately overwrite LastItem
    };
    renderers.slider=[&](PaintContext& ctx,const SliderPaintData& data) {
        sliderLeft={data.bounds.min.x+30,data.bounds.max.y-9};
        sliderMouse={data.bounds.max.x-28,data.bounds.max.y-9};
        defaults.slider(ctx,data);
    };
    ui.setRenderers(renderers);

    render([&] {
        ++callbacks;
        ui.panel("API",[&] {
            ++callbacks;
            ui.id(std::uint64_t{9},[&] { ids[0]=ui.button("Repeated").id; });
            ui.id((std::uint64_t{1}<<32)+9,[&] { ids[1]=ui.button("Repeated").id; });
            assert(ids[0] && ids[1] && ids[0]!=ids[1]);
            ui.button("Duplicate action");
            const auto nativeId=ImGui::GetItemID();
            const auto scopeId=ImGui::GetID("Sentinel");
            assert(rejects<std::logic_error>([&] { ui.button("Duplicate action"); }));
            assert(ImGui::GetItemID()==nativeId && ImGui::GetID("Sentinel")==scopeId);
            auto original=ui.id("move");
            auto moved=std::move(original);
            assert(!original && moved);
            assert(!ui.select("Missing",quality,choices).changed && quality==Quality::Balanced);
            assert(!ui.select("Empty",value,{}).changed && value==7);
            assert(!ui.select("String",name,{{std::string("value"),"Value"}}));
            assert(rejects<std::invalid_argument>([&] {
                ui.select("Duplicate",value,{{1,"One"},{1,"Another"}});
            }));

            ui.row({.gap=10,.height=45},{Size::fill(),Size::fixed(130)},[&] {
                ui.cell(1,[&] { ui.button("Right"); });
                assert(rejects<std::logic_error>([&] { auto duplicate=ui.cell(1); }));
                assert(rejects<std::out_of_range>([&] { auto invalid=ui.cell(2); }));
                ui.cell(0,[&] { ui.button("Left"); });
            });
            assert(left.x < right.x && left.y == right.y);
            const auto clip = ui.layoutArea();
            const auto previousAccent=ui.theme().colors.accent;
            assert(rejects<std::runtime_error>([&] {
                ui.style({.accent=0,.rounding=0.0f},[&] {
                    assert(ui.theme().colors.accent==0);
                    ui.font(FontRole::Title,[&] {
                        ui.clip(clip,[&] {
                            ui.disabled(true,[&] { throw std::runtime_error("unwind"); });
                        });
                    });
                });
            }));
            assert(ui.theme().colors.accent==previousAccent);
            ui.column({.gap=4},[&] {
                ui.row({.gap=8},[&] { ui.button("Row A"); ui.button("Row B"); });
            });
            assert(rowA.x < rowB.x && rowA.y == rowB.y);
            ui.grid({.columns=2,.rows=1,.rowHeight=60},[&] {
                ui.cell(1,[&] { ui.text("Grid"); });
            });
            Layout::LayoutNode root{.id=1,.kind=Layout::NodeKind::Row};
            root.children={{.id=2,.intrinsic={80,32}},{.id=3,.intrinsic={90,32}}};
            ui.measured(Layout::layoutTree(root,ui.layoutArea()),[&] {
                ui.cell(1,[&] { ui.text("Measured"); });
                ui.cell(0,[&] { ui.text("Content"); });
            });
        });
    });
    assert(callbacks == 2);
    render([&] {
        ImGui::Begin("External");
        assert(rejects<std::logic_error>([&] { ui.endWindow(); }));
        ImGui::End();
    });

    float level=0.2f;
    for (int frame=0; frame<19; ++frame) {
        if (frame==1 || frame==4 || frame==7 || frame==15) {
            const auto pos=frame==7 ? action : sliderMouse;
            io.AddMousePosEvent(pos.x,pos.y);
        }
        if (frame==10) io.AddMousePosEvent(sliderLeft.x,sliderLeft.y);
        if (frame==12) io.AddKeyEvent(ImGuiKey_Escape,true);
        if (frame==13) io.AddKeyEvent(ImGuiKey_Escape,false);
        if (frame==2 || frame==5 || frame==8 || frame==11 || frame==16) io.AddMouseButtonEvent(0,true);
        if (frame==3 || frame==6 || frame==9 || frame==13 || frame==17) io.AddMouseButtonEvent(0,false);
        render([&] {
            ui.panel("Controls",[&] {
                const auto before=ui.animations().size();
                const auto native=ImGui::GetItemID();
                const auto size=ui.measureButton("Apply");
                assert(ImGui::GetItemID()==native && ui.animations().size()==before);
                expected={{0,0},size};
                const auto button=ui.button("Apply");
                assert(button.clicked==(frame==9) && !button.changed);
                if (frame==8) assert(button.activated && button.active);
                if (frame==9) assert(button.deactivated);
                ui.tooltip("Logical Apply target");
                const auto slider=ui.slider("Volume",level,{.editable=false});
                assert(!slider.clicked);
                assert(slider.changed==(frame==2 || frame==11 || frame==12));
                assert(slider.committed==(frame==3));
                if (frame==2 || frame==16) assert(slider.activated && slider.active);
                if (frame==3 || frame==17) assert(slider.deactivated && !slider.active);
                const auto area=ui.layoutArea();
                ui.clip({area.min,area.min},[&] {
                    assert(!ui.button("Clipped").visible);
                });
                ui.disabled(true,[&] {
                    ui.disabled(false,[&] {
                        const auto response=ui.checkbox("Disabled",checked);
                        assert(response.visible && !response.active && !response.focused && !response.changed);
                    });
                });
                ImGui::BeginDisabled();
                ui.disabled(false,[&] { assert(!ui.checkbox("Host disabled",checked)); });
                ImGui::EndDisabled();
            });
        });
    }
    assert(!checked);

    io.ConfigInputTrickleEventQueue = false;
    for (std::size_t capacity : {256u,4096u}) {
        std::string text = "A";
        ImVec2 field{};
        for (int i=0; i<10; ++i) {
            if (i==1 || i==5) {
                io.AddMousePosEvent(field.x,field.y);
                io.AddMouseButtonEvent(0,true);
            }
            if (i==2 || i==6) {
                io.AddMouseButtonEvent(0,false);
                io.AddInputCharactersUTF8(i==2 ? "B" : "C");
            }
            if (i==3) io.AddKeyEvent(ImGuiKey_Enter,true);
            if (i==4) io.AddKeyEvent(ImGuiKey_Enter,false);
            if (i==7) io.AddKeyEvent(ImGuiKey_Escape,true);
            if (i==8) io.AddKeyEvent(ImGuiKey_Escape,false);
            render([&] {
                ui.panel("Text input",[&] {
                    const auto response = ui.textInput("Edit",&text,{.maxBytes=capacity});
                    const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
                    field={b.x-8,(a.y+b.y)*0.5f};
                    if (response.changed != (i==2 || i==6 || i==7) || response.committed != (i==3)) {
                        std::fprintf(stderr,"text frame %d: changed=%d committed=%d active=%d value=%s\n",
                            i,response.changed,response.committed,response.active,text.c_str());
                        std::exit(1);
                    }
                    assert(!response.clicked);
                });
            });
        }
        assert(text == "AB");
        // Give the next fixture an independent click sequence.
        const float step = io.DeltaTime;
        io.DeltaTime = io.MouseDoubleClickTime + step;
        render([] {});
        io.DeltaTime = step;
    }

    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigNavCursorVisibleAlways = true;
    io.AddMousePosEvent(-100,-100);
    Response first{}, second{}, selection{};
    quality=Quality::Fast;
    for (int i=0; i<17; ++i) {
        if (i==4 || i==6) io.AddKeyEvent(ImGuiKey_Tab,true);
        if (i==5 || i==7) io.AddKeyEvent(ImGuiKey_Tab,false);
        if (i==8 || i==14) io.AddKeyEvent(ImGuiKey_Enter,true);
        if (i==9 || i==15) io.AddKeyEvent(ImGuiKey_Enter,false);
        if (i==12) io.AddKeyEvent(ImGuiKey_DownArrow,true);
        if (i==13) io.AddKeyEvent(ImGuiKey_DownArrow,false);
        render([&] {
            ui.panel("Keyboard",[&] {
                ui.row({.gap=10,.height=45},{Size::fill(),Size::fixed(130)},[&] {
                    ui.cell(1,[&] {
                        if (i==1) ImGui::SetKeyboardFocusHere();
                        const auto region=ui.layoutArea();
                        ui.clip(i==3 ? Rect{region.min,region.min} : region,
                                [&] { first=ui.button("First submitted"); });
                    });
                    ui.cell(0,[&] { second=ui.button("Second submitted"); });
                });
                selection=ui.select("Quality",quality,choices);
            });
        });
        if (i==2) assert(first.visible && first.focused && !second.focused);
        if (i==3) assert(!first.visible && first.focused);
        if (i==5) assert(!first.focused && second.focused);
        if (i==7) assert(!second.focused && selection.focused);
        if (i==9) assert(selection.active);
        if (i==14) assert(selection.changed && selection.committed && quality==Quality::Complete);
    }

    Rect selectField{}, checkboxHit{};
    bool labelClicked=false;
    static constexpr SelectItem<int> dropdown[]{{0,"One"},{1,"Two"},{2,"Three"},{3,"Four"},{4,"Five"}};
    int selected=0;
    for (int i=0;i<17;++i) {
        if (i==2 || i==7 || i==10) io.AddMousePosEvent(selectField.min.x+8,selectField.min.y+6);
        if (i==5) io.AddMousePosEvent(860,100);
        if (i==14) io.AddMousePosEvent(checkboxHit.min.x+6,checkboxHit.min.y+8);
        if (i==3 || i==5 || i==8 || i==11 || i==15) io.AddMouseButtonEvent(0,true);
        if (i==4 || i==6 || i==9 || i==12 || i==16) io.AddMouseButtonEvent(0,false);
        ImGui::NewFrame();
        ui.frame([&] {
            ui.window("Near bottom",{.bounds={{30,540},{430,640}},.draggable=false},[&] {
                const auto response=ui.select("Options",selected,dropdown,{.disabled=i>=10,.maxPopupHeight=115});
                selectField={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
                const auto& popups=ImGui::GetCurrentContext()->OpenPopupStack;
                if (i==4 || i==9) {
                    assert(response.active && popups.Size==1 && popups.back().Window);
                    const auto* popup=popups.back().Window;
                    assert(popup->Pos.y>=0 && popup->Pos.y+popup->Size.y<selectField.min.y);
                    assert(popup->WindowRounding>0 && popup->Size.y<=115);
                }
                if (i==6 || i>=10) assert(!response.active && popups.empty());
                const auto check=ui.checkbox("Whole row remains clickable",checked);
                checkboxHit={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
                labelClicked |= check.changed && i==16;
            });
        });
        ImGui::Render();
    }
    assert(labelClicked);

    for (int i=0;i<3;++i) {
        render([&] {
            if (i==1) ImGui::SetKeyboardFocusHere();
            ImGui::SetNavCursorVisible(true);
            const auto* list=ImGui::GetWindowDrawList();
            const int firstVertex=list->VtxBuffer.Size;
            const auto response=ui.checkbox("Compact keyboard cursor",checked);
            if (i==2) {
                assert(response.focused);
                const float right=ImGui::GetItemRectMax().x;
                bool found=false;
                for (int vertex=firstVertex;vertex<list->VtxBuffer.Size;++vertex) {
                    const auto& v=list->VtxBuffer[vertex];
                    if (v.col==ui.theme().colors.focus) {
                        found=true;
                        assert(v.pos.x>=right-28 && v.pos.x<=right+3);
                    }
                }
                assert(found);
            }
        });
    }

    ImGui::NewFrame();
    ui.frame([&] {
        ImGui::SetNextWindowCollapsed(true,ImGuiCond_Always);
        ui.window("Collapsed",{.bounds={{25,25},{445,350}},.draggable=false,
                  .flags=ImGuiWindowFlags_NoSavedSettings},[&] { assert(false); });
    });
    ImGui::Render();

    float previousFitHeight=0;
    for (const float scale : {1.0f,1.25f,1.5f,2.0f}) {
        ui.setScale(scale);
        ImGui::GetStyle().FontScaleDpi = scale;
        ImVec2 size{};
        int submissions=0;
        for (int i=0; i<5; ++i) {
            ImGui::NewFrame();
            ui.frame([&] {
                ui.window("Native Auto-fit",{.draggable=false,.width=Size::fixed(300),
                          .height=Size::content(),.minSize={0,70}},[&] {
                    ++submissions;
                    ui.heading("Content");
                    ui.textWrapped("Content is generated once per frame and wraps at larger scale.");
                    size=ImGui::GetWindowSize();
                });
            });
            ImGui::Render();
        }
        assert(submissions==5 && size.x==300 && size.y>=70 && size.y>=previousFitHeight);
        previousFitHeight=size.y;
    }

    std::optional<Context::Scope> stale;
    ImGui::NewFrame();
    ui.beginFrame();
    stale.emplace(ui.id("Outlives shutdown"));
    ui.shutdown();
    stale.reset();
}
