# Integrate Aurelia

Aurelia is a C++20 immediate-mode UI library built on Dear ImGui **v1.92.9b**. It provides styled windows and panels, custom controls, layouts, animations, notifications, and CPU-side composition planning. The UI library builds as a static archive. The optional Windows D3D11 effects library builds separately.

## Build and link

CMake 3.21 or later is required. Use the same Dear ImGui revision, compiler ABI, configuration, compatible CRT, and ImGui build settings throughout each application. Aurelia uses the consuming build's CRT setting.

| CMake option | Purpose |
| --- | --- |
| `AURELIA_IMGUI_TARGET` | Name of an existing target that provides Dear ImGui headers, compile definitions and link symbols. |
| `AURELIA_IMGUI_DIR` | Path to a v1.92.9b checkout. With a host target it only supplies backend sources for the optional demo. |
| `AURELIA_BUILD_EXAMPLE` | Win32/D3D11 demo. |
| `AURELIA_BUILD_TESTS` | Unit, lifecycle, embedding and platform-appropriate integration tests. |
| `AURELIA_ENABLE_D3D11_EFFECTS` | Enables the separate `aurelia::effects_d3d11` target on Windows. |
| `AURELIA_ENABLE_GPU_SMOKE` | Runs the Windows demo's native render/present smoke test when demo and tests are enabled. |
| `AURELIA_ENABLE_SVG` | Builds the optional `aurelia::svg` archive. See the [SVG guide](svg.md). |

Tests default to ON in a top-level build. D3D11 effects default to ON in a top-level Windows build. The demo defaults to ON there when effects are enabled and Aurelia manages ImGui. The three options default to OFF for dependencies. Without an existing ImGui target, Aurelia uses the supplied checkout, a vendored `external/imgui` checkout, or FetchContent, in that order.

### Local development

`just qa` builds and tests Debug in `build/debug`. Use `just --set config Release qa` for `build/release`, or `just qa-all` for both. The equivalent CMake commands for Debug are below. Use `Release` and `build/release` for Release.

```sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --config Debug --parallel
ctest --test-dir build/debug -C Debug --output-on-failure --no-tests=error
```

Use separate trees under `build/` for other generators, compilers, and checks. Place durable measurement and validation outputs under `artifacts/`, which is ignored by Git.

### Existing CMake application

```cmake
# Define my_imgui before adding Aurelia. Omit this setting to use bundled ImGui.
set(AURELIA_IMGUI_TARGET my_imgui)
add_subdirectory(external/Aurelia)
target_link_libraries(my_app PRIVATE aurelia::aurelia)
```

FetchContent and CPM use the same target and options. For source archives or local clones, use:

```cmake
include(FetchContent)
FetchContent_Declare(Aurelia SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/Aurelia")
FetchContent_MakeAvailable(Aurelia)
target_link_libraries(my_app PRIVATE aurelia::aurelia)
```

```cmake
include(cmake/CPM.cmake)
CPMAddPackage(NAME Aurelia SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/Aurelia")
target_link_libraries(my_app PRIVATE aurelia::aurelia)
```

With a Git distribution, use the Aurelia repository and pin a revision via `GIT_REPOSITORY` and `GIT_TAG` in place of `SOURCE_DIR`. The [embedding fixture](tests/Embedding) exercises these entry points with a local checkout.

### Installed package

```sh
cmake -S . -B build/package -DCMAKE_BUILD_TYPE=Release -DAURELIA_BUILD_EXAMPLE=OFF -DAURELIA_BUILD_TESTS=OFF
cmake --build build/package --config Release
cmake --install build/package --config Release --prefix build/stage
```

Point `CMAKE_PREFIX_PATH` at the install prefix and link:

```cmake
find_package(Aurelia CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE aurelia::aurelia)
```

A bundled build installs the ImGui static archive and its headers. A package built with external ImGui expects that target to exist before `find_package`. Set `AURELIA_IMGUI_TARGET` in the consuming build if the installed dependency has a different target name. Install each configuration needed by the consumer. Existing `Aurelia::Aurelia`, `Aurelia::EffectsPlan` and, when enabled, `Aurelia::EffectsD3D11` target names are also available.

## Frame and context ownership

A standalone app can call `ui.initialize()` to create an owned ImGui context and select it with `ImGui::SetCurrentContext(ui.imguiContext())`. Configure fonts and initialize your platform and renderer backends while that context is selected. The Win32 example shows the complete startup, render, resize and teardown sequence. Try it with `just run` or build `aurelia_example` with CMake.

An existing application can attach Aurelia to its context. This example draws inside one of the host's frames:

