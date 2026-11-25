#include <Core/context.hpp>
#include <Render/control_visuals.hpp>
#include <imgui_internal.h>  // Native navigation visibility and unexpanded Selectable rows.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace aurelia {
namespace {
void validateLabel(const char* label) {
    if (!label || !*label) throw std::invalid_argument("Aurelia: control needs a nonempty key");
}
void validateVisual(const ControlAppearance& a, float motion) {
    if (!std::isfinite(motion) || motion < 0.0f || motion > 5.0f ||
        !std::isfinite(a.rounding) || a.rounding < -1.0f || a.rounding > 100.0f)
        throw std::invalid_argument("Aurelia: invalid control animation or rounding");
}
void validateRatio(float ratio) {
    if (!std::isfinite(ratio) || (ratio != -1.0f && (ratio < 0.10f || ratio > 0.90f)))
        throw std::invalid_argument("Aurelia: invalid control label ratio");
}
void validateEditor(float width, int decimals) {
    controls::validateDecimals(decimals);
    if (!std::isfinite(width) || width < 36.0f || width > 320.0f)
        throw std::invalid_argument("Aurelia: numeric editor width must be in [36,320]");
}
Rect inputField(Rect row, float ratio, float scale) {
    Rect field=row;
    field.min.x += row.width()*ratio;
    const float inset = (std::min)(3.0f*scale,row.height()*0.25f);
    field.min.y += inset;
    field.max.y -= inset;
    return field;
}
bool trackPressed(Rect bounds, ImVec2 point, float scale) {
    return aurelia::contains(Rect{{bounds.min.x,bounds.max.y-24*scale},bounds.max},point);
}
float applyStep(float current, float minimum, float maximum, int direction, bool coarse, float configured) {
    const double step=configured > 0 ? configured*(coarse?10.0:1.0) : (double(maximum)-minimum)/(coarse?10.0:100.0);
    return static_cast<float>((std::clamp)(double(current)+direction*step,double(minimum),double(maximum)));
}
ImU32 choose(ImU32 overrideColor, ImU32 themeColor) {
    return overrideColor ? overrideColor : themeColor;
}
void pushInputColors(const Palette& c, const ControlAppearance& a) {
    const ImU32 bg=choose(a.surface,c.button);
    const ImU32 border=choose(a.border,c.border);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImGui::ColorConvertU32ToFloat4(bg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,ImGui::ColorConvertU32ToFloat4(c.buttonHovered));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,ImGui::ColorConvertU32ToFloat4(c.buttonHeld));
    ImGui::PushStyleColor(ImGuiCol_Border,ImGui::ColorConvertU32ToFloat4(border));
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::ColorConvertU32ToFloat4(choose(a.foreground,c.text)));
}
void pushFieldStyle(const Theme& theme, float scale, const ControlAppearance& a,
                    float height, float paddingX) {
    pushInputColors(theme.colors,a);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,detail::controlRounding(theme,a)*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1.0f*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
        {paddingX*scale,(std::max)(0.0f,(height-ImGui::GetFontSize())*0.5f)});
}
void popFieldStyle() { ImGui::PopStyleVar(3); ImGui::PopStyleColor(5); }
} // namespace

