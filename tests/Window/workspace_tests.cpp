#include <aurelia.hpp>
#include <imgui_internal.h>
#include <cassert>
#include <cmath>

namespace {
using namespace Aurelia;

template<class F>
void frame(Context& ui, F&& body, float dt = 1.0f/60, ImVec2 display = {960,720}) {
    ui.renderFrame([&] {
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = display;
        io.DeltaTime = dt;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_HasMouseCursors;
        io.ConfigInputTrickleEventQueue = false;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
    },[&](Context&) { body(); },[](auto&) {});
}

void testCustomChrome() {
    Context ui;
    ui.initialize();
    auto& io = ui.imguiContext()->IO;
    WindowInfo info{};
    Rect button{};
    bool clicked = false, anchored = false;
    const auto draw = [&] {
        AppWindowOptions options{.position=ImVec2{100,100},.fixedSize=ImVec2{320,240},
            .titleBar=false,.padding=ImVec2{8,8},.backgroundVisible=false,.borderVisible=false};
        if (anchored) {
            options.position.reset();
            options.anchor = WindowAnchor::Center;
        }
        ui.appWindow("Chrome",options,[&] {
            info = ui.currentWindow();
            ui.dragRegion("Header",[&] {
                ui.row({.height=36},{Size::fill(),Size::fixed(80)},[&] {
                    ui.cell(0,[&] { ui.text("Custom header"); });
                    ui.cell(1,[&] {
                        clicked |= ui.button("Action").clicked;
                        button = {ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
                    });
                });
            });
            ui.text("Body");
            assert(ImGui::GetCurrentWindow()->WindowBorderSize == 0);
        });
    };
    frame(ui,draw);
    frame(ui,draw);
    const auto input = [&](ImVec2 mouse, int buttonState) {
        io.AddMousePosEvent(mouse.x,mouse.y);
        if (buttonState >= 0) io.AddMouseButtonEvent(ImGuiMouseButton_Left,buttonState != 0);
        frame(ui,draw);
    };
    input({170,122},1);
    input({230,162},-1);
    input({230,162},0);
    assert(info.position.x == 160 && info.position.y == 140);
    const ImVec2 action{(button.min.x+button.max.x)*0.5f,(button.min.y+button.max.y)*0.5f};
    input(action,1);
    input(action,0);
    assert(clicked && info.position.x == 160);
    input({190,320},1);
    input({215,340},-1);
    input({215,340},0);
    assert(info.position.x == 160 && info.position.y == 140);

    anchored = true;
    frame(ui,draw);
    frame(ui,draw);
    assert(info.position.x == 320 && info.position.y == 240);
    ui.setScale(1.5f);
    frame(ui,draw,1.0f/60,{1200,900});
    assert(info.size.x == 480 && info.position.x == 360 && info.position.y == 270);
}

void testWindowScroll() {
    Context ui;
    ui.initialize();
    ScrollState position{};
    auto& io = ui.imguiContext()->IO;
    const auto draw = [&] {
        ui.appWindow("Native root",{.position=ImVec2{40,40},.fixedSize=ImVec2{320,240},
            .smoothScroll=true,.wheelStep=60},[&] {
            position = ui.scrollState();
            ui.spacer(800);
        });
    };
    io.AddMousePosEvent(160,140);
    frame(ui,draw);
    frame(ui,draw);
    io.AddMouseWheelEvent(0,-1);
    frame(ui,draw);
    assert(position.target.y == 60 && position.current.y > 0 && position.current.y < 60);
}

void testFloatingAndPersistence() {
    Context ui;
    ui.initialize();
    auto& io = ui.imguiContext()->IO;
    WindowInfo info{};
    float autoWidth = 0;
    bool renamed = false;
    bool expanded = false;
    const auto draw = [&] {
        ui.window(renamed ? "Translated" : "Settings",AppWindowOptions{
            .id="settings",.position=ImVec2{100,120},.size={260,200},
            .minSize={190,140},.maxSize={380,320},.dockable=false,.closable=true
        },[&] {
            info = ui.currentWindow();
            ui.button("Apply");
        });
        ui.appWindow("Auto size",{.position=ImVec2{600,100},.autoSize=true},[&] {
            autoWidth = ui.currentWindow().size.x;
            ui.text(expanded ? "Size from a considerably longer content label" : "Size from content");
            ui.button("Apply");
        });
    };
    frame(ui,draw);
    frame(ui,draw);
    assert(info.position.x == 100 && info.size.x == 260);
    const float shortWidth = autoWidth;
    expanded = true;
    frame(ui,draw);
    frame(ui,draw);
    assert(autoWidth > shortWidth+70);

    const auto input = [&](float x, float y, int down) {
        io.AddMousePosEvent(x,y);
        if (down >= 0) io.AddMouseButtonEvent(ImGuiMouseButton_Left,down != 0);
        frame(ui,draw);
    };
    input(168,130,1);
    input(208,155,-1);
    input(208,155,0);
    assert(info.position.x == 140 && info.position.y == 145);

    const float right = info.position.x+info.size.x;
    const float middle = info.position.y+info.size.y*0.5f;
    input(right,middle,1);
    input(right+220,middle,-1);
    input(right+220,middle,0);
    assert(info.size.x == 380);
    input(info.position.x+info.size.x,middle,1);
    input(info.position.x+40,middle,-1);
    input(info.position.x+40,middle,0);
    assert(info.size.x == 190);

    for (const int horizontal : {-1,0,1})
        for (const int vertical : {-1,0,1}) {
            if (horizontal == 0 && vertical == 0) continue;
            const auto before = info;
            const float x = before.position.x+before.size.x*float(horizontal+1)*0.5f;
            const float y = before.position.y+before.size.y*float(vertical+1)*0.5f;
            input(x,y,-1);
            for (int i=0; i<5; ++i) input(x,y,-1);
            const auto cursor = ui.imguiContext()->MouseCursor;
            assert(cursor == ImGuiMouseCursor_ResizeEW || cursor == ImGuiMouseCursor_ResizeNS ||
                   cursor == ImGuiMouseCursor_ResizeNWSE || cursor == ImGuiMouseCursor_ResizeNESW);
            input(x,y,1);
            input(x+horizontal*10,y+vertical*10,-1);
            input(x+horizontal*10,y+vertical*10,0);
            assert(info.size.x == before.size.x+(horizontal ? 10 : 0));
            assert(info.size.y == before.size.y+(vertical ? 10 : 0));
        }
    const auto beforeCorner = info;
    input(info.position.x,info.position.y,1);
    input(beforeCorner.position.x-50,beforeCorner.position.y-30,-1);
    assert(info.size.x == beforeCorner.size.x+50 && info.size.y == beforeCorner.size.y+30);
    assert(info.position.x == beforeCorner.position.x-50 && info.position.y == beforeCorner.position.y-30);
    input(beforeCorner.position.x-50,beforeCorner.position.y-30,0);
    const auto beforeSave = info;

    const auto saved = ui.saveWorkspaceLayout();
    assert(saved.imguiIni.find("settings") != std::string::npos);
    ui.setWindowVisible("settings",false);
    const auto closed = ui.saveWorkspaceLayout();
    frame(ui,[&] { ui.appWindow("Translated",{.id="settings"},[] { assert(false); }); });
    ui.restoreWorkspaceLayout(saved);
    renamed = true;
    frame(ui,draw);
    assert(ui.windowVisible("settings") && info.position.x == beforeSave.position.x && info.size.x == beforeSave.size.x);
    ui.restoreWorkspaceLayout(closed);
    assert(!ui.windowVisible("settings"));

    Context restored;
    restored.initialize();
    restored.restoreWorkspaceLayout(saved);
    frame(restored,[&] {
        restored.appWindow("New title",{.id="settings"},[&] {
            const auto loaded = restored.currentWindow();
            assert(loaded.position.x == beforeSave.position.x && loaded.size.x == beforeSave.size.x);
        });
    });
    restored.setScale(1.5f);
    frame(restored,[&] {
        restored.appWindow("Fixed DPI",{.fixedSize=ImVec2{200,160}},[&] {
            assert(restored.currentWindow().size.x == 300);
        });
    });

    Context positionOnly;
    positionOnly.initialize();
    positionOnly.restoreWorkspaceLayout(saved);
    frame(positionOnly,[&] {
        positionOnly.appWindow("Size from program",{.id="settings",.size={360,260},.persistSize=false},[&] {
            const auto loaded = positionOnly.currentWindow();
            assert(loaded.position.x == beforeSave.position.x && loaded.size.x == 360);
        });
    });
    positionOnly.restoreWorkspaceLayout(saved);
    frame(positionOnly,[&] {
        positionOnly.appWindow("Size from program",{.id="settings",.size={360,260},.persistSize=false},[&] {
            assert(positionOnly.currentWindow().size.x == 360);
        });
    });
}

struct ScrollScene {
    Context ui;
    ScrollState parent{}, child{};
    ImVec2 pointer{};
    int command = 0;
    bool popup = false, smooth = true;
    ImVec2 popupPointer{};
    ImVec2 scrollbar{};
    float layoutWidth = 0;
    int clippedItems = 0;

    ScrollScene() { ui.initialize(); }
    void tick(float dt = 1.0f/60, float wheel = 0, float horizontal = 0) {
        auto& io = ui.imguiContext()->IO;
        const auto point = popup ? popupPointer : pointer;
        io.AddMousePosEvent(point.x,point.y);
        if (wheel || horizontal) io.AddMouseWheelEvent(horizontal,wheel);
        frame(ui,[&] {
            ui.appWindow("Scrolling",{.position=ImVec2{40,40},.fixedSize=ImVec2{500,430}},[&] {
                ui.scrollArea("Parent",{.contentSize={0,1200},.smooth=smooth},[&] {
                    parent = ui.scrollState();
                    layoutWidth = ui.layoutArea().width();
                    ui.scrollArea("Child",{
                        .size={340,160},.contentSize={700,900},.horizontal=true,.smooth=smooth
                    },[&] {
                        const auto pos = ImGui::GetWindowPos();
                        pointer = {pos.x+40,pos.y+40};
                        const auto rect = ImGui::GetWindowScrollbarRect(ImGui::GetCurrentWindow(),ImGuiAxis_Y);
                        scrollbar = {rect.GetCenter().x,rect.Min.y+8};
                        if (command == 1) ui.scrollToBottom(false);
                        if (command == 2) ui.scrollToTop(false);
                        child = ui.scrollState();
                        ui.text("Nested");
                        if (command == 3) {
                            ui.spacer(290);
                            ui.text("Target item");
                            ui.scrollToItem(0);
                            child = ui.scrollState();
                        }
                    });
                    ui.spacer(950);
                });
                if (popup) {
                    ImGui::OpenPopup("Overlay");
                    ImGui::SetNextWindowPos({pointer.x-15,pointer.y-15});
                    ImGui::SetNextWindowSize({210,150});
                    if (ImGui::BeginPopup("Overlay")) {
                        const auto pos = ImGui::GetWindowPos();
                        popupPointer = {pos.x+50,pos.y+50};
                        for (int i=0; i<60; ++i) ImGui::Text("Option %d",i);
                        ImGui::EndPopup();
                    }
                }
            });
            ui.appWindow("Large list",{.position=ImVec2{600,40}},[&] {
                ui.scrollArea("Log",[&] {
                    ImGuiListClipper clipper;
                    clipper.Begin(10000);
                    clippedItems = 0;
                    while (clipper.Step()) {
                        for (int i=clipper.DisplayStart; i<clipper.DisplayEnd; ++i) {
                            ImGui::Text("Line %d",i);
                            ++clippedItems;
                        }
                    }
                });
            });
        },dt);
        command = 0;
    }
};

float scrollAfter(float dt, int steps) {
    ScrollScene scene;
    scene.tick(dt);
    scene.tick(dt);
    scene.tick(dt,-2);
    assert(scene.child.target.y == 84 && scene.child.current.y < 84);
    for (int i=1; i<steps; ++i) scene.tick(dt);
    return scene.child.current.y;
}

void testScroll() {
    assert(std::abs(scrollAfter(1.0f/15,3)-scrollAfter(1.0f/240,48)) <= 1);
    ScrollScene scene;
    scene.tick();
    scene.tick();
    assert(scene.layoutWidth > 380);
    assert(scene.clippedItems > 0 && scene.clippedItems < 100);
    scene.tick(1.0f/60,-1);
    scene.tick(1.0f/60,-1);
    assert(scene.child.target.y == 84 && scene.parent.target.y == 0);
    scene.tick(1.0f/60,0,-1);
    assert(scene.child.target.x == 42 && scene.child.target.y == 84);

    scene.popup = true;
    scene.tick();
    scene.tick();
    scene.tick(1.0f/60,-5);
    assert(scene.child.target.y == 84 && scene.parent.target.y == 0);

    ScrollScene nested;
    nested.smooth = false;
    nested.tick();
    nested.tick();
    nested.command = 1;
    nested.tick();
    nested.tick();
    assert(nested.child.current.y == nested.child.maximum.y);
    nested.tick(1.0f/60,-2);
    assert(nested.parent.target.y == 84 && nested.parent.current.y == 84);
    nested.command = 2;
    nested.tick();
    nested.tick();
    assert(nested.child.current.y == 0);
    nested.command = 3;
    nested.tick();
    assert(nested.child.target.y > 260);
    nested.tick();
    assert(nested.child.current.y == nested.child.target.y);

    ScrollScene drag;
    drag.tick();
    drag.tick();
    drag.pointer = drag.scrollbar;
    drag.ui.imguiContext()->IO.AddMouseButtonEvent(ImGuiMouseButton_Left,true);
    drag.tick();
    drag.pointer = {drag.scrollbar.x,drag.scrollbar.y+50};
    drag.tick();
    assert(drag.child.current.y > 100 && drag.child.current.y == drag.child.target.y);
    drag.ui.imguiContext()->IO.AddMouseButtonEvent(ImGuiMouseButton_Left,false);
    drag.tick();
}

void testDockingAndBorrowing() {
    Context owned;
    owned.initialize();
    const auto support = owned.supportedWorkspaceFeatures();
    assert(support.docking == support.multiViewport);
    if (support.multiViewport) {
        owned.setWorkspaceFeatures({false,true});
        assert(!owned.workspaceFeatures().docking && owned.workspaceFeatures().multiViewport);
    }
    owned.setWorkspaceFeatures({support.docking,false});
    Context ui(owned.imguiContext());
    const auto flags = ui.imguiContext()->IO.ConfigFlags;
    bool rejected = false;
    try { ui.setWorkspaceFeatures({}); } catch (const std::logic_error&) { rejected = true; }
    assert(rejected && ui.imguiContext()->IO.ConfigFlags == flags);
    const DockSplit splits[] = {{0,DockDirection::Left,0.3f}};
    const DockPlacement placements[] = {{"Explorer",1},{"preview",2},{"Properties",2}};
    bool reset = false;
    int submitted = 0;
    const auto draw = [&] {
        ui.dockSpace("Workspace",{.splits=splits,.windows=placements,.restrictWindows=true,.reset=reset},[&] {
            ui.window("Explorer",[&] { ++submitted; ui.text("Files"); });
            ui.appWindow("Preview",{.id="preview"},[&] { ui.text("Content"); });
            ui.window("Properties",[&] { ui.text("Inspector"); });
        });
    };
    frame(ui,draw);
    frame(ui,draw);
    assert(submitted != 0);
    const auto saved = ui.saveWorkspaceLayout();
    if (!support.docking) {
        assert(saved.imguiIni.find("[Docking]") == std::string::npos);
        return;
    }
#ifdef IMGUI_HAS_DOCK
    ImGui::SetCurrentContext(ui.imguiContext());
    auto* root = ImGui::DockBuilderGetNode(ImHashStr("Workspace"));
    auto* preview = ImGui::FindWindowByName("###preview");
    auto* properties = ImGui::FindWindowByName("Properties");
    assert(root && root->IsSplitNode() && preview->DockNode == properties->DockNode);
    assert(root->ChildNodes[0]->Size.x > 240 && root->ChildNodes[0]->Size.x < 340);
    const auto originalSplit = root->ChildNodes[0]->Size.x;
    const float splitter = root->ChildNodes[0]->Pos.x+originalSplit+1;
    const float splitY = root->Pos.y+root->Size.y*0.5f;
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(splitter,splitY);
    frame(ui,draw);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,true);
    frame(ui,draw);
    io.AddMousePosEvent(splitter+75,splitY);
    frame(ui,draw);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,false);
    frame(ui,draw);
    assert(root->ChildNodes[0]->Size.x > originalSplit+45);
    auto* tabBar = preview->DockNode->TabBar;
    assert(tabBar && tabBar->Tabs.Size >= 2);
    const auto firstTab = tabBar->Tabs.front().ID;
    ImGui::TabBarQueueReorder(tabBar,&tabBar->Tabs.front(),1);
    frame(ui,draw);
    assert(tabBar->Tabs.front().ID != firstTab);
    const auto reordered = ui.saveWorkspaceLayout();
    const auto reorderedFirst = tabBar->Tabs.front().ID;
    const auto resizedSplit = root->ChildNodes[0]->Size.x;
    const auto tabNode = preview->DockId;
    const auto* previewTab = ImGui::TabBarFindTabByID(tabBar,preview->TabId);
    assert(previewTab);
    const ImVec2 tabPosition{tabBar->BarRect.Min.x+previewTab->Offset+10,tabBar->BarRect.GetCenter().y};
    io.ConfigDockingWithShift = true;
    io.AddMousePosEvent(tabPosition.x,tabPosition.y);
    frame(ui,draw);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,true);
    frame(ui,draw);
    io.AddMousePosEvent(tabPosition.x,tabPosition.y+100);
    frame(ui,draw);
    frame(ui,draw);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,false);
    frame(ui,draw);
    assert(preview->DockId == 0);

    ImVec2 drop{};
    assert(ImGui::DockContextCalcDropPosForDocking(properties,properties->DockNode,preview,nullptr,
                                                 ImGuiDir_None,false,&drop));
    io.AddKeyEvent(ImGuiMod_Shift,true);
    io.AddMousePosEvent(preview->Pos.x+50,preview->Pos.y+8);
    frame(ui,draw);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,true);
    frame(ui,draw);
    io.AddMousePosEvent(drop.x,drop.y);
    frame(ui,draw);
    frame(ui,draw);
    assert(ui.imguiContext()->DragDropActive);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left,false);
    frame(ui,draw);
    io.AddKeyEvent(ImGuiMod_Shift,false);
    frame(ui,draw);
    assert(preview->DockId == tabNode && preview->DockNode == properties->DockNode);

    ui.restoreWorkspaceLayout(reordered);
    frame(ui,draw);
    assert(preview->DockNode->TabBar->Tabs.front().ID == reorderedFirst);
    root = ImGui::DockBuilderGetNode(ImHashStr("Workspace"));
    assert(root->ChildNodes[0]->Size.x == resizedSplit);
    ui.restoreWorkspaceLayout(saved);
    frame(ui,draw);
    assert(preview->DockId == tabNode && preview->DockNode == properties->DockNode);
    reset = true;
    frame(ui,draw);
    assert(preview->DockId != 0);
    ImGui::SetCurrentContext(nullptr);
#endif
}
} // namespace

int main() {
    testCustomChrome();
    testWindowScroll();
    testFloatingAndPersistence();
    testScroll();
    testDockingAndBorrowing();
}
