# Build an interface with Aurelia

For Response, typed Select, callbacks and slot layouts, see the [API and migration guide](next-api.md).

## Install and open your first panel

Build the library and link `aurelia::aurelia`. The [integration guide](integration.md) covers add_subdirectory, FetchContent, CPM, installed packages, and externally built ImGui.

A host already running Dear ImGui can create `aurelia::AureliaContext ui(ImGui::GetCurrentContext());`. In an owned setup call `ui.initialize()`, select `ui.imguiContext()`, then start your platform and graphics backends. In either setup, invoke this function between the host's `ImGui::NewFrame()` and `ImGui::Render()`. Keep `autosave` in application state.

```cpp
void settings(aurelia::AureliaContext& ui, bool& autosave) {
    auto frame = ui.frame();
    if (auto window = ui.window("Settings", {.bounds={{40,40},{500,430}}}); window) {
        if (auto panel = ui.panel("Preferences"); panel) {
            ui.sectionHeader("Preferences", "Set the default behavior.");
            ui.checkbox("Autosave", autosave);
            if (ui.button("Apply", {.style=aurelia::ButtonStyle::Primary}))
                ui.notify("Preferences saved", 2, aurelia::ToastTone::Success);
        }
    }
}
```

Use `toggle` for an immediate on/off setting and `checkbox` when checking an option on a form. Use `textInput` for text, `slider`/range slider with `editable=true` for numeric editing, and `enumSelect` for a single choice. `button` accepts `disabled`, `loading` and a tooltip. Loading actions retain their layout but ignore activation. Keep two actions with the same visible label distinct using `"Apply##local"` and `"Apply##shared"`. IDs and widget state are scoped by the window or panel and the host's ImGui ID stack.

## Compose a layout

Use `panel` for a vertical flow of Aurelia widgets, with `spacer`, `separator`, `sectionHeader` and `textWrapped` for content. A zero panel size uses available space. Panel and window geometry arguments are in screen pixels. Text size, spacer height and theme spacing are logical values. A narrow numeric control keeps its track and keyboard behavior and hides the inline editor until space is available.

Use `layout::flex` or `layout::grid` to calculate sibling rectangles from a known area and use the results to position panels. Use `layoutTree` for a single nested calculation with automatic, fixed and fill dimensions, or a responsive grid. Its result is frame-local geometry. A native ImGui table or clipper can live in a panel that is dedicated to that content. Use separate panels when mixing native layout and Aurelia's vertical layout, since each tracks its own spacing.

## Style widgets and overlays

Start with `makeTheme(ThemePreset::ModernDark)`, `ModernLight`, `Minimal` or `Glass`. Change `theme.colors`, `theme.metrics` and `theme.typography`, then call `ui.setTheme(theme)`. Existing palette fields supply the semantic roles exposed by `Palette::color(ColorRole)`. Set both `accent` and `accentForeground` for a custom primary action, maintaining contrast in all states. Use `metrics.itemSpacing`, padding, control heights, rounding and border width to adjust density. Use heading, title, label and caption roles to structure content.

A `RendererRegistry` override receives the active draw list, theme, fonts and typed paint data. Draw from this data and keep interactions in the public widgets. For a tinted badge, card or indicator, compose exposed `Draw` primitives with `Fill`, `Stroke` and `Rounded`. Supply textures through the host renderer and keep them alive until draw data is submitted. The example's Blur is optional and the core has no D3D11 dependency. Use native ImGui popup and modal scopes for keyboard focus, outside click and modal input blocking. See the gallery for an Escape handler on its confirmation dialog.

## Motion and notifications

Use `animate<Spring>` or `animate<Tween>` with a stable `WidgetID` and a named property. Read `ui.theme().motion.enabled` in custom animation code and use the target directly in reduced-motion mode. Built-in transitions, the loading indicator and toasts respect the setting. Set `motion.speed` before opening a frame to scale the Spring, Tween and popup-motion clocks. Toast expiry continues on wall-clock frame time. The context owns the animation state and reclaims inactive entries. For expandable content, keep the expanded state in the application and vary the rendered extent from the animation value.

Notifications can be posted between frames on the UI thread. Call `drawNotifications(viewport)` during an Aurelia frame after drawing windows. The toast stack retains up to three entries, coalescing identical text and tone.

## Fonts, DPI and icons

Match `setScale()` and ImGui's `FontScaleDpi` when both layout and font sizes should follow the same scaling factor. Register atlas-owned fonts by `FontRole`. Display and Title fall back to the heading font, and Label falls back to the medium body font when assigned. Font weights are separate faces registered by the host. Use a glyph source for each language you display. The Windows gallery merges an installed Meiryo face when available. It redistributes no assets. For other scripts or an icon font, configure ImGui atlas merging and supply your own licensed font. Use vector primitives for simple icons, or use the host's SVG rasterizer and renderer for SVG textures. Clear or replace Aurelia's registrations before removing the underlying fonts. Use a v1.92 renderer with dynamic texture support for atlas updates.

## Troubleshooting and migration

- Pair raw Begin/End calls, including a successful Begin that reports a hidden child. A Scope pairs automatically. Create scopes in declaration order inside the matching ImGui frame, and destroy them before the ImGui context itself.
- On a duplicate ID error, give sibling controls a stable suffix or a surrounding ImGui ID scope. Avoid frame numbers in IDs for controls that need to preserve focus or animation.
- If the title is missing on high-DPI displays, align layout scale and font DPI and use wrapped text when the content must stay readable at a narrow width.
- Schedule renderer replacement and shutdown after painter callbacks return. During a callback, `shutdown` and `cancelFrame` leave the context active. Keep CPU/GPU teardown on the UI thread.
- The existing camelCase Begin/End calls, constructors, palette fields and widget overloads remain usable. Recompile static library consumers and plugins for changes to public struct layout. For a shared ImGui DLL, use a single compatible host ImGui build. See the [lifecycle and DLL guide](integration.md#dlls-and-threads).
- Aurelia relies on the host's input routing. Its custom widgets use Dear ImGui navigation and focus where supported. Aurelia does not expose a native OS accessibility tree.

## API by task

| Task | API |
| --- | --- |
| Begin and end a frame or region | `frame`, `window`, `panel`, or existing Begin/End calls |
| Style a specific action | `ButtonOptions`, `ControlAppearance`, `WindowAppearance` |
| Compose and format content | `sectionHeader`, `separator`, `spacer`, `textWrapped`, `progressBar` |
| Set global appearance | `makeTheme`, `setTheme`, `setScale`, `fonts` |
| Render a custom part | `RendererRegistry`, `PaintContext`, `Draw` |
| Animate a property | `animate`, `Spring`, `Tween`, `popupMotion` |
| Capture rendered frames | Win32 gallery `--capture` options in [QA guide](quality.md) |