// The edit buffer can hold incomplete text without changing the application value.
std::optional<float> AureliaContext::numericEditor(ImGuiID owner, const char* tag,
    Rect field, float current, float minimum, float maximum, int decimals,
    bool disabled, const ControlAppearance& appearance, Response& response) {
    ImGui::PushID(this);
    ImGui::PushID(static_cast<int>(owner));
    const ImGuiID editId=ImGui::GetID(tag);
    ImGui::PopID(); ImGui::PopID();
    auto& edit=numericEdits_[editId];
    if (!edit.wasActive || edit.text.empty()) edit.text=controls::formatNumber(current,decimals);
    edit.lastSeen=numericFrame_;
    std::array<char,80> buffer{};
    std::memcpy(buffer.data(),edit.text.data(),(std::min)(edit.text.size(),buffer.size()-1));
    ImGui::PushID(this);
    ImGui::PushID(static_cast<int>(owner));
    ImGui::SetCursorScreenPos(field.min);
    ImGui::SetNextItemWidth((std::max)(1.0f,field.width()));
    pushFieldStyle(theme_,scale_,appearance,field.height(),6);
    if (disabled) ImGui::BeginDisabled();
    const bool enter=ImGui::InputText(tag,buffer.data(),buffer.size(),ImGuiInputTextFlags_EnterReturnsTrue);
    const bool deactivated=ImGui::IsItemDeactivatedAfterEdit();
    const auto editState = snapshot(owner,field,ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled));
    const bool active=editState.active;
    response.hovered |= editState.hovered;
    response.active |= editState.active;
    response.focused |= editState.focused;
    response.activated |= editState.activated;
    response.deactivated |= editState.deactivated;
    if (disabled) ImGui::EndDisabled();
    popFieldStyle();
    ImGui::PopID(); ImGui::PopID();
    edit.text=buffer.data();
    edit.wasActive=active;
    if (!disabled && (enter || (deactivated && !ImGui::IsKeyPressed(ImGuiKey_Escape)))) {
        auto number=controls::parseNumber(edit.text,minimum,maximum);
        edit.text=controls::formatNumber(number.value_or(current),decimals);
        return number;
    }
    return std::nullopt;
}

Response AureliaContext::textInput(const char* label, std::string* value, TextInputOptions options) {
    requirePanel(); validateLabel(label);
    options.disabled |= effectivelyDisabled();
    validateRatio(options.labelRatio); validateVisual(options.appearance,options.motionSeconds);
    if (!value || options.maxBytes == 0 || options.maxBytes > 65536 || value->size() > options.maxBytes ||
        value->find('\0') != std::string::npos)
        throw std::invalid_argument("Aurelia: invalid text value or capacity");
    const Rect bounds=layout_.allocate(theme_.metrics.controlHeight*scale_);
    const ImGuiID id=claimWidgetId(label);
    prepareItem();
    const float ratio=options.labelRatio<0?theme_.metrics.controlLabelRatio:options.labelRatio;
    const Rect field=inputField(bounds,ratio,scale_);
    auto painter=paintContext();
    std::vector<char> buffer(options.maxBytes+1,'\0');
    std::memcpy(buffer.data(),value->data(),value->size());
    ImGui::PushID(this); ImGui::PushID(label);
    ImGui::SetCursorScreenPos(field.min);
    ImGui::SetNextItemWidth((std::max)(1.0f,field.width()));
    pushFieldStyle(theme_,scale_,options.appearance,field.height(),detail::selectTextInset);
    if (options.disabled) ImGui::BeginDisabled();
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);
    const bool changed=ImGui::InputText("##value",buffer.data(),buffer.size());
    auto response = snapshot(id,bounds);
    const bool active=response.active, hovered=response.hovered;
    response.changed = changed && !options.disabled && *value != buffer.data();
    response.committed = !options.disabled && !escape &&
        (ImGui::IsItemDeactivatedAfterEdit() || (enter && active && response.changed)) &&
        inputDiffersFromOriginal(buffer.data());
    if (options.disabled) ImGui::EndDisabled();
    popFieldStyle(); ImGui::PopID(); ImGui::PopID();
    if (response.changed) value->assign(buffer.data());
    paint(renderers_.controlLabel,painter,{bounds,visibleLabel(label),options.disabled,ratio,options.appearance});
    const float target=!options.disabled && (active||hovered)?1.0f:0.0f;
    const float progress=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{id},"text-focus",target,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    if (progress>0.001f)
        painter.Draw<Shape::Rect | ShapeModifier::Round>(field,
            Stroke{1.2f*scale_,choose(options.appearance.accent,theme_.colors.accent),progress},
            Rounded{(options.appearance.rounding<0?6.0f:options.appearance.rounding)*scale_});
    return response;
}

