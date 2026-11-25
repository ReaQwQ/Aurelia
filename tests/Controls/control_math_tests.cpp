#include <Controls/controls.hpp>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace aurelia::controls;
namespace {
void require(bool test, const char* message) { if(!test) throw std::runtime_error(message); }
template<class F> void rejects(F&& action) {
    try { action(); } catch(const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid slider parameters accepted");
}
}
int main() {
    require(std::abs(valueAt(-200,20,120,60,8000)-60)<0.001f,"left clamp");
    require(std::abs(valueAt(70,20,120,60,8000)-4030)<0.01f,"midpoint");
    require(valueAt(200,20,120,60,8000)==8000,"right clamp");
    require(fraction(4030,60,8000)>0.499f && fraction(4030,60,8000)<0.501f,"fraction");
    Range r{25,75};
    require(nearestHandle(26,0,100,r,0,100)==Handle::Low,"nearest low");
    require(nearestHandle(74,0,100,r,0,100)==Handle::High,"nearest high");
    require(nearestHandle(50,0,100,r,0,100)==Handle::Low,"stable midpoint tie");
    auto a=setHandle(r,Handle::Low,90,0,100);
    require(a.low==75 && a.high==75,"low cannot cross high");
    auto b=setHandle(r,Handle::High,-10,0,100);
    require(b.low==25 && b.high==25,"high cannot cross low");
    require(nearestHandle(80,0,100,a,0,100)==Handle::High,"overlap high select");
    // Invalid or incomplete input must leave the application value intact.
    require(parseNumber(" 0.75 ",0,1).value_or(-1)==0.75f,"typed scalar commits");
    require(parseNumber("+2.5",0,10).value_or(-1)==2.5f,"leading plus accepted");
    require(parseNumber("-999",0,10).value_or(-1)==0.0f,"typed scalar lower clamp");
    require(parseNumber("999",0,10).value_or(-1)==10.0f,"typed scalar upper clamp");
    require(!parseNumber("",0,1).has_value() &&
            !parseNumber("-",0,1).has_value() &&
            !parseNumber("1oops",0,1).has_value() &&
            !parseNumber("nan",0,1).has_value() &&
            !parseNumber("inf",0,1).has_value(),"malformed/nonfinite inputs rejected");
    require(formatNumber(1.2345f,2)=="1.23","decimal formatter");
    const auto lowerEdited=setHandle({20,80},Handle::Low,
        *parseNumber("90",0,100),0,100);
    require(lowerEdited.low==80 && lowerEdited.high==80,"typed lower endpoint cannot pass upper");
    const auto upperEdited=setHandle({20,80},Handle::High,
        *parseNumber("-10",0,100),0,100);
    require(upperEdited.low==20 && upperEdited.high==20,"typed upper endpoint cannot pass lower");
    rejects([] { (void)formatNumber(1,7); });
    rejects([] { (void)valueAt(1,0,0,0,1); });
    rejects([] { (void)valueAt(1,0,1,5,5); });
    rejects([] { (void)fraction(std::numeric_limits<float>::infinity(),0,1); });
    rejects([] { (void)setHandle({80,20},Handle::Low,1,0,100); });
    rejects([] { (void)nearestHandle(1,0,100,{0,101},0,100); });
    constexpr float maximum = (std::numeric_limits<float>::max)();
    require(nearestHandle(maximum,-maximum,maximum,{0,1},0,1)==Handle::High,
            "wide track handle selection");
    require(!parseNumber("+-2",-10,10).has_value(),"mixed leading signs rejected");
    std::cout << "Control geometry and invalid range QA passed\n";
}
