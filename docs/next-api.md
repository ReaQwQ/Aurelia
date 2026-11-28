# Aurelia API guide

`Context` is the shorter name for `AureliaContext`. The [integration guide](integration.md) covers installation, backend ownership, shared ImGui, and the DLL reload sequence.

## Frame and values

Aurelia starts after the host calls `ImGui::NewFrame()`. The host renders and submits draw data after Aurelia's frame ends. Callback bodies run synchronously and at most once. A collapsed window or clipped panel or cell can skip its body. The callback is never held across frames.

```cpp
enum class Quality { Balanced, High };

void settings(aurelia::Context& ui, bool& autosave, float& volume, Quality& quality) {
    using namespace aurelia;
    ui.frame([&] {
        ui.window("Settings", {.size={640,480}}, [&] {
            ui.heading("Preferences");
            ui.column({.gap=12}, [&] {
                ui.toggle("Autosave", autosave);
                const auto edit = ui.slider("Volume", volume, {.min=0,.max=100});
                ui.select("Quality", quality, {
                    {Quality::Balanced,"Balanced"}, {Quality::High,"High"}
                });
                if (edit.committed) ui.notify("Volume saved");
                ui.row({.gap=8}, [&] {
                    ui.disabled(!autosave,[&] {
                        ui.button("Apply", {.style=ButtonStyle::Primary});
                    });
                    ui.button("Reset");
                });
            });
        });
    });
}
```

Use `auto frame = ui.frame();` and Boolean-tested `window()` or `panel()` scopes, or pair the existing Begin/End functions. A successful Begin still needs its matching End if the return value is false. The new ID, layout and style scopes are move-only. Frame, Window and Panel scopes have lexical lifetimes and cannot be moved. Teardown invalidates outstanding scope handles. Release scopes in reverse order and before switching ImGui windows; the framework unwinds its own scopes on exit and exception paths. The host remains responsible for any raw ImGui scopes it opens.

Reference overloads are the usual way to bind values. Values are application-owned. The existing pointer overloads return the same Response and retain their argument validation.

## Response

`Response` is a copyable snapshot. Its typed `id` comes from the existing ImGui ID stack. Its `visible` flag describes the logical rectangle in the current frame independently of focus or capture. `hovered`, `active`, `focused`, `activated`, and `deactivated` come from ImGui, with composite editors incorporating their participating native items and Select and Keybind accounting for an open popup or capture session. Snapshot capture precedes renderer callbacks. Identifiers can be reused by future widgets and have meaning within their context and ID scope.

| Control | `clicked` | `changed` | `committed` |
| --- | --- | --- | --- |
| Button, SelectionRow, keyed Draw | Action accepted | — | — |
| Toggle, Checkbox | — | Bound value toggled | Same frame as change |
| Slider, RangeSlider | — | Drag, keyboard, numeric input or cancellation restoration changed the value | Changed keyboard / numeric edit, or a drag finishing with a value different from its starting value |
| TextInput | — | Edited UTF-8 buffer differs from the prior app value | ImGui reports edit completion and the final text differs from its activation backup. Escape may restore a value and does not commit |
| Select, EnumSelect | — | A different value was selected | Same frame as selection |
| Keybind | — | A different binding was accepted | Same frame as change |

A Slider drag ending at its starting value, or cancelled with Escape, does not commit. Escape restores the starting value when the widget still participates in that frame. Numeric input uses ImGui's Enter and deactivation notifications and ignores invalid edits and Escape. Keyed `Draw` retains its geometry snapshot and exposes its action through `widget.response`. Read-only widgets have no response.

`if (ui.slider(...))` works as before. Use `.changed` for assignments and expressions such as `dirty |= ui.slider(...).changed`, and use `.clicked` for action buttons. Update typed callbacks and function pointers to return Response. Ignoring a response is supported.

## Choices, IDs and visibility

`select` supports enums, integral types and owning `std::string` values. Pass a brace list, a static array or a span of `SelectItem<T>`. The value determines the type. Empty choices render a disabled placeholder. An unmatched current value stays unchanged until selection. Duplicate values are rejected. Duplicate labels have separate choice IDs. Choice order and labels are read anew per call, so a changing list never leaves a dangling reference inside the popup. The labels are borrowed only for the call.