```cpp
aurelia::AureliaContext ui;
ui.initialize(hostImGuiContext);  // ui{hostImGuiContext} also works.
ui.notify("Ready");              // May run between ImGui frames.

// After host backend NewFrame calls and ImGui::NewFrame(), on the UI thread.
{
    aurelia::AureliaContext::FrameScope frame(ui);
    aurelia::WindowOptions options{};
    options.bounds = {{40, 40}, {480, 350}};
    if (aurelia::AureliaContext::WindowScope window(ui, "Tools", options); window) {
        if (aurelia::AureliaContext::PanelScope panel(ui, "Main"); panel) {
            ui.text("Aurelia");
            if (ui.button("Run")) ui.notify("Started");
        }
    }
    ui.drawNotifications({{0, 0}, ImGui::GetIO().DisplaySize});
}
// Host calls ImGui::Render() and submits GetDrawData() through its renderer.
```

Keep scopes nested in declaration order and destroyed before the ImGui frame ends. The existing `beginFrame/endFrame`, `beginWindow/endWindow` and `beginPanel/endPanel` APIs remain available. Pair every successful Begin with End, including when Begin returns false. Use `cancelFrame()` to unwind Aurelia scopes after an exception in a manual frame, after closing any raw ImGui scopes your own code opened. `PanelScope::finish()` lets callers explicitly handle scrollbar errors, which its destructor cannot propagate.

Initialization preserves the previously selected ImGui context. Aurelia manages its own state and an ImGui context it created. The host manages backend initialization and shutdown, frame submission, input, font atlas changes, and selection of the current ImGui context. For an owned context, stop drawing and shut down the backends before `ui.shutdown()`. For a borrowed context, shut down Aurelia before the host destroys that context. Shutdown is idempotent and clears frame state, font registrations, caches and notifications. Theme, scale and renderer configuration persist across reinitialization.

### DLLs and threads

Link the plugin target privately against `aurelia::aurelia`. Export your own initialization, draw and shutdown entry points. Schedule them on the host UI thread and call shutdown before unloading the plugin. For a private UI context, the plugin can use the bundled ImGui and operate within its own module. When borrowing across an EXE/DLL boundary, link both modules to the **same shared ImGui build** and configure any custom ImGui allocators before creating contexts. Use consistent `imconfig.h`, `IMGUI_API` imports/exports, and ABI/CRT options. Keep C++ objects, exceptions and ownership of allocated data inside the module that created them. The test plugin and host demonstrate an explicit C interface and reload sequence.

Keep all methods on the UI thread, including notification registration and teardown. Marshal notifications from worker threads through the host's dispatch queue. A thread may have one active Aurelia frame at a time. Different Aurelia contexts may run sequentially on the same ImGui context or on independently selected contexts. Use distinct top-level ImGui window IDs when contexts share an ImGui context. Dear ImGui's default global current-context pointer requires serialized access across threads. Finish drawing and submitting GPU work according to the renderer's lifetime contract before releasing resources.

## Styling, fonts and rendering

- Copy `ui.theme()`, modify its palette, metrics, typography or motion values, then call `ui.setTheme(theme)`. Theme validation runs before assigning the new values. `ui.setScale(dpiScale)` controls Aurelia geometry. Set ImGui's `FontScaleDpi` and backend framebuffer scale where appropriate for the host.
- Fonts are atlas-owned. Register existing fonts with `ui.fonts().registerFont(role, font)` or explicitly call `loadSystemFonts(atlas)`. Clear or replace registrations before invalidating atlas-owned pointers. For dynamic font textures, use an ImGui v1.92 backend supporting `ImGuiBackendFlags_RendererHasTextures`.
- Populate slots in `RendererRegistry` such as `button`, `window` or `panel`. Call `ui.setRenderers(registry)` to start with the built-ins, or `ui.overrideRenderers(registry)` to replace only the supplied callbacks. Callbacks receive a `PaintContext` with the active draw list, fonts, theme and scale. Balance raw ImGui state in custom callbacks and keep the context selected during invocation. Change the registry and tear down the context outside painter callbacks.
- Use `ui.animate<aurelia::Spring>(widget.id, "hover", target)` with a stable widget ID. State is scoped to the Aurelia context. Inactive animation, interaction and window drag entries are periodically reclaimed. A window whose drag entry expired resumes using its supplied bounds. ImGui's own window and settings state is managed by the host.
- Any compatible ImGui renderer can render the core UI. For D3D11 backdrop effects, link `aurelia::effects_d3d11`, pass your shader path to `BlurResources::initialize` and submit via an immediate context on the same device. Install places `blur.hlsl` under `share/aurelia` by default. The backend records isolated passes in a reusable deferred context and submits with state restore enabled. Reacquire output after resize or device recreation, and call `release()` for explicit teardown. Use the ordinary window fill when effects are unavailable.

See the [UI guide](guide.md) and [frame pipeline](pipeline.md) for more examples.
