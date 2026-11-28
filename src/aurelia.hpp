#pragma once
#include <Aurelia/context.hpp>
#include <Aurelia/window.hpp>
#include <Aurelia/controls.hpp>
#include <Aurelia/control_options.hpp>
#include <Aurelia/search_reveal.hpp>
#include <Aurelia/scrollbar.hpp>
#include <Aurelia/Style/ui_mode.hpp>
#include <Utils/geometry.hpp>
#include <Aurelia/Renderer/draw.hpp>
#include <Aurelia/widget.hpp>
#include <Aurelia/Renderer/effects.hpp>
#include <Aurelia/Layout/flex_grid.hpp>
#include <Aurelia/popup_motion.hpp>
#include <Aurelia/Layout/layout_tree.hpp>
#include <Aurelia/Layout/virtual.hpp>
#include <Aurelia/input.hpp>
#include <Aurelia/Style/motion.hpp>
#include <Aurelia/Extensions/markdown.hpp>
#include <Aurelia/Extensions/inspector.hpp>
#include <Utils/history.hpp>

// v0.3 spelling for callers that use the umbrella header. Symbols changed.
namespace Aurelia {
namespace layout = Layout;
namespace effects = Renderer;
namespace controls = Controls;
namespace popup = Popup;
namespace scroll = Scroll;
namespace search = Search;
}
namespace Aurelia::Renderer {
namespace D3D11 {}
namespace d3d11 = D3D11;
}
namespace aurelia = Aurelia;
