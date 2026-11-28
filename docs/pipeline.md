# Frame pipeline and render integration

## Processing and ownership

| Frequency | Responsibility | Source |
|---|---|---|
| Context initialization and shutdown | Owned or borrowed ImGui context, lifetime token, widget history and renderer registry | `src/Aurelia/context.cpp` |
| Backend initialization, resize and replacement | Host manages ImGui platform and renderer backends, devices, swap chains, framebuffers and effect resources | `examples/win32_dx11/main.cpp`, `src/Aurelia/Renderer/D3D11/effect_backend.cpp` |
| Frame | Native backend preparation, ImGui frame, then Aurelia animations, notification aging and item ID reset. Host submits generated draw data | `src/Aurelia/context.cpp` |
| Window, panel and scope | Validate native Window ownership, establish the layout and push or pop the relevant style, font, clip or ID | `src/Aurelia/context.cpp`, `src/Aurelia/Layout/layout.cpp` |
| Widget | Resolve options and geometry, validate the ID, submit the native item, capture its input state, animate and invoke the renderer | `src/Aurelia/context.cpp`, `src/Aurelia/controls_ui.cpp` |
| Paint | Standard painting uses DrawList geometry and text. Standard Button can skip paint when its outline misses the clip. Custom renderers are still invoked as before | `src/Aurelia/Renderer/ImGui/renderer.cpp`, `src/Aurelia/Renderer/draw.hpp` |

In the external path the host surrounds `ui.frame` with its own ImGui NewFrame, Render and submission. In the managed path `renderFrame` selects the target context, invokes backend preparation, starts ImGui and Aurelia, invokes the UI callback once, closes Aurelia and ImGui, and passes the resulting draw data to the submission hook. It restores the previously selected ImGui context on return and on exceptions. Backend setup, render target selection, state restoration around submission, resize, and Present remain host responsibilities. The DX11 example keeps Blur execution immediately before starting the native UI frame and uses the stock ImGui DX11 backend for submission.

```cpp
ui.renderFrame(
    [&] { backendNewFrame(); },
    [&](Aurelia::Context& frame) {
        frame.window("Settings", [&] { frame.button("Apply"); });
        const auto info = frame.frameInfo();
        frame.foreground().text({12, info.displaySize.y - 24}, "HUD", IM_COL32_WHITE);
    },
    [&](ImDrawData& drawData) { submitDrawData(drawData); });
```

A managed frame requires an idle target context, and rejects nested managed frames and an already active Aurelia frame. The hooks run on the UI thread. Keep the target context alive and selected through the preparation and UI hooks. Balance native Begin/End and Push/Pop within each hook, including on exceptions. Use Aurelia scope APIs for exception-safe UI construction. Treat draw data as borrowed until the next native NewFrame, and finish all use before invalidating backend resources. With a borrowed context, shut down Aurelia before the host destroys the ImGui context. The Win32 sample `--pipeline-hud` exercises GUI and HUD submission in one frame.

## Snapshots and live state

`frameInfo()` and `currentWindow()` return values captured at the call site. The FPS is the native ImGui rolling frame rate, and the frame index belongs to the native context. Mouse and key queries use ImGui's current frame state. Key queries accept named ImGui keys. Aurelia reads current font, style, clip, input flags, and cursor state at their point of use. External ImGui pushes, dynamic style changes and viewport state can affect subsequent calls in the same frame.

`background()` and `foreground()` target the main viewport DrawLists. `draw()` targets the current native Window. Draw operations use ImGui screen coordinates. To place something relative to a window, offset by `currentWindow().position`. The backend applies framebuffer scaling. `DrawView` checks the Context lifetime, native frame, and originating Window before exposing its list. It uses the existing lifetime token without a per-view heap allocation. Complex primitives can reuse `DrawTo` with `view.native()`. Check once for a batch of primitives and finish using the raw reference before changing its frame or Window.

## Layout and hot path

The private ID registration helper runs after the public Widget entry point has validated the frame. It still checks keys, renderer reentry and duplicates before native item submission. Settled paint colors take the exact endpoints of existing color interpolation. Style, disabled state, current native Window and FontAtlas are left live because host operations can change them inside a frame.

The owning `layoutTree(root, bounds)` overload returns independent geometry. Validation and initial measurement share a bounded inline arena with upstream allocation when necessary. Responsive remeasurement uses shorter-lived arenas. The `layoutTree(root, bounds, workspace, result)` overload also reuses the caller's Flex scratch and output capacity. Each call recalculates geometry from the supplied tree and bounds. Use separate workspaces for concurrent calls. Wide branches, grids and buffer growth can allocate. An exception clears the reusable result while preserving its vector capacity.

See [benchmark methodology](quality.md) for phase isolation and measurement limits.
