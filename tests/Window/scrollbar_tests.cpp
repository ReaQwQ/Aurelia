#include <Aurelia/scrollbar.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool value,const char* reason) {
    if (!value) throw std::runtime_error(reason);
}
template<class T> void reject(T fn) {
    try { fn(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Scrollbar validation accepted invalid parameters");
}
}
int main() {
    using namespace Aurelia;
    const auto top=Scroll::thumb(100,300,0,90,20);
    const auto middle=Scroll::thumb(100,300,150,90,20);
    const auto bottom=Scroll::thumb(100,300,300,90,20);
    check(top.start==0 && std::abs(top.length-22.5f)<1e-5f,"incorrect proportional thumb");
    check(std::abs(middle.start-(90-22.5f)*0.5f)<1e-5f,"thumb midpoint drift");
    check(std::abs(bottom.start+bottom.length-90.0f)<1e-5f,"thumb bottom drift");
    check(Scroll::thumb(100,0,0,90,20).length==0,"no scrollbar without overflow");
    check(Scroll::thumb(100,5000,999999,15,40).length==15,"minimum must clamp to short track");
    check(Scroll::thumb(100,300,-200,90,20).start==0,"negative offset must clamp");
    reject([]{ (void)Scroll::thumb(100,-1,0,90,20); });
    reject([]{ (void)Scroll::thumb(100,20,std::numeric_limits<float>::infinity(),90,20); });
    const float full=Scroll::approach(0,100,0.2f,0.15f);
    const float half=Scroll::approach(Scroll::approach(0,100,0.1f,0.15f),100,0.1f,0.15f);
    check(std::abs(full-half)<0.0001f,"easing must be frame-rate independent");
    check(Scroll::approach(4,100,0,0.2f)==4,"zero delta must not advance");
    check(Scroll::approach(4,100,0.1f,0)==100,"zero-duration animation must snap");
    reject([]{ (void)Scroll::approach(0,1,-1,0.2f); });
    ScrollbarTheme style{};
    Scroll::validate(style,1.0f);
    style.hoverThumbWidth=style.hitWidth+1;
    reject([&]{ Scroll::validate(style,1); });
    style={}; style.idleOpacity=2;
    reject([&]{ Scroll::validate(style,1); });
    style={}; style.fadeSeconds=std::numeric_limits<float>::quiet_NaN();
    reject([&]{ Scroll::validate(style,1); });
    constexpr float maximum = (std::numeric_limits<float>::max)();
    check(std::isfinite(Scroll::approach(-maximum,maximum,0.1f,0.2f)),"finite interpolation");
    style = {};
    style.wheelStep = maximum;
    reject([&]{ Scroll::validate(style,2); });
    std::cout << "Scrollbar geometry, continuity, clamping and validation passed\n";
}
