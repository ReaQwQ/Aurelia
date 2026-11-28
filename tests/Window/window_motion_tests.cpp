#include <Aurelia/window.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class Fn> void rejects(Fn fn) {
    try { fn(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid window motion input was accepted");
}
}

int main() {
    using namespace Aurelia;
    constexpr float eps=0.00001f;
    const Rect viewport{{25.0f,40.0f},{825.0f,640.0f}};
    const ImVec2 size{250,150};
    const auto middle=clampWindowPosition({80,90},size,viewport);
    check(middle.x==80 && middle.y==90,"An in-bounds drag must remain unchanged");
    const auto topLeft=clampWindowPosition({-200,-200},size,viewport);
    check(topLeft.x==25 && topLeft.y==40,"Top/left motion escaped viewport");
    const auto bottomRight=clampWindowPosition({5000,5000},size,viewport);
    check(bottomRight.x==575 && bottomRight.y==490,"Bottom/right motion escaped viewport");
    const auto tiny=clampWindowPosition({5000,5000},{1000,800},viewport);
    check(tiny.x==25 && tiny.y==40,"Oversize window should align to viewport origin");
    rejects([&]{ (void)clampWindowPosition({0,0},{0,5},viewport); });
    rejects([&]{ (void)clampWindowPosition({0,0},size,{{0,0},{0,1}}); });
    rejects([&]{ (void)clampWindowPosition({std::numeric_limits<float>::quiet_NaN(),0},size,viewport); });
    // Captured background must follow the position, not the initial WindowOptions.bounds.
    const Rect moved{{bottomRight.x,bottomRight.y},
                     {bottomRight.x+size.x,bottomRight.y+size.y}};
    const auto uv=windowUV(moved,viewport);
    check(std::abs(uv.min.x-550.0f/800.0f)<eps &&
          std::abs(uv.min.y-450.0f/600.0f)<eps &&
          std::abs(uv.max.x-1.0f)<eps && std::abs(uv.max.y-1.0f)<eps,
          "Moved backdrop UV no longer matches captured viewport");
    std::cout << "Window motion and moving backdrop UV PASS\n";
}