Use `ui.id(model.uid,[&] { /* widgets */ });` around dynamic entries. Unsigned integral IDs keep 64 bits, and enum IDs use their integer representation. Use a surrounding string ID to keep domains distinct. Two widgets with the same visible text can use distinct `##` suffices. Resolved IDs remain stable through reordering within a keyed application domain.

`ui.disabled(true)` composes with nested and external ImGui disabled scopes. `ui.style({.accent=0,.rounding=0.0f})` can explicitly set zero and restores overridden values on exit. `ui.font(FontRole::Title)` applies a native font scope and supplies the default role for Aurelia text. `ui.clip(bounds)` clips input and drawing in the current window. `clip(bounds,false)` clips drawing only. Popups and tooltips are separate ImGui windows. `ui.tooltip("...")` uses the last Aurelia input item in the current window and respects ImGui's configured hover delay, including disabled item hover. A composite slider can use its hovered inline editor.

## Layout and measure

- **Flow** uses `row({.gap=8}, body)` and `column(options, body)`. Buttons size from their label in horizontal flow and fill the available vertical-flow width. Other horizontal children without an intrinsic width receive a bounded default width. Padding and gap are logical pixels. For alignment requiring knowledge of sibling dimensions or available tracks, use constraints.
- **Constraints** compute geometry before any cell body. `row({.gap=8,.height=72}, {Size::fill(),Size::fixed(140)}, body)` and `grid({.columns=3,.rows=2,.rowHeight=40},body)` expose indexed `cell` scopes. Cells allow multiple widgets, can be invoked in any order, and retain their reserved region when unused. Invalid indices and reused cells raise exceptions. Slot heights are explicit, with a button-height fallback for constrained rows. Fixed widths are proportionally shrunk if they cannot fit, after accounting for gaps. Fill weights share the remainder. Zero-area or clipped cells skip callback bodies. ImGui navigation follows submission order. Use a layout options `.key` when the order of independent slot groups varies.
- **Measured** uses the existing `layout::layoutTree(tree,ui.layoutArea())` and passes its result to `ui.measured(result,body)`. Measured cells are the leaf rectangles in pre-order. Leaf IDs seed the widget ID scopes. The result owns frame-local geometry, and it supplies physical pixel rectangles. No user callback runs during measure.
- `measureButton` and `measureText` share the widget's sizing rules for the active layout, font, theme and scale. Text wrap width is in logical pixels. Measurement requires an active Aurelia frame, resolves fonts, and leaves input, ID, draw vertices and animation state unchanged. Normal ImGui font baking can occur.

`WindowOptions::size` is a physical initial or fixed size. Axis `width` and `height` override it. `Size::fill()` uses the main viewport work dimension, `Size::fixed()` sets pixels, and `Size::content()` uses native auto-fit on that axis. `minSize` and `maxSize` constrain those dimensions, with zero indicating an unspecified limit. Fixed resizable windows use the requested size once and then retain ImGui's size. A mixed content/fixed window reapplies its fixed axis each frame. Legacy `bounds` remains available. Auto-fit can need more than one frame; every interactive widget still uses the current layout.

## Application windows and scrolling

```cpp
constexpr aurelia::DockSplit splits[] = {{0,aurelia::DockDirection::Left,0.25f}};
constexpr aurelia::DockPlacement panels[] = {{"explorer",1},{"preview",2},{"properties",2}};

ui.dockSpace("Workspace", {.splits=splits,.windows=panels}, [&] {
    ui.appWindow("Explorer", {.id="explorer",.closable=true}, [&] {
        ui.scrollArea("Files", drawFiles);
    });
    ui.appWindow("Preview", {.id="preview"}, drawPreview);
    ui.appWindow("Properties", {.id="properties"}, drawProperties);
});
```

