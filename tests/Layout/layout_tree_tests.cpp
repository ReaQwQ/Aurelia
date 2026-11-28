#include <Aurelia/Layout/layout_tree.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace Aurelia;
using namespace Aurelia::Layout;
namespace {
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void near(float a,float b,const char* why){check(std::abs(a-b)<0.02f,why);}
template<class F> void reject(F&& f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Expected invalid_argument");}
LayoutNode leaf(std::uint64_t id,float w,float h) {
    LayoutNode n;
    n.id=id; n.intrinsic={w,h}; return n;
}
}
int main() {
    LayoutNode root;
    root.id=1; root.kind=NodeKind::Row; root.gap=10;root.padding={5,5};
    auto a=leaf(2,100,20);a.width.minimum=50;a.shrink=1;
    auto b=leaf(3,100,30);b.width.minimum=60;b.shrink=1;
    root.children={a,b};
    const auto narrow=layoutTree(root,{{10,20},{140,100}});
    check(narrow.nodes.size()==3 && narrow.nodes[0].id==1,"preorder + root");
    check(narrow.find(2) && narrow.find(3) && !narrow.find(900),"stable ID lookup");
    near(narrow.find(2)->measured.x,100,"measured width retained");
    near(narrow.find(2)->rect.width(),50,"first constrained shrink");
    near(narrow.find(3)->rect.width(),60,"second constrained shrink");
    near(narrow.find(2)->rect.min.x,15,"padding");
    near(narrow.find(3)->rect.min.x,75,"gap");
    near(narrow.find(2)->rect.height(),70,"cross stretch");
    check(narrow.find(2)->rect.max.x<=narrow.find(3)->rect.min.x,"no sibling overlap");
    const auto wide=layoutTree(root,{{10,20},{450,100}});
    near(wide.find(2)->rect.width(),100,"auto width doesn't grow");
    near(wide.find(3)->rect.width(),100,"second auto width doesn't grow");
    root.children[0].width.mode=SizeMode::Fill;
    root.children[1].width.mode=SizeMode::Fill;
    const auto filled=layoutTree(root,{{0,0},{310,100}});
    near(filled.find(2)->rect.width(),145,"fill distributes space");
    near(filled.find(3)->rect.width(),145,"fill distributes space equally");

    LayoutNode branch;
    branch.id=40;branch.kind=NodeKind::Row;branch.gap=10;
    LayoutNode chain;
    chain.id=41;chain.kind=NodeKind::Column;chain.padding={5,5};
    LayoutNode inner;
    inner.id=42;inner.kind=NodeKind::Row;inner.padding={3,3};
    inner.children={leaf(43,30,12)};
    chain.children={inner};
    branch.children={chain,leaf(44,20,10)};
    const auto split=layoutTree(branch,{{10,20},{210,120}});
    near(split.find(43)->rect.min.x,18,"chain placement");
    near(split.find(43)->rect.width(),30,"chain intrinsic width");
    near(split.find(44)->rect.min.x,66,"sibling placement survives recursion");
    check(split.find(43)->leaf && !split.find(41)->leaf,"leaf marker survives scratch reuse");

    LayoutNode gridRoot;
    gridRoot.id=10;gridRoot.kind=NodeKind::Grid;gridRoot.minimumColumnWidth=150;
    gridRoot.gap=10;gridRoot.padding={5,5};
    gridRoot.children={leaf(11,40,20),leaf(12,50,30),leaf(13,60,10)};
    const auto desktop=layoutTree(gridRoot,{{0,0},{350,200}});
    near(desktop.find(11)->rect.width(),165,"desktop grid tracks");
    near(desktop.find(12)->rect.min.x,180,"desktop second column");
    near(desktop.find(13)->rect.min.y,45,"desktop second row");
    const auto mobile=layoutTree(gridRoot,{{0,0},{140,200}});
    near(mobile.find(11)->rect.width(),130,"mobile single column");
    near(mobile.find(12)->rect.min.y,35,"mobile second row");
    near(mobile.find(13)->rect.min.y,75,"mobile third row");
    gridRoot.children[0].columnSpan=2;
    const auto mobileSpan=layoutTree(gridRoot,{{0,0},{140,200}});
    near(mobileSpan.find(11)->rect.width(),130,"responsive span collapses");
    const auto desktopSpan=layoutTree(gridRoot,{{0,0},{350,200}});
    near(desktopSpan.find(11)->rect.width(),340,"desktop span preserved");
    gridRoot.children[0].columnSpan=1;

    LayoutNode nested;
    nested.id=20;nested.kind=NodeKind::Column;nested.gap=4;
    nested.children={gridRoot,leaf(21,50,40)};
    const auto nestedResult=layoutTree(nested,{{0,0},{350,180}});
    check(nestedResult.nodes.size()==6,"recursive placement count");
    near(nestedResult.find(10)->rect.min.y,0,"nested grid start");
    check(nestedResult.find(21)->rect.min.y >= nestedResult.find(10)->rect.min.y,"nested order");
    LayoutWorkspace workspace;
    TreeResult reused;
    layoutTree(nested,{{0,0},{350,180}},workspace,reused);
    near(reused.find(11)->rect.width(),nestedResult.find(11)->rect.width(),"reused grid workspace");
    layoutTree(nested,{{0,0},{140,500}},workspace,reused);
    near(reused.find(11)->rect.width(),130,"workspace uses new responsive width");
    reject([&]{layoutTree(nested,{{0,0},{-1,180}},workspace,reused);});
    check(reused.nodes.empty(),"workspace clears partial result");
    layoutTree(branch,{{10,20},{210,120}},workspace,reused);
    near(reused.find(44)->rect.min.x,66,"workspace recovers after error");
    LayoutNode wideTree;
    wideTree.kind=NodeKind::Row;
    wideTree.id=1;
    for (std::uint64_t id=2; id<=129; ++id) wideTree.children.push_back(leaf(id,5,12));
    layoutTree(wideTree,{{0,0},{2000,200}},workspace,reused);
    check(reused.nodes.size()==129,"wide tree grows workspace safely");
    near(reused.find(129)->rect.min.x,635,"wide tree retains order across arena fallback");

    // IDs, invalid geometry, invalid dimension and pathological trees fail fast.
    auto dup=root;dup.children[1].id=2;
    reject([&]{(void)layoutTree(dup,{{0,0},{300,200}});});
    auto zero=root;zero.id=0;
    reject([&]{(void)layoutTree(zero,{{0,0},{300,200}});});
    reject([&]{(void)layoutTree(root,{{0,0},{-1,200}});});
    auto bad=root;bad.width.minimum=100;bad.width.maximum=20;
    reject([&]{(void)layoutTree(bad,{{0,0},{300,200}});});
    bad=root;bad.gap=std::numeric_limits<float>::quiet_NaN();
    reject([&]{(void)layoutTree(bad,{{0,0},{300,200}});});
    bad=root;bad.children[0].width.mode=static_cast<SizeMode>(100);
    reject([&]{(void)layoutTree(bad,{{0,0},{300,200}});});
    bad=root;bad.kind=NodeKind::Leaf;
    reject([&]{(void)layoutTree(bad,{{0,0},{300,200}});});
    std::cout<<"Layout tree measure/arrange QA passed\n";
}
