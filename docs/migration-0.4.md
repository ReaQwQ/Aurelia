# Migrating from Aurelia v0.3

Include `<aurelia.hpp>` and continue linking `aurelia::aurelia`. The canonical C++ namespace is now `Aurelia`. Use `Aurelia::Layout`, `Aurelia::Renderer`, `Aurelia::Renderer::D3D11`, and `Aurelia::Extensions::{SVG,Markdown,Inspector}`. Common types such as `Context`, `Response`, and `SvgHandle` remain at the root. The umbrella exposes the old root spelling and selected nested spellings as aliases.

Recompile the host and all affected plugins together. The namespace and context layout change binary symbols. An alias cannot preserve a previous forward declaration or binary symbol. If you declare templates or provide overloads for argument-dependent lookup, use the canonical type and its defining namespace. Do not reopen the `aurelia` alias to declare new names. Keep C++ objects and exceptions inside their owning DLL when possible.

| v0.3 use | v0.4 use |
|---|---|
| `<Core/context.hpp>` | `<aurelia.hpp>` or `<Aurelia/context.hpp>` |
| `<Draw/draw.hpp>`, separate draw specification/style headers | `<Aurelia/Renderer/draw.hpp>` |
| `<Effects/effect_plan.hpp>`, `<Effects/composition_plan.hpp>` | `<Aurelia/Renderer/effects.hpp>` |
| `<Effects/D3D11/effect_backend.hpp>` | `<Aurelia/Renderer/D3D11/effect_backend.hpp>` |
| `<Svg/svg.hpp>` | `<Aurelia/Extensions/SVG/Core/svg.hpp>` |
| SVG build option and library | Remove `AURELIA_ENABLE_SVG`. Link `aurelia::aurelia`. `aurelia::svg` is an interface target for existing builds. |
| Source-relative shader path | `src/Aurelia/Renderer/D3D11/Assets/blur.hlsl`. Installed packages expose `Aurelia_D3D11_SHADER`. |

Slider and RangeSlider paint the current value while captured. Position animation still applies to programmatic changes. The legacy draggable `WindowOptions` tracks the pointer from its original grab offset through viewport clamps. The native `AppWindow` and `dragRegion` paths keep ImGui's movement behavior.

The SVG renderer remains lazy. Upload and retirement callbacks, frame consumption, and GPU resource lifetime remain host responsibilities. See [integration](integration.md), [SVG](svg.md), and [productivity](productivity.md).
