#include <aurelia.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Aurelia;
namespace {
bool close(float a,float b,float eps=0.0005f) {return std::abs(a-b)<eps;}
template<class F> bool fails(F&& f) {try {f();}catch(const std::exception&){return true;}return false;}
float simulate(int frames,float dt) {
    AnimationStore store;
    store.beginFrame(dt);
    assert(close(store.animate<Spring>(WidgetID{42},"hover",0.0f),0));
    float x=0;
    for (int i=0;i<frames;++i) {
        store.beginFrame(dt);
        x=store.animate<Spring>(WidgetID{42},"hover",1.0f);
    }
    return x;
}
}
int main() {
    const float at60=simulate(60,1.0f/60.0f);
    const float at120=simulate(120,1.0f/120.0f);
    assert(close(at60,at120) && "Spring must remain nearly frame-rate-independent");
    assert(at60>0.99f && at60<1.01f);
    for (const SpringConfig config : {SpringConfig{256.0f,32.0f},
                                      SpringConfig{256.0f,70.0f},
                                      SpringConfig{256.0f,8.0f}}) {
        AnimationStore stable;
        stable.beginFrame(1.0f/60);
        (void)stable.animate<Spring>(WidgetID{7},"stability",0.0f,config);
        for (int i=0;i<120;++i) {
            stable.beginFrame(1.0f/120);
            const float value = stable.animate<Spring>(WidgetID{7},"stability",1.0f,config);
            assert(std::isfinite(value) && std::abs(value)<3.0f);
        }
    }
    AnimationStore state;
    assert(fails([&]{(void)state.animate<Spring>(WidgetID{1},"x",1.0f); }));
    state.beginFrame(1.0f/60);
    assert(fails([&]{(void)state.animate<Spring>(WidgetID{},"x",1.0f); }));
    assert(fails([&]{(void)state.animate<Spring>(WidgetID{1},"",1.0f); }));
    assert(fails([&]{(void)state.animate<Spring>(WidgetID{1},"x",1.0f,SpringConfig{-1,20}); }));
    const auto id=WidgetID{1};
    assert(close(state.animate<Spring>(id,"hover",0.0f),0));
    assert(close(state.animate<Spring>(id,"opacity",0.75f),0.75f));
    assert(close(state.animate<Spring>(WidgetID{2},"hover",0.9f),0.9f));
    assert(state.size()==3);
    state.beginFrame(1.0f/60);
    const float hover=state.animate<Spring>(id,"hover",1.0f);
    assert(hover>0 && hover<1);
    assert(close(state.animate<Spring>(id,"hover",1.0f),hover) && "same frame cannot advance twice");
    assert(close(state.animate<Spring>(id,"opacity",0.75f),0.75f));
    const ImVec2 a=state.animate<Spring>(id,"vec",ImVec2{1,2});
    assert(close(a.x,1)&&close(a.y,2));
    state.beginFrame(1.0f/60);
    const ImVec2 b=state.animate<Spring>(id,"vec",ImVec2{2,3});
    assert(b.x>1&&b.x<2&&b.y>2&&b.y<3);
    const ImVec4 rgba=state.animate<Tween>(id,"rgba",ImVec4{1,2,3,4});
    assert(close(rgba.w,4));
    state.beginFrame(0.05f);
    assert(close(state.animate<Tween>(id,"fade",0.0f),0));
    state.beginFrame(0.05f);
    const float partial=state.animate<Tween>(id,"fade",1.0f,TweenConfig{0.2f,Easing::Linear});
    assert(close(partial,0.25f));
    state.beginFrame(0.05f);
    assert(close(state.animate<Tween>(id,"fade",1.0f,TweenConfig{0.2f,Easing::Linear}),0.5f));
    state.beginFrame(0.05f);
    const float restart=state.animate<Tween>(id,"fade",0.0f,TweenConfig{0.2f,Easing::Linear});
    assert(close(restart,0.375f));
    assert(close(ease(Easing::OutCubic,0.0f),0)&&close(ease(Easing::OutCubic,1.0f),1));
    for (int i=0;i<360;++i) state.beginFrame(1.0f/60.0f);
    assert(state.size()==0 && "unused animation states must expire");
    constexpr float maximum = (std::numeric_limits<float>::max)();
    state.beginFrame(0.1f);
    std::string property = "long property whose source storage is temporary";
    (void)state.animate<Tween>(WidgetID{99},property,-maximum);
    property.clear();
    state.beginFrame(0.1f);
    const auto middle = state.animate<Tween>(WidgetID{99},"long property whose source storage is temporary",
        maximum,TweenConfig{0.2f,Easing::Linear});
    assert(middle == 0.0f);
    state.beginFrame(0.1f);
    assert(state.animate<Tween>(WidgetID{99},"long property whose source storage is temporary",
        maximum,TweenConfig{0.2f,Easing::Linear}) == maximum);
    for (int batch=0; batch<12; ++batch) {
        for (int frame=0; frame<360; ++frame) {
            state.beginFrame(1.0f/60);
            if (frame == 0)
                for (unsigned i=1; i<=5000; ++i)
                    (void)state.animate<Spring>(WidgetID{i},"long property for churn",0.0f);
        }
        assert(state.size() == 0);
    }
    std::cout << "Aurelia animation tests passed\n";
}
