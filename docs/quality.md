# Design references and quality checks

The gallery uses immediate-mode composition and application-owned values. These references informed the API without adding dependencies or bundled assets.

- Keep input, navigation and backend frame and atlas ownership in Dear ImGui. Compose visible variants at the painter layer. [Dear ImGui](https://github.com/ocornut/imgui) · [Radix Primitives](https://www.radix-ui.com/primitives) · [shadcn/ui](https://ui.shadcn.com/)
- Define colors by role and use scale and type to establish hierarchy. Presets share widget behavior and renderer slots. [Material Design 3](https://m3.material.io/) · [Fluent 2](https://fluent2.microsoft.design/)
- Animate application-owned target values and provide a reduced-motion path. [Motion](https://motion.dev/)
- Use explicit sizing and nested composition within the frame. [RmlUi](https://github.com/mikke89/RmlUi) · [Slint](https://github.com/slint-ui/slint) · [Yoga](https://github.com/facebook/yoga)

## Run the gallery and record frames

Build the Win32/D3D11 example. Use `--workbench` to open the existing demo. Running with `--capture` renders through the Win32/D3D11 backend with a fixed timestep and writes `aurelia-capture.bmp` in the working directory after frame 45. Use `--page=1` for Components, `--page=2` for the Flow, constraint and measured layout examples, `--page=3` for Animation, `--page=5` for Typography and `--page=10` for the clipped list. Pages are numbered in sidebar order starting at zero.

Capture arguments include `--light`, `--minimal`, `--glass`, `--no-blur`, `--compact`, `--dpi=125`, `--dpi=150`, `--dpi=200`, `--hover`, `--pressed`, `--focus`, `--popup`, `--modal`, `--scroll`, `--autofit` and `--animate --frame=16`. Run captures from separate directories or rename each output. The DPI flag controls the example's layout and font scaling. The host owns OS per-monitor DPI notifications.

CTest covers headless UI integration and optional Win32 render and present. Build `tests/Benchmark` from the same sources against each Release install. Use a separate tree such as `build/benchmarks/current` for each install and write retained results to `artifacts/benchmarks`. The no-argument run checks item visibility outside the timed loop and reports the clipped and fully visible workloads separately. Use `--layout` to compare individual LayoutTree calls with batches of 16 calls. Batched percentiles describe the distribution of batch averages, so an individual slow call can be diluted.

Use `--gpu <path-to-blur.hlsl>` for hardware D3D11 timestamps and `--mixed <path-to-blur.hlsl>` to run those same GPU scenarios immediately after the CPU suite in one process. The CPU metric times the effect submission and clear. The GPU metric uses timestamp queries. The allocation counters cover the executable's C++ allocation hooks and the configured ImGui allocator. WARP tests validate output and host state. On Windows with a hardware device, run `aurelia_d3d11_state_tests --hardware-soak` for a 30-second resize and reinitialization loop.

`--workspace` measures warmed-up CPU frame construction for 1, 4 and 16 floating app windows, plus 4 docked windows when the linked build supports docking. Each window draws an Aurelia button and a clipped 10,000-row ScrollArea. Results include ImGui NewFrame and Render, with an empty backend submission hook. The Win32 demo accepts `--workspace --capture` to capture that page. In the docking build, use `--workspace --no-docking --viewports --no-auto-merge` to open its four panels in separate platform windows.

Run `python tests/Benchmark/compare.py PRE_NEXT CURRENT OPTIMIZED --output RESULTS` with the three paths to the benchmark executables. Add `--shader PATH` to include both D3D11 modes or `--layout-only` to isolate layout. Keep the compiler, build flags and hardware fixed. The runner rotates build order and saves every run, wall time, visibility checks, process working set on Windows, and a summary of the per-run statistics. Configure with `-DAURELIA_BENCH_NEXT=ON` and run with `--next` for equivalent Begin/End, RAII and callback submission, typed Select, Flow, constraint layout and metrics.

Use `--raw` to save ordered individual samples alongside each summary. Raw output takes place after sampling each workload. Reproduce with the same raw-output mode because writing samples can affect subsequent workloads. The summary adds P90, minimum and maximum. Draw commands, vertices and indices come from a separate visibility-check frame and are emitted to stderr. The GPU run also logs the batch retrieval time after the flush. That interval can include waiting for outstanding commands. It measures query retrieval plus the remaining wait, independently of the earlier CPU submission and GPU timestamps.

`-DAURELIA_BENCH_PIPELINE=ON` adds `--pipeline`, covering tree construction, reusable layout measurement and arrangement, manual and managed HUD frames, and frame-info/draw-view retrieval. Build a second executable with `-DAURELIA_BENCH_ALLOCATIONS=OFF` to measure the influence of allocation counters. Values in the allocation columns of that executable are unavailable, and stderr labels the run accordingly. Keep comparisons of the library on the same harness and counter configuration.

The Dear ImGui Test Engine was evaluated for input automation. Its separate licensing and the need to pin and validate the matching engine made native input injection and fixed-frame captures appropriate for this suite. [Dear ImGui Test Engine](https://github.com/ocornut/imgui_test_engine)
