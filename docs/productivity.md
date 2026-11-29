# Productivity APIs

Include `<aurelia.hpp>` and link `aurelia::aurelia`. The Win32 Example exposes the features on Large Data, Animation, Icons, Docking Workspace, and Productivity.

## Virtualized layout

`Aurelia::Layout::VirtualRows(count, stride)` holds the logical row model. A stride is the distance between consecutive rows, including spacing. Fixed rows use `ImGuiListClipper` and need no per-row memory. The first non-default `setExtent` allocates the height index, and later point changes and offset searches use a Fenwick tree.

`VirtualList` submits native ImGui rows in a scrolling region. `VirtualTable` is used inside an open table after any headers, and `VirtualGrid` provides a row/column callback. For tables, the declared row stride must account for cell padding and the tallest submitted cell. `visible` gives the half-open visible range. `VirtualOptions` sets overscan, a scroll request, and one explicitly retained editing or navigation row. Keep the mapping from data ID to row in the host and use that stable ID for the actual item. Pass the correction returned by `setExtent(index, extent, anchor)` on the next submission to retain an anchored row after edits. Scroll requests use Dear ImGui's next-frame target.

## Motion and editing

`skeleton` draws a placeholder with an optional shared clock-driven shimmer. `animatedNumber` uses the existing Tween store. `transitionTheme` blends semantic palette colors while applying target geometry and typography immediately. A disabled motion theme uses the target values.

Submit a host-owned `std::span<const Aurelia::Command>` to `routeShortcuts` and `CommandPalette::draw`. Use one router per relevant focus scope. Keyboard shortcuts use ImGui routing, and the palette uses a native popup and its keyboard navigation. The host callbacks execute the commands. `dragSource<T>` and `dropTarget<T>` use a typed, trivially copyable ImGui payload. Choose a distinct type tag and match both ends.

`Aurelia::Utils::EditHistory` belongs to the application. Record an already-applied change and two operations for undo and redo. Group a continuous drag using its initial value and `Response::committed`. An exception from an action leaves the history cursor unchanged. The host is responsible for the exception guarantees of its own mutations. Moving a history clears its source. Assignment to a history or moving from it during its callback throws. The host must keep the history alive until the callback returns.

## Markdown and Inspector

`Extensions::Markdown::Document` owns parsed blocks. Call `setSource` on document changes and `draw` in a scrolling region. Cached measurements are invalidated by text, width, typography, font density, or link presentation changes. The current renderer handles headings, paragraphs, lists, quotes, code, rules, and host-dispatched links. It treats raw HTML as text and does not fetch resources. Inline emphasis is flattened and tables and images have no rich rendering yet. MD4C was chosen for its C callback API, which builds only this block model. cmark's AST is useful for editing and source transformations that Aurelia's display path does not need.

Attach a host-owned `Extensions::Inspector::Capture` with `Context::setInspector` while the context is idle. It owns bounded windows, widget IDs and scope information, bounds, responses, CPU UI timing, animation-state count, and draw totals. Keep the capture alive until detached. Its spans expire at the next captured frame. Managed frames fill the main draw totals automatically. In a host-owned frame, call `Capture::finish` after `ImGui::Render`. A detached capture performs no recording or allocations.
