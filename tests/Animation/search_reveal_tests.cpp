#include <Animation/search_reveal.hpp>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace aurelia::search;
namespace {
void check(bool b,const char* why) { if(!b) throw std::runtime_error(why); }
template<class F> void invalid(F f) {
    try { f(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid search parameter accepted");
}
}
int main() {
    auto closed = centered(100, 220, 0);
    auto half = centered(100, 220, .5f);
    auto full = centered(100, 220, 1);
    check(closed.left==closed.right && closed.left==100,"reveal must originate at centre");
    check(half.left==45 && half.right==155,"reveal must expand symmetrically");
    check(full.left==-10 && full.right==210,"full reveal extents");
    check(advance(0,true,.08f,.16f)==.5f,"open timing");
    check(advance(1,false,.08f,.16f)==.5f,"close timing");
    check(advance(.9f,true,2,.16f)==1,"progress upper clamp");
    check(advance(.1f,false,2,.16f)==0,"progress lower clamp");
    check(matches("General Settings","SET") && !matches("Other","Search"),"ASCII search");
    check(matches("Anything",""),"empty search selects all");
    invalid([] { (void)centered(0,100,std::numeric_limits<float>::quiet_NaN()); });
    invalid([] { (void)advance(0,true,0,0); });
    std::cout << "Symmetric search reveal and filtering tests passed\n";
}
