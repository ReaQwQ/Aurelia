#include <Animation/popup_motion.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace aurelia::popup;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
template<class F> void reject(F&& f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Expected rejection");}
}
int main(){
    MotionStore s;bool missing=false;
    try{(void)s.update(1,true);}catch(const std::logic_error&){missing=true;}
    check(missing,"beginFrame required");reject([&]{s.beginFrame(-1);});
    s.beginFrame(0.04f);
    const auto opening=s.update(42,true,0.2f);
    check(opening.phase==Phase::Opening && opening.interactive && opening.visible,"opening state");
    check(std::abs(opening.progress-0.2f)<1e-5f,"opening progress");
    bool duplicate=false;
    try{(void)s.update(42,true);}catch(const std::logic_error&){duplicate=true;}
    check(duplicate,"duplicate update detection");
    s.beginFrame(0.02f);
    const auto closing=s.update(42,false,0.2f);
    check(closing.phase==Phase::Closing && closing.visible && !closing.interactive,"closing state");
    check(std::abs(closing.progress-0.1f)<1e-5f,"continuous reverse");
    s.beginFrame(0.04f);const auto reopened=s.update(42,true,0.2f);
    check(reopened.phase==Phase::Opening && reopened.progress>closing.progress,"reopen reverse");
    s.beginFrame(0.2f);check(s.update(42,true,0.2f).phase==Phase::Open,"fully open");
    s.beginFrame(0.2f);auto closed=s.update(42,false,0.2f);
    check(closed.phase==Phase::Closed && !closed.visible && s.size()==0,"reclaim closed");
    s.beginFrame(0.1f);check(s.update(90,false).phase==Phase::Closed && s.size()==0,"unseen closed does not allocate");
    check(s.update(12,true,0).phase==Phase::Open,"instant open");
    s.beginFrame(0);check(s.update(12,false,0.1f,false).phase==Phase::Closed,"motion disabled");
    reject([&]{(void)s.update(0,true);});
    reject([&]{(void)s.update(1,true,std::numeric_limits<float>::quiet_NaN());});
    reject([&]{s.beginFrame(std::numeric_limits<float>::infinity());});
    s.clear();check(s.size()==0,"clear");
    std::cout<<"Popup lifecycle QA passed\n";
}
