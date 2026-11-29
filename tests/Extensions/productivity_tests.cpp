#include <aurelia.hpp>
#include <array>
#include <cassert>
#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <utility>

static_assert(std::is_same_v<aurelia::layout::VirtualRows,Aurelia::Layout::VirtualRows>);
static_assert(std::is_same_v<Aurelia::Extensions::SVG::SvgHandle,Aurelia::SvgHandle>);
namespace integration {
template<class T> struct widgetType : std::false_type {};
template<> struct widgetType<Aurelia::Response> : std::true_type {};
static_assert(widgetType<aurelia::Response>::value);
static_assert(requires(ImDrawList& draw, const Aurelia::SvgHandle& icon, Aurelia::Rect box) {
    DrawTo(draw,icon,box);
});
}

int main() {
    using namespace Aurelia;
    Layout::VirtualRows fixed(1'000'000,20);
    assert(fixed.fixed() && fixed.offset(fixed.size()) == 20'000'000);
    const auto edges = fixed.visible(40,60,1);
    assert(edges.first == 1 && edges.last == 4);
    assert(fixed.visible(-50,-1).last == 0);
    Layout::VirtualRows dynamic(1'000'000,20);
    assert(dynamic.setExtent(2,35,6) == 15);
    assert(dynamic.setExtent(6,10,6) == 0);
    assert(dynamic.offset(3) == 75 && dynamic.offset(7) == 145);
    assert(dynamic.visible(41,74).first == 2 && dynamic.visible(41,74).last == 3);
    assert(dynamic.visible(75,76).first == 3);

    Utils::EditHistory history;
    int value = 3;
    history.record([&]{value=1;},[&]{value=3;});
    assert(history.undo() && value == 1 && history.redo() && value == 3);
    assert(history.undo());
    value = 2;
    history.record([&]{value=1;},[&]{value=2;});
    assert(!history.canRedo() && history.undo() && value == 1);
    history.record([]{throw std::runtime_error("failed action");},[]{});
    try { history.undo(); assert(false); } catch (const std::runtime_error&) {}
    assert(history.canUndo() && !history.canRedo());
    history.clear();
    history.record([&] { value=1; },[&] { value=2; });
    auto movedHistory = std::move(history);
    assert(!history.canUndo() && !history.canRedo());
    assert(movedHistory.undo() && value == 1);
    history = std::move(movedHistory);
    assert(!movedHistory.redo() && history.redo() && value == 2);
    history.clear();

    bool assignmentRejected = false;
    history.record([&] {
        try { history = Utils::EditHistory{}; }
        catch (const std::logic_error&) { assignmentRejected = true; }
        auto snapshot = history;
        snapshot.clear();
        assert(!snapshot.canUndo());
    }, []{});
    assert(history.undo() && assignmentRejected && history.canRedo());

    Extensions::Markdown::Document document;
    document.setSource("# Heading\n\nA [reference](notes).\n\n- item\n\n~~~cpp\nint v;\n~~~\n");
    assert(document.blocks().size() == 4);
    assert(document.blocks()[0].kind == Extensions::Markdown::BlockKind::Heading);
    assert(document.blocks()[1].links[0].destination == "notes");
    assert(document.blocks()[2].kind == Extensions::Markdown::BlockKind::ListItem);
    assert(document.blocks()[3].kind == Extensions::Markdown::BlockKind::Code);
    const auto from = makeTheme(ThemePreset::ModernDark);
    const auto to = makeTheme(ThemePreset::ModernLight);
    assert(transitionTheme(from,to,0).colors.text == from.colors.text);
    assert(transitionTheme(from,to,1).colors.text == to.colors.text);

    Context ui;
    Extensions::Inspector::Capture inspection(128,8);
    ui.initialize();
    ui.setInspector(&inspection);
    bool kept = false;
    int submitted = 0;
    bool jumped = false;
    int firstShortcut = 0, secondShortcut = 0;
    const auto countShortcut = +[](void* counter) { ++*static_cast<int*>(counter); };
    const std::array commands{
        Command{"first","First",ImGuiKey_F5,countShortcut,&firstShortcut},
        Command{"second","Second",ImGuiKey_F6,countShortcut,&secondShortcut},
    };
    for (int frame=0; frame<3; ++frame) {
        ui.renderFrame([&]{
            auto& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.DisplaySize = {800,600};
            io.DeltaTime = 1.0f/60.0f;
            io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
            if (frame == 1) io.AddKeyEvent(ImGuiKey_F5,true);
            if (frame == 2) io.AddKeyEvent(ImGuiKey_F6,true);
        },[&](Context& ui) {
            ui.appWindow("Productivity test",{.position=ImVec2{20,20},.size=ImVec2{540,500}},[&] {
                routeShortcuts(commands,ImGuiInputFlags_RouteGlobal);
                ui.button("Inspected button");
                if (auto panel = ui.scrollArea("Rows",{.size={0,110}}); panel) {
                    const auto span = Layout::VirtualList(frame == 1 ? dynamic : fixed,
                        {.keepAlive=999'999,.scrollToItem=frame == 0 ? std::optional<int>{800'000} : std::nullopt},
                        [&](int row) {
                        ImGui::PushID(row);
                        ImGui::Selectable("Record",false,0,{0,frame == 1 ?
                            static_cast<float>(dynamic.offset(row+1)-dynamic.offset(row))-4 : 16});
                        ImGui::PopID();
                        ++submitted;
                        kept |= row == 999'999;
                    });
                    if (frame > 0) jumped |= span.first > 790'000 && span.first < 810'000;
                }
                if (auto notes = ui.scrollArea("Notes",{.size={0,120}}); notes)
                    document.draw(ui);
            });
        },[](ImDrawData& data) { assert(data.Valid); });
    }
    assert(firstShortcut == 1 && secondShortcut == 1);
    assert(kept && jumped && submitted < 100);
    assert(inspection.frame().rendered && inspection.frame().vertices > 0);
    assert(!inspection.windows().empty() && !inspection.items().empty());
    assert(inspection.items().front().label == "Inspected button");
    const auto captured = inspection.frame().index;
    ui.setInspector(nullptr);
    auto movedCapture = std::move(inspection);
    assert(inspection.items().empty() && inspection.windows().empty() && inspection.animations().empty());
    assert(movedCapture.frame().index == captured && !movedCapture.items().empty());
    auto movedDocument = std::move(document);
    assert(!movedDocument.blocks().empty());
    ui.renderFrame([]{},[&](Context& frame) {
        frame.appWindow("Moved Markdown",{},[&] {
            if (auto notes = frame.scrollArea("Notes",{.size={0,120}}); notes) {
                const auto empty = document.draw(frame);
                assert(empty.first == empty.last);
                movedDocument.draw(frame);
            }
        });
    },[](ImDrawData&){});
    ui.renderFrame([]{},[](Context&){},[](ImDrawData&){});
    assert(inspection.frame().index == captured);
}
