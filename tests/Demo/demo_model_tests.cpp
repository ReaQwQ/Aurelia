#include "../../examples/win32_dx11/demo_model.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <stdexcept>
#include <iostream>
int main() {
    DemoModel d;
    assert(d.category()==2 && d.page()==1);
    assert(d.categories().size()==5 && d.pages().size()==11 && d.settings().size()==13);
    assert(d.pagesForCategory(0).size()==7 && d.pagesForCategory(2).size()==11);
    assert(d.pageOf(2)==1 && d.pageOf(0)==0);
    assert(d.value(4));
    d.value(4) = false;
    assert(!d.value(4) && "A toggle must not reset on the next frame");
    assert(d.selectPage(2));
    assert(d.page()==2 && !d.value(4));
    d.value(4)=true;
    assert(d.selectCategory(0) && d.page()==0 && d.pages().size()==7);
    assert(d.selectPage(5));
    assert(d.selectCategory(2) && d.page()==2 && d.value(4));
    assert(d.selectCategory(0) && d.page()==5);
    assert(!d.selectCategory(0) && !d.selectPage(5));
    bool threw=false;
    try { (void)d.selectPage(100); } catch(const std::out_of_range&) {threw=true;}
    assert(threw);
    threw=false;
    try { (void)d.pagesForCategory(-1); } catch(const std::out_of_range&) { threw=true; }
    assert(threw);
    threw=false;
    try { (void)d.pageOf(5); } catch(const std::out_of_range&) { threw=true; }
    assert(threw);
    std::cout << "Aurelia demo navigation tests passed\n";
}