- `appWindow(title, body)` also works on its own. Use `if (auto window = ui.appWindow(title, options); window)` for the RAII form, or pass an explicitly typed `AppWindowOptions` to `window`. Calls that use `WindowOptions` retain their custom chrome. The default `window(title, body)` uses app windows inside a DockSpace callback.
- Use `.anchor=WindowAnchor::Center` with `.fixedSize` for a fixed centered window. Other anchors pin the corresponding edge or corner. On anchored windows, `.position` is an optional logical offset from the anchor. Use `.applyGeometry=true` for one frame to apply an app-owned position and size, and `.keepInWorkArea=true` to constrain a floating window to the main work area. `.persistPosition` and `.persistSize` control whether each coordinate is applied from native layout settings.
- Set `.titleBar=false` and use `ui.dragRegion("Header", drawHeader)` around the root content that should move a floating window. Buttons and other interactive items in the region retain their input. `.backgroundVisible`, `.borderVisible`, `.padding`, and `.cornerRadius` are independent. `Metrics::titleBarPadding` controls the standard title height together with body typography.
- `position` is relative to the main viewport's work area. Position and `size` apply on first use. `fixedSize` applies on every submission, and `autoSize` fits submitted content over successive frames. `contentSize` can specify either content extent in logical units. When auto-fitting custom content that fills its available width, such as a Grid, give it a width through `contentSize`. ImGui applies the floating window constraints and controls docked geometry through its splitters. Flex, Grid and `layoutTree(tree, ui.layoutArea())` use the current content dimensions. Set Aurelia's scale and ImGui font scale from the host's DPI.
- A DockSpace fills the main work area unless `bounds` is supplied. Each `DockSplit` replaces leaf `n` with the side node `2*n+1` and the remainder `2*n+2`. Panels assigned to the same leaf share a tab bar. The initial layout is built when there is no saved node. Set `.reset=true` for one frame to rebuild that DockSpace. `.restrictWindows=true` limits docking to its class. Submit additional windows for that class with `.dockRegion="Workspace"`. The DockSpace callback still runs when the context or build disables docking.
- `scrollArea` has callback and RAII forms. Inside its body, use `scrollState()`, `scrollToTop()`, `scrollToBottom()`, `scrollToPosition({x,y})` or `scrollToItem(alignment)` after submitting the item. The reported and requested scroll positions are scaled ImGui content coordinates. The current extents come from the most recent native layout, so content commands that depend on its size work after measurement. For a native list, submit uniform-height rows with `ImGuiListClipper` inside the callback. Set `.horizontal=true` for horizontal overflow and use the horizontal wheel, Shift+wheel, or a scrollbar. Enable native keyboard navigation in the host for Page Up/Down, Home/End and item navigation.
- Set `.smoothScroll=true` on an app window to use the same scroll controls on its root content. Override `.wheelStep` for an individual window or ScrollArea. Set `Theme::scrollbar.smoothSeconds` to adjust easing time. For a fixed custom header, place a ScrollArea below it and set its padding to zero and `.backgroundVisible=false` to share the outer window's surface.
- Use a permanent `.id` with translated titles. `setWindowVisible(id, value)` reopens or hides a panel. If supplied, `.visible` applies on each submission. Call `saveWorkspaceLayout()` and `restoreWorkspaceLayout(layout)` between native frames. The value contains the ImGui settings text for the whole context and Aurelia's visibility entries. Store it wherever the application keeps layout data. Configure `io.IniFilename = nullptr` if the application manages storage in memory. For a shared context, the host should own when whole-context settings are replaced.

See [build and backend options](integration.md#existing-cmake-application) for the docking variant and native platform windows.

## Rendering and interoperability

A painter can draw using its PaintContext, read the current theme, and generate native ImGui draw items with balanced stacks. It must not submit new Aurelia controls, replace renderers, close scopes, or tear down the context while painting. The framework still calls custom painters when built-in paint would be clipped. The exact v1.92.9b ImGui internal structures used to preserve the logical tooltip target, inherited disabled state and text edit baseline are confined to the Aurelia implementation. Public headers use Dear ImGui's public interface.

Aurelia is UI-thread confined. Keep the selected ImGui context current for the whole scope. Hosts must keep borrowed ImGui contexts, font atlases and backend resources alive until their corresponding teardown. Rebuild the library and all EXEs/DLLs for the Response returns and changed layouts. Keep CRT, ImGui compile options and compiler-compatible ABI consistent across DLLs. See [backend and DLL integration](integration.md#dlls-and-threads) and the [original style and font recipes](guide.md).

## v0.4

See [Productivity APIs](productivity.md) for virtualized layout, motion, shortcuts, history, Markdown, and Inspector. See [Migrating from v0.3](migration-0.4.md) for canonical names, direct include paths, and packaging.
