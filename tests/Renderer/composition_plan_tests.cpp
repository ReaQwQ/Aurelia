#include <Aurelia/Renderer/composition_plan.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace aurelia::effects;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
template<class F>void reject(F&&f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Expected rejection");}
}
int main(){
    std::vector<LayerRequest> layers{
        {30,20,{0,0,50,50},BlurRequest{BlurSource::Backdrop,{-20,-20,40,40},2.0f,2}},
        {10,0,{0,0,100,100},std::nullopt}, {20,10,{80,80,40,40},std::nullopt}};
    const auto plan=makeCompositionPlan({100,100},layers);
    check(plan.steps.size()==8,"blur plus preceding layers");
    check(plan.steps[0].layerId==10 && plan.steps[0].action==CompositionAction::DrawLayer,"first draw");
    check(plan.steps[1].layerId==20 && plan.steps[1].area.width==20,"second clipped");
    check(plan.steps[2].layerId==30 && plan.steps[2].action==CompositionAction::Capture,"capture after earlier draws");
    check(plan.steps[3].action==CompositionAction::Downsample &&
          plan.steps[4].action==CompositionAction::HorizontalBlur &&
          plan.steps[5].action==CompositionAction::VerticalBlur &&
          plan.steps[6].action==CompositionAction::Composite &&
          plan.steps[7].action==CompositionAction::DrawLayer,"FX ordering");
    check(plan.steps[6].area.width==20 && plan.steps[6].area.height==20,"FX clipping");
    check(plan.steps[3].sourceSize.width==100 && plan.steps[3].scratchSize.width==50 &&
          plan.steps[3].sigma==2.0f && plan.steps[3].downsample==2,"backend plan dimensions and parameters");
    check(makeCompositionPlan({100,100},std::vector<LayerRequest>{{1,0,{200,0,10,10}}}).steps.empty(),"offscreen");
    check(makeCompositionPlan({100,100},{}).steps.empty(),"empty layers");
    auto tie=makeCompositionPlan({100,100},std::vector<LayerRequest>{{5,0,{0,0,1,1}},{6,0,{0,0,1,1}}});
    check(tie.steps[0].layerId==5 && tie.steps[1].layerId==6,"stable ties");
    reject([&]{(void)makeCompositionPlan({0,1},{});});
    reject([&]{(void)makeCompositionPlan({100,100},std::vector<LayerRequest>{{0,0,{0,0,10,10}}});});
    reject([&]{(void)makeCompositionPlan({100,100},std::vector<LayerRequest>{{1,0,{0,0,10,10}},{1,1,{0,0,10,10}}});});
    reject([&]{(void)makeCompositionPlan({100,100},std::vector<LayerRequest>{{1,0,{0,0,-10,10}}});});
    reject([&]{(void)makeCompositionPlan({100,100},std::vector<LayerRequest>{{1,0,{0,0,10,10},BlurRequest{BlurSource::Texture,{0,0,10,10}}}});});
    reject([&]{(void)makeCompositionPlan({100,100},std::vector<LayerRequest>{{1,0,{0,0,10,10},BlurRequest{BlurSource::Backdrop,{0,0,10,10},64.0f}}});});
    std::cout<<"Layer composition QA passed\n";
}
