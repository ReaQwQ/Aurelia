# Changelog

## v0.4.0

- Add virtualized lists, grids, and tables, plus skeletons, animated numbers, and theme transitions.
- Add a command palette, keyboard shortcuts, drag and drop, undo and redo, Markdown, and a UI inspector.
- Ship SVG, Markdown, and Inspector with Aurelia. Keep D3D11 effects available as a Windows package component.
- Improve slider and floating-window pointer tracking, text batching, DPI scaling, and the Win32 example's frame pacing. Keep visible detached windows updating when the main window is hidden or minimized.
- Refresh the Example with Aurelia Studio and expanded SVG, docking, and productivity showcases.

See the [v0.3.0 migration guide](docs/migration-0.4.md) for namespace, header, and build changes. Rebuild hosts and plugins that share Aurelia types.

## v0.3.0

- Add themed application windows with draggable headers, resize edges and corners, fixed anchors, and independent chrome controls.
- Add optional Dear ImGui docking with DockSpace layouts, tabs, splitters, floating panels, and independent multi-viewport activation.
- Add nested, smoothly scrolling areas with horizontal scrolling, keyboard navigation, programmatic scrolling, and native clipping.
- Save and restore workspace layouts and window visibility in memory using stable window IDs.
- Add an RGBA color picker and keybind display and acceptance hooks.
- Add CMake presets, just recipes, and a workspace demo. See the [upgrade guide](docs/migration-0.3.md).

## v0.2.0

- Introduce the public C++20 library with widget composition, layouts, animation, and optional static SVG rendering.
