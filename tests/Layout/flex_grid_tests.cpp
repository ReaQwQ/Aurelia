#include <Aurelia/Layout/flex_grid.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace aurelia;
using namespace aurelia::layout;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void near(float a,float b,const char* m){check(std::abs(a-b)<0.01f,m);}
template<class F> void reject(F&& f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Expected rejection");}
}
int main(){
    Rect bounds{{10,20},{310,140}};
    std::vector<FlexItem> children{{40,1,1,20,60,10},{40,3,1,20,200,30}};
    const auto grown=flex(bounds,children,{Axis::Row,10,{10,10},Align::Center});
    check(grown.size()==2,"flex count");
    near(grown[0].width(),60,"max cap"); near(grown[1].width(),200,"redistribution cap");
    near(grown[0].min.x,20,"padding"); near(grown[0].min.y,75,"center");
    near(grown[1].min.x,90,"gap");
    std::vector<FlexItem> shrink{{100,0,1,40,200,10},{100,0,1,80,200,10}};
    const auto compact=flex({{0,0},{120,50}},shrink);
    near(compact[0].width(),40,"shrink min first"); near(compact[1].width(),80,"shrink min second");
    check(compact[0].max.x<=compact[1].min.x,"no sibling overlap");
    const auto column=flex({{0,0},{100,110}},std::vector<FlexItem>{{30,1,1,0,100,20},{30,1,1,0,100,30}},
                          {Axis::Column,10,{5,5},Align::End});
    near(column[0].height(),45,"column growth");near(column[0].min.x,75,"column align end");
    check(flex(bounds,{}).empty(),"empty flex");
    std::vector<GridItem> cells{{20,1},{30,1},{25,2},{18,1},{40,1}};
    const auto g=grid({{0,0},{450,300}},cells,{0,160,10,5,{5,5}});
    check(g.columns==2 && g.items.size()==5,"responsive columns");
    check(grid({{0,0},{2000,200}},cells).columns==cells.size(),"auto grid has no empty tracks");
    near(g.items[0].width(),215,"track width");near(g.items[2].width(),440,"span width");
    near(g.items[2].min.y,40,"next row offset");near(g.items[3].min.y,70,"third row offset");
    near(g.contentHeight,115,"total scroll height");
    const auto narrow=grid({{0,0},{120,80}},std::vector<GridItem>{{20,1},{30,1}}, {0,160,5,2,{0,0}});
    check(narrow.columns==1,"single column");near(narrow.contentHeight,52,"single scroll height");
    check(grid(bounds,{}).items.empty(),"empty grid");
    const auto tiny=grid({{0,0},{1,1}},std::vector<GridItem>{{5,1}}, {2,100,20,0,{5,0}});
    near(tiny.items[0].width(),0,"no negative tracks");
    reject([&]{(void)flex({{0,0},{-1,10}},children);});
    reject([&]{(void)flex(bounds,std::vector<FlexItem>{{1,-1}});});
    reject([&]{(void)flex(bounds,std::vector<FlexItem>{{1,0,1,10,2}});});
    reject([&]{(void)flex(bounds,children,{Axis::Row,-1});});
    reject([&]{(void)flex(bounds,children,{Axis::Row,0,{},static_cast<Align>(50)});});
    reject([&]{(void)grid(bounds,std::vector<GridItem>{{1,0}});});
    reject([&]{(void)grid(bounds,{}, {5000});});
    reject([&]{(void)grid(bounds,{}, {0,0});});
    reject([&]{(void)grid(bounds,std::vector<GridItem>{{std::numeric_limits<float>::quiet_NaN(),1}});});
    constexpr float maximum = (std::numeric_limits<float>::max)();
    const auto translated = grid({{0,1e20f},{100,1e20f}},std::vector<GridItem>{{13,1},{17,1}},
                                 {1,100,0,3,{0,2}});
    near(translated.contentHeight,37,"intrinsic height is independent of translation");
    reject([&]{(void)grid(bounds,std::vector<GridItem>{{maximum,1},{maximum,1}},{1});});
    reject([&]{(void)flex(bounds,std::vector<FlexItem>{{maximum,0,0},{maximum,0,0}});});
    std::cout<<"Flex/Grid geometry QA passed\n";
}
