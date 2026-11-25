#include <Notifications/toast.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
#include <stdexcept>
using namespace aurelia;
template<class F> bool fails(F&& f) {try {f();}catch(const std::exception&){return true;}return false;}
int main() {
    ToastManager t;
    assert(fails([&]{t.push("");}));
    assert(fails([&]{t.push("bad",0);}));
    assert(fails([&]{t.tick(-0.01f);}));
    t.push("Settings applied",2);
    assert(t.entries().size()==1&&t.entries()[0].opacity()==0);
    assert(t.entries()[0].slideProgress()==0);
    t.tick(0.20f);
    assert(t.entries().size()==1&&t.entries()[0].opacity()>0.99f);
    t.push("Settings applied",2);
    assert(t.entries().size()==1&&t.entries()[0].age==0);
    t.tick(1.9f);
    assert(t.entries()[0].opacity()<1.0f);
    assert(t.entries()[0].slideProgress()>0.99f && "exit must not slide toast backwards");
    t.tick(0.1f);
    assert(t.entries().empty());
    t.push("1");t.push("2");t.push("3");t.push("4");
    assert(t.entries().size()==3&&t.entries().front().message=="2");
    t.tick(3);
    assert(t.entries().empty());
    t.push("short",0.045f);
    t.tick(0.025f);
    assert(t.entries().size()==1 && t.entries()[0].opacity()>0.99f &&
           t.entries()[0].slideProgress()>0.99f && "short toasts need a fully-visible interval");
    t.tick(0.025f);
    assert(t.entries().empty());
    std::cout << "Aurelia toast tests passed\n";
}
