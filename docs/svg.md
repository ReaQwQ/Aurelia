# Draw SVG assets

Aurelia uses LunaSVG to parse and rasterize static SVG assets. A parsed asset can be drawn at several sizes. The cache uploads a texture for each needed raster size and reuses that texture on subsequent draws.

## Build and link

SVG support defaults to OFF. Enable `AURELIA_ENABLE_SVG` before adding Aurelia with `add_subdirectory` or FetchContent. With CPM, pass it as a package option.

```cmake
CPMAddPackage(
    NAME Aurelia
    GITHUB_REPOSITORY ReaQwQ/Aurelia
    GIT_TAG <revision-containing-svg-support>
    OPTIONS "AURELIA_ENABLE_SVG ON"
)
target_link_libraries(my_app PRIVATE aurelia::svg)
```

`aurelia::svg` links `aurelia::aurelia` transitively. For an installed build, enable SVG at build time, install Aurelia with its dependencies into one prefix, and use `find_package(Aurelia CONFIG REQUIRED COMPONENTS svg)` with the same target. A host ImGui target works as described in the [integration guide](integration.md). A source build with SVG enabled needs C and C++ compilers.

SVG-enabled Aurelia reserves the LunaSVG and PlutoVG targets for its bundled builds. An existing external target causes configuration to fail. A later package lookup can reuse the bundled target in the same CMake scope. Linking separate copies into the same binary is unsupported because the upstream libraries use the same symbols.

When upgrading Aurelia, rebuild both the EXE and any DLLs that use its C++ types. Use the same Dear ImGui build and compatible compiler and CRT settings across the DLL boundary.

## Load and draw

Attach the host texture callbacks once after initializing Aurelia. Load trusted SVGs during startup or asset changes. The string and byte-span overloads consume their input during the call, so the source buffer can be released immediately. Windows RCDATA resources can be passed as a byte span.

```cpp
#include <aurelia.hpp>

ui.svg().setTextureBackend({host, uploadRgba, retireTexture});
const auto settings = ui.svg().load(settingsSource, {.mode = aurelia::SvgMode::Monochrome});
const auto logo = ui.svg().load(logoSource);

// Inside an Aurelia frame.
ui.foreground().svg(logo, {{12, 12}, {144, 48}});

// Inside an Aurelia window or panel.
ui.icon(settings, {.size = {20, 20}, .tint = ui.theme().colors.text});
if (ui.iconButton("Settings", settings)) openSettings();
(void)ui.iconButton("##Search", settings, {.button = {.tooltip = "Search"}});
```

`load` returns an empty handle if the asset is rejected. A handle is copyable and belongs to the context that loaded it. A successful `replace` keeps the handle and starts a new revision. A failed replacement preserves the previous revision. `unload` and context shutdown invalidate all copies of the affected handles. Invalid or foreign handles skip SVG painting. The context retains parsed documents until they are unloaded or shut down, so keep one handle per asset and reuse it.

`ui.draw()`, `ui.background()`, and `ui.foreground()` use the same frame-checked DrawView contract as other primitives. `DrawTo(list, handle, bounds, tint)` accepts the host's draw list during the active Aurelia frame. Use a draw list from that frame and context. Both forms append decorative geometry and skip item registration. `icon` reserves layout space. `iconButton` uses the stock button's ID, focus, input, disabled state and `Response`. A `##` label gives the button a stable ID and centers the icon. Custom button renderers receive `ButtonPaintData::leadingWidth` for laying out their caption.

## Color, DPI, and cache

`Original` preserves SVG colors and gradients. Use the default white draw tint to preserve the rendered color. `Monochrome` writes white RGB with the rendered coverage and opacity as alpha. ImGui multiplies that mask by the draw tint, so tint, animated color, and opacity changes reuse the texture. SVG `currentColor` resolves through the document's CSS `color` property in LunaSVG, with black as the default. Monochrome tint is applied later to the entire alpha mask, including shapes with explicitly specified SVG colors. Icon buttons use their theme foreground for monochrome icons and reduce opacity for disabled original-color icons.

Draw bounds use ImGui screen coordinates. The SVG viewport is centered and fitted into those bounds using its intrinsic aspect ratio, while LunaSVG applies the SVG's `viewBox` and `preserveAspectRatio`. Widgets multiply layout sizes by `ui.scale()` once. Raster density then comes from `ImGuiIO::DisplayFramebufferScale`. For a 20-unit icon at density 1.25 and UI scale 1.0, Aurelia uploads 25 × 25 pixels. The Win32 demo uses physical ImGui coordinates and expresses its scale through `ui.setScale`. Align the destination bounds to your framebuffer pixel grid where appropriate. SVG drawing preserves fractional positions.