void AureliaContext::dragCommit(Response& response, bool disabled, float& first, float* second,
                                float startFirst, float startSecond, bool immediate) {
    if (response.activated && response.active && !disabled)
        dragEdit_ = {response.id.value,startFirst,startSecond,false};
    if (dragEdit_.id == response.id.value) {
        dragEdit_.seen = frameSerial_;
        if (disabled) dragEdit_.cancelled = true;
        if (!disabled && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            response.changed |= first != dragEdit_.first || (second && *second != dragEdit_.second);
            first = dragEdit_.first;
            if (second) *second = dragEdit_.second;
            dragEdit_.cancelled = true;
        }
        if (response.deactivated || !response.active) {
            immediate |= !dragEdit_.cancelled && !disabled &&
                (first != dragEdit_.first || (second && *second != dragEdit_.second));
            dragEdit_ = {};
        }
    }
    response.committed = immediate;
}

Response AureliaContext::slider(const char* label, float* value,
                            float minimum, float maximum, SliderOptions options) {
    requirePanel(); validateLabel(label); controls::validateBounds(minimum,maximum);
    if (!std::isfinite(options.step) || options.step < 0) throw std::invalid_argument("Aurelia: invalid slider step");
    options.disabled |= effectivelyDisabled();
    validateVisual(options.appearance,options.motionSeconds);
    validateEditor(options.editorWidth,options.decimals);
    if (!value || !std::isfinite(*value) || *value<minimum || *value>maximum)
        throw std::invalid_argument("Aurelia: invalid slider value");
    const Rect bounds=layout_.allocate(theme_.metrics.sliderHeight*scale_);
    const Rect hit{{bounds.min.x,(std::max)(bounds.min.y,bounds.max.y-24*scale_)},bounds.max};
    const bool editable = options.editable && bounds.width() >= 80*scale_;
    const auto input=registerInput(label,editable?hit:bounds,true,options.disabled,
        imgui_->NavCursorVisible && detail::stockSliderFocus(renderers_));
    const Rect track=detail::sliderTrack(bounds,scale_);
    Rect editor{{bounds.max.x-options.editorWidth*scale_,bounds.min.y+1*scale_},
                {bounds.max.x-2*scale_,bounds.min.y+26*scale_}};
    editor.min.x=(std::max)(editor.min.x,bounds.min.x+40*scale_);
    const float startFirst = *value;
    auto response = input.response;
    response.visible = ImGui::IsRectVisible(bounds.min,bounds.max);
    const auto trackState = response;
    bool changed=false, immediate=false;
    if (!options.disabled) {
        if (track.width() > 0 && !(dragEdit_.id == input.response.id.value && dragEdit_.cancelled) && input.response.active && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            trackPressed(bounds,ImGui::GetIO().MousePos,scale_)) {
            const float next=controls::valueAt(ImGui::GetIO().MousePos.x,track.min.x,track.max.x,minimum,maximum);
            changed=(next!=*value); *value=next;
        }
        if (input.response.focused) {
            const int dir=int(ImGui::IsKeyPressed(ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
            if (dir) { const float next=applyStep(*value,minimum,maximum,dir,ImGui::GetIO().KeyCtrl,options.step);
                immediate = next != *value; changed |= immediate; *value=next; }
        }
    }
    if (editable) {
        if (auto entered=numericEditor(input.response.id.value,"##numeric",editor,*value,minimum,maximum,
                                       options.decimals,options.disabled,options.appearance,response)) {
            immediate |= *entered != *value; changed |= immediate; *value=*entered;
        }
    }
    auto drag = trackState;
    drag.changed = changed;
    dragCommit(drag,options.disabled,*value,nullptr,startFirst,0,immediate);
    response.changed = drag.changed;
    response.committed = drag.committed;
    const float hoverTarget=!options.disabled && input.response.hovered?1.0f:0.0f;
    const float hover=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"slider-hover",hoverTarget,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):hoverTarget;
    const float target=controls::fraction(*value,minimum,maximum);
    const float progress=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"slider-value",target,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    const std::string text=controls::formatNumber(*value,options.decimals);
    auto painter=paintContext();
    paint(renderers_.slider,painter,SliderPaintData{bounds,visibleLabel(label),text,progress,
        input.interaction(),options.disabled,editable,editor,hover,options.appearance});
    return response;
}

Response AureliaContext::rangeSlider(const char* label, float* low, float* high,
                                 float minimum, float maximum, RangeSliderOptions options) {
    requirePanel(); validateLabel(label);
    if (!std::isfinite(options.step) || options.step < 0) throw std::invalid_argument("Aurelia: invalid slider step");
    options.disabled |= effectivelyDisabled();
    validateVisual(options.appearance,options.motionSeconds);
    validateEditor(options.editorWidth,options.decimals);
    if (!low || !high) throw std::invalid_argument("Aurelia: range requires two values");
    controls::validateRange({*low,*high},minimum,maximum);
    const Rect bounds=layout_.allocate(theme_.metrics.rangeHeight*scale_);
    const Rect hit{{bounds.min.x,(std::max)(bounds.min.y,bounds.max.y-24*scale_)},bounds.max};
    const bool editable = options.editable && bounds.width() >= 134*scale_;
    const auto input=registerInput(label,editable?hit:bounds,true,options.disabled,
        imgui_->NavCursorVisible && detail::stockRangeFocus(renderers_));
    const Rect track=detail::sliderTrack(bounds,scale_);
    const float gap=5.0f*scale_;
    const float w=(std::min)(options.editorWidth*scale_,(std::max)(36*scale_,(bounds.width()-55*scale_-gap)*0.5f));
    Rect upper{{bounds.max.x-w,bounds.min.y+1*scale_},
               {bounds.max.x-2*scale_,bounds.min.y+26*scale_}};
    Rect lower{{upper.min.x-w-gap,bounds.min.y+1*scale_},
               {upper.min.x-gap,bounds.min.y+26*scale_}};
    const float startFirst = *low, startSecond = *high;
    auto response = input.response;
    response.visible = ImGui::IsRectVisible(bounds.min,bounds.max);
    const auto trackState = response;
    bool changed=false, immediate=false;
    const ImVec2 mouse=ImGui::GetIO().MousePos;
    if (options.disabled && rangeActiveId_==input.response.id.value) rangeActiveId_=0;
    if (!options.disabled) {
        if (track.width() > 0 && !(dragEdit_.id == input.response.id.value && dragEdit_.cancelled) && input.response.active && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            trackPressed(bounds,mouse,scale_)) {
            rangeActiveId_=input.response.id.value; rangeKeyboardId_=input.response.id.value;
            rangeActiveHandle_=controls::nearestHandle(mouse.x,track.min.x,track.max.x,
                                                       {*low,*high},minimum,maximum);
        }
        if (track.width() > 0 && !(dragEdit_.id == input.response.id.value && dragEdit_.cancelled) && rangeActiveId_==input.response.id.value && input.response.active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const float raw=controls::valueAt(mouse.x,track.min.x,track.max.x,minimum,maximum);
            const auto next=controls::setHandle({*low,*high},rangeActiveHandle_,raw,minimum,maximum);
            changed=next.low!=*low || next.high!=*high; *low=next.low; *high=next.high;
        }
        if (input.response.focused) {
            if (rangeKeyboardId_!=input.response.id.value) { rangeKeyboardId_=input.response.id.value; rangeActiveHandle_=controls::Handle::Low; }
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) rangeActiveHandle_=controls::Handle::Low;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) rangeActiveHandle_=controls::Handle::High;
            const int dir=int(ImGui::IsKeyPressed(ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
            if (dir) {
                const float current=rangeActiveHandle_==controls::Handle::Low?*low:*high;
                const auto next=controls::setHandle({*low,*high},rangeActiveHandle_,
                    applyStep(current,minimum,maximum,dir,ImGui::GetIO().KeyCtrl,options.step),minimum,maximum);
                immediate |= next.low!=*low || next.high!=*high; changed |= immediate;
                *low=next.low; *high=next.high;
            }
        }
    }
    if (editable) {
        if (auto entered=numericEditor(input.response.id.value,"##low",lower,*low,minimum,maximum,
                                       options.decimals,options.disabled,options.appearance,response)) {
            const auto next=controls::setHandle({*low,*high},controls::Handle::Low,*entered,minimum,maximum);
            changed=changed || next.low!=*low; *low=next.low;
        }
        if (auto entered=numericEditor(input.response.id.value,"##high",upper,*high,minimum,maximum,
                                       options.decimals,options.disabled,options.appearance,response)) {
            const auto next=controls::setHandle({*low,*high},controls::Handle::High,*entered,minimum,maximum);
            changed=changed || next.high!=*high; *high=next.high;
        }
    }
    auto drag = trackState;
    drag.changed = changed;
    dragCommit(drag,options.disabled,*low,high,startFirst,startSecond,immediate);
    response.changed = drag.changed;
    response.committed = drag.committed;
    const auto animateProgress=[&](std::string_view prop,float target) {
        return (options.motionSeconds>0 && theme_.motion.enabled)?
            animations_.animate<Tween>(WidgetID{input.response.id.value},prop,target,
                TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    };
    const float lo=animateProgress("range-low",controls::fraction(*low,minimum,maximum));
    const float hi=animateProgress("range-high",controls::fraction(*high,minimum,maximum));
    const float hover=animateProgress("range-hover",!options.disabled&&input.response.hovered?1.0f:0.0f);
    const std::string text=controls::formatNumber(*low,options.decimals)+" - "+controls::formatNumber(*high,options.decimals);
    auto painter=paintContext();
    paint(renderers_.range,painter,RangePaintData{bounds,visibleLabel(label),text,lo,hi,input.interaction(),
        options.disabled,editable,lower,upper,hover,options.appearance});
    return response;
}

Response AureliaContext::enumSelect(const char* label, int* selected,
                                std::span<const char* const> items, EnumSelectOptions options) {
    if (!selected || items.empty() || items.size()>4096 || *selected<0 ||
        static_cast<std::size_t>(*selected)>=items.size())
        throw std::invalid_argument("Aurelia: invalid enum selection");
    return selectIndex(label,*selected,items.data(),items.size(),[](const void* data,std::size_t i) {
        const auto* value = static_cast<const char* const*>(data)[i];
        return value ? std::string_view{value} : std::string_view{};
    },options);
}

Response AureliaContext::selectIndex(const char* label, int& selected, const void* items,
                                     std::size_t count, ChoiceLabel choice, EnumSelectOptions options,
                                     void* destination, ChoiceAssign assign) {
    requirePanel(); validateLabel(label); validateRatio(options.labelRatio);
    validateVisual(options.appearance,options.motionSeconds);
    options.disabled |= effectivelyDisabled() || count == 0;
    if (!std::isfinite(options.maxPopupHeight) || options.maxPopupHeight<40 || options.maxPopupHeight>1200)
        throw std::invalid_argument("Aurelia: invalid popup height");
    for (std::size_t i = 0; i < count; ++i)
        if (choice(items,i).empty()) throw std::invalid_argument("Aurelia: empty choice label");
    const Rect bounds=layout_.allocate(theme_.metrics.controlHeight*scale_);
    const float ratio=options.labelRatio<0?theme_.metrics.controlLabelRatio:options.labelRatio;
    const Rect field=inputField(bounds,ratio,scale_);
    const auto input=registerInput(label,field,true,options.disabled,
        imgui_->NavCursorVisible && detail::stockSelectFocus(renderers_));
    ImGui::PushID(this); ImGui::PushID(label);
    if (input.pressed && !options.disabled) ImGui::OpenPopup("##choices");
    const bool open=ImGui::IsPopupOpen("##choices");
    ImGui::PopID(); ImGui::PopID();
    const float hoverTarget=!options.disabled&&input.response.hovered?1.0f:0.0f;
    const float hover=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"enum-hover",hoverTarget,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):hoverTarget;
    const float opening=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"enum-open",open?1.0f:0.0f,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):open?1.0f:0.0f;
    auto response = input.response;
    response.visible = ImGui::IsRectVisible(bounds.min,bounds.max);
    bool changed=false;
    ImGui::PushID(this); ImGui::PushID(label);
    if (open && (options.disabled || field.width() <= 0)) {
        if (ImGui::BeginPopup("##choices")) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    } else if (open) {
        const auto& c=theme_.colors;
        const float s=scale_;
        const auto role=scopedFont_.value_or(FontRole::Body);
        ImGui::PushFont(fonts_.get(role),theme_.typography.size(role));
        const float fontHeight=ImGui::GetFontSize();
        const float padding=6*s, gap=3*s;
        const float rowHeight=(std::max)(28*s,fontHeight+10*s);
        const auto* viewport=ImGui::GetMainViewport();
        const ImVec2 min=viewport->WorkPos;
        const ImVec2 max{min.x+viewport->WorkSize.x,min.y+viewport->WorkSize.y};
        const float wanted=(std::min)(options.maxPopupHeight*s,
            2*padding+float(count)*rowHeight+float(count-1)*gap);
        const float below=(std::max)(0.0f,max.y-field.max.y-gap);
        const float above=(std::max)(0.0f,field.min.y-min.y-gap);
        const bool placeAbove=below<wanted && above>below;
        const float width=(std::max)(1.0f,(std::min)(field.width(),viewport->WorkSize.x));
        const float height=(std::max)(1.0f,(std::min)(wanted,placeAbove?above:below));
        const float x=(std::clamp)(field.min.x,min.x,(std::max)(min.x,max.x-width));
        const float y=(std::clamp)(placeAbove?field.min.y-gap-height:field.max.y+gap,
                                   min.y,(std::max)(min.y,max.y-height));
        ImGui::SetNextWindowPos({x,y});
        ImGui::SetNextWindowSize({width,height});
        const float rounding=detail::controlRounding(theme_,options.appearance)*s;
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,rounding+2*s);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,theme_.metrics.borderWidth*s);
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding,(std::min)(rounding,5*s));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{padding,padding});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,gap});
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*(std::max)(0.20f,opening));
        ImGui::PushStyleColor(ImGuiCol_PopupBg,ImGui::ColorConvertU32ToFloat4(choose(options.appearance.surface,c.overlay)));
        ImGui::PushStyleColor(ImGuiCol_Border,ImGui::ColorConvertU32ToFloat4(choose(options.appearance.border,c.border)));
        ImGui::PushStyleColor(ImGuiCol_Text,ImGui::ColorConvertU32ToFloat4(choose(options.appearance.foreground,c.text)));
        ImGui::PushStyleColor(ImGuiCol_Header,ImGui::ColorConvertU32ToFloat4(c.selected));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImGui::ColorConvertU32ToFloat4(c.buttonHovered));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,ImGui::ColorConvertU32ToFloat4(c.buttonHeld));
        ImGui::PushStyleColor(ImGuiCol_NavCursor,ImGui::ColorConvertU32ToFloat4(c.focus));
        if (ImGui::BeginPopup("##choices",ImGuiWindowFlags_NoSavedSettings)) {
            for (std::size_t i=0;i<count;++i) {
                ImGui::PushID(static_cast<int>(i));
                const bool active=selected==static_cast<int>(i);
                if (ImGui::Selectable("##choice",active,ImGuiSelectableFlags_NoPadWithHalfSpacing,{0,rowHeight})) {
                    changed=!active; selected=static_cast<int>(i);
                    ImGui::CloseCurrentPopup();
                }
                if (ImGui::IsItemVisible()) {
                    auto* list=ImGui::GetWindowDrawList();
                    const auto lo=ImGui::GetItemRectMin(), hi=ImGui::GetItemRectMax();
                    const float left=lo.x+(detail::selectTextInset+12)*s;
                    if (left < hi.x-5*s) {
                        const auto text=choice(items,i);
                        const ImVec4 clip{left,lo.y,hi.x-5*s,hi.y};
                        list->AddText(ImGui::GetFont(),fontHeight,
                                      {left,detail::centeredTextTop(lo.y,hi.y-lo.y,fontHeight)},
                                      ImGui::GetColorU32(ImGuiCol_Text),text.data(),text.data()+text.size(),0,&clip);
                        if (active) {
                            const float cx=lo.x+10*s, cy=lo.y+(hi.y-lo.y)*0.5f;
                            const ImVec2 mark[]{{cx-3.5f*s,cy},{cx-1*s,cy+2.5f*s},{cx+4.5f*s,cy-3*s}};
                            list->AddPolyline(mark,3,ImGui::GetColorU32(choose(options.appearance.accent,c.accent)),1.5f*s,0);
                        }
                    }
                }
                response.hovered |= ImGui::IsItemHovered();
                response.focused |= ImGui::IsItemFocused();
                if (active) ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(6);
        ImGui::PopFont();
    }
    const bool popupActive = !options.disabled && ImGui::IsPopupOpen("##choices");
    ImGui::PopID(); ImGui::PopID();
    const bool wasActive = activeSelect_ == input.response.id.value;
    response.activated |= popupActive && !wasActive;
    response.deactivated |= !popupActive && wasActive;
    response.active |= popupActive;
    if (popupActive) { activeSelect_ = input.response.id.value; selectFrame_ = frameSerial_; }
    else if (wasActive) activeSelect_ = 0;
    response.changed = response.committed = changed;
    if (changed && assign) assign(destination,items,static_cast<std::size_t>(selected));
    auto painter = paintContext();
    paint(renderers_.enumSelect,painter,EnumPaintData{bounds,field,visibleLabel(label),
        selected < 0 ? std::string_view{"Select..."} : choice(items,static_cast<std::size_t>(selected)),
        open,options.disabled,hover,opening,options.appearance,input.response.focused});
    return response;
}

