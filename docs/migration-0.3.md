# Upgrade from Aurelia 0.2.0

Update the dependency to `v0.3.0` and rebuild consumers together with Aurelia, including plugins that share Aurelia types. Installed packages declare same-minor compatibility through CMake. Recompile at the version boundary because the context and renderer registry gained fields.

Existing `window(WindowOptions)`, `panel`, frame scopes, and renderer overrides retain their API. Use `appWindow` when you want native title bars, resize handles, anchors, or workspace layout settings. Inside a `dockSpace` callback, the shorthand `window(title, body)` creates an application window. Pass an explicit `WindowOptions` to opt into the existing custom-chrome implementation there.

Use a stable `AppWindowOptions::id` when converting a window with a translated title. Workspace snapshots are distinct from legacy custom-window placement. Load or save `WorkspaceLayout` between ImGui frames. It holds native INI text for the whole context along with Aurelia visibility data.

Choose the ImGui variant for the entire application. The default is `v1.92.9b`; set `AURELIA_IMGUI_DOCKING=ON` before adding Aurelia to select `v1.92.9b-docking`. With an externally supplied ImGui target, provide the matching variant yourself. Enable docking or native multi-viewport at runtime on an owned context via `setWorkspaceFeatures` or configure the ImGui flags in the host for a borrowed context. Multi-viewport requires supporting platform and renderer backends.

Use `find_package(Aurelia 0.3 CONFIG REQUIRED)` for an installed library. See the [integration guide](integration.md) for CPM, FetchContent, add_subdirectory, and package examples.