Raster sizes through 64 pixels on each axis are exact after rounding up. Larger axes use 16-pixel steps. Repeated draws use the cached texture for the same asset revision and raster size. Mode belongs to the revision, and binding a texture backend starts a fresh texture generation. The default least-recently-used cache holds up to 256 textures and 32 MiB of RGBA texels. `setTextureBackend` accepts custom limits. If a new texture cannot fit because the available entries are still in use for submission, that draw is skipped and can retry after submission. `stats()` exposes cache and upload counters plus the total texel payload. A replacement upload can briefly coexist with the textures it will evict. The host's GPU allocation size may also include pitch, alignment, metadata, and retired resources. A native frame remembers up to 256 failed size keys before deferring further misses to the next frame.

## Host texture lifetime

The host implements the two `SvgTextureBackend` callbacks. `upload` consumes the provided straight-alpha RGBA8 pixels and row stride synchronously. Return an `ImTextureID` compatible with the host's ImGui renderer, or `ImTextureID_Invalid` if creation fails. Release any partially created host resources before returning failure. The span is transient. Use clamp sampling and a straight-alpha blend state. Aurelia extends neighboring RGB into fully transparent pixels for bilinear filtering. Painted pixels retain the straight RGBA values reconstructed by LunaSVG, including their quantization. For monochrome textures, fully transparent pixels also have white RGB.

```cpp
ui.renderFrame(preparePlatformAndRenderer, drawUi, [&](ImDrawData& data) {
    renderDrawData(data);
});
ui.svg().finishFrame();
```

Call `finishFrame()` on the UI thread after all affected ImGui draw data has been consumed by the renderer or discarded. If the renderer queues draw data to another thread, wait until that thread has consumed it. The cache pins textures until this point, including entries invalidated by a replacement during a frame. The host's `retire` callback then owns API-specific GPU lifetime. With explicit graphics APIs, defer destruction and descriptor recycling to the relevant GPU fence. The [D3D11 example adapter](../src/Aurelia/Extensions/SVG/D3D11/texture.hpp) releases its view reference after submission and uses the D3D11 runtime's deferred destruction.

If managed frame construction throws before ImGui produces DrawData, Aurelia releases pins acquired by that discarded frame. Earlier submissions keep their pins. Once the submit callback starts, the host determines whether DrawData was consumed, queued or discarded, including on exception. Call `finishFrame()` only when all affected data is accounted for. External frames use the same explicit notification after the host ends or discards the ImGui frame.

Before changing devices or renderers, finish or discard outstanding draw data, call `finishFrame()`, and call `setTextureBackend({})` while the old callback and device are valid. Bind the new backend to upload textures on demand from the retained documents. Before shutdown or DLL unload, finish submission or discard it, release the cache with `setTextureBackend({})` or `ui.shutdown()`, and drain any host retirement queue before unloading the code or device that owns it. The same contract applies to owned and borrowed ImGui contexts. Borrowed ImGui contexts must outlive Aurelia. Callbacks must stay valid through cache teardown and must not reenter the cache. Cache access runs on the UI thread.

Aurelia uses the public `ImTextureID` and `ImTextureRef` draw APIs. ImGui 1.92.9b's `RendererHasTextures` still governs the renderer's ImGui texture requests, including the font atlas. SVG textures work with either renderer path when the renderer accepts the host-provided texture ID.

## Supported assets and limits

LunaSVG handles static SVG paths and shapes, fills, strokes, line caps and joins, transforms, gradients, opacity, and clip paths. The gallery assets are authored for this example. SVG image elements, script, animation, external resources, automatic font loading, and embedded raster images are outside this integration. Convert asset text to paths for consistent rendering. The source limit is 1 MiB, intrinsic dimensions must be finite and within 0.0001–10,000,000 units, and each raster is limited to 2,048 pixels per axis and 4,194,304 pixels total. These limits are intended for trusted UI assets and provide no sandbox for untrusted SVG.

Aurelia builds the pinned [LunaSVG 3.5.0](https://github.com/sammycage/lunasvg/tree/v3.5.0) sources and the bundled PlutoVG 1.3.1 as static libraries. It disables system font loading and replaces the dependency's image loading function with an empty result in the build directory. The build also rejects SVG documents that end with a recognized element still open. LunaSVG and PlutoVG use the MIT license. PlutoVG incorporates rasterizer code from the FreeType Project under the [FreeType Project License](../cmake/licenses/FreeType-FTL.TXT). The install includes these notices.

## Gallery and benchmark

Build the Win32 example with SVG support, then launch `aurelia_example --svg-gallery`. The capture switches include `--capture`, `--dpi=125`, `--compact`, `--hover`, `--pressed`, and `--warp`. Capture mode saves the D3D11 back buffer as `aurelia-capture.bmp` in the working directory.

Build the [benchmark harness](../tests/Benchmark) against an installed SVG-enabled package, then run `aurelia_benchmark --svg`. It reports per-icon geometry and warm draw timings with cache counters, plus separate parsing, rasterization, upload and resize scenarios. The Windows build with D3D11 effects measures CPU time for creating GPU texture resources. Use `--svg-warp` to run it on WARP. The allocation counters cover C++ allocations in the executable and ImGui's configured allocator. Driver allocations and dependency C allocation calls are outside those counters.