Response AureliaContext::keybind(const char* label, ImGuiKey* key, KeybindOptions options) {
    requirePanel(); validateLabel(label);
    options.disabled |= effectivelyDisabled(); validateRatio(options.labelRatio);
    validateVisual(options.appearance,options.motionSeconds);
    if (!key || (*key!=ImGuiKey_None && (*key<ImGuiKey_NamedKey_BEGIN || *key>=ImGuiKey_NamedKey_END)))
        throw std::invalid_argument("Aurelia: invalid keyboard binding");
    const Rect bounds=layout_.allocate(theme_.metrics.controlHeight*scale_);
    const auto input=registerInput(label,bounds,true,options.disabled,
        imgui_->NavCursorVisible && detail::stockKeybindFocus(renderers_));
    const bool wasCapturing = capturingKeybind_ == input.response.id.value;
    bool changed=false;
    if (options.disabled && capturingKeybind_==input.response.id.value) capturingKeybind_=0;
    bool started=false;
    if (!options.disabled && input.pressed) {
        if (capturingKeybind_==input.response.id.value) capturingKeybind_=0;
        else { capturingKeybind_=input.response.id.value; started=true; }
    }
    if (capturingKeybind_==input.response.id.value && !options.disabled) {
        keybindSeenThisFrame_=true;
        if (!started) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) capturingKeybind_=0;
            else if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
                changed=*key!=ImGuiKey_None; *key=ImGuiKey_None; capturingKeybind_=0;
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !input.response.hovered)
                capturingKeybind_=0;
            else for (int candidate=ImGuiKey_NamedKey_BEGIN;candidate<ImGuiKey_NamedKey_END;++candidate) {
                auto pressed=static_cast<ImGuiKey>(candidate);
                if (ImGui::IsKeyPressed(pressed,false)) {
                    changed=*key!=pressed; *key=pressed; capturingKeybind_=0; break;
                }
            }
        }
    }
    const bool capturing=capturingKeybind_==input.response.id.value;
    const char* name=capturing?"Press a key...":*key==ImGuiKey_None?"Unbound":ImGui::GetKeyName(*key);
    if (!name || !*name) name="Unknown key";
    const float target=capturing?1.0f:0.0f;
    const float progress=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"keybind-capture",target,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    const float ratio=options.labelRatio<0?theme_.metrics.controlLabelRatio:options.labelRatio;
    const Rect field=inputField(bounds,ratio,scale_);
    auto painter=paintContext();
    paint(renderers_.keybind,painter,KeybindPaintData{bounds,visibleLabel(label),name,capturing,
        input.interaction(),options.disabled,progress,options.appearance,field});
    auto response = input.response;
    response.active = capturing;
    response.activated = capturing && !wasCapturing;
    response.deactivated = !capturing && wasCapturing;
    response.changed = response.committed = changed;
    return response;
}
} // namespace aurelia
