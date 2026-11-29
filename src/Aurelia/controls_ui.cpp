#include <Aurelia/context.hpp>
#include <Aurelia/Renderer/ImGui/control_visuals.hpp>
#include <imgui_internal.h>  // Native navigation visibility and unexpanded Selectable rows.
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace Aurelia {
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
    Controls::validateDecimals(decimals);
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
    return Aurelia::contains(Rect{{bounds.min.x,bounds.max.y-24*scale},bounds.max},point);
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
    auto& edit=editing_.numericEdits[editId];
    if (!edit.wasActive || edit.text.empty()) edit.text=Controls::formatNumber(current,decimals);
    edit.lastSeen=frameSerial_;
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
        auto number=Controls::parseNumber(edit.text,minimum,maximum);
        edit.text=Controls::formatNumber(number.value_or(current),decimals);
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
    const auto capacity = options.maxBytes+1;
    std::array<char,257> local;
    auto* buffer = local.data();
    if (capacity > local.size()) {
        // ImGui owns the active edit state. Only this call uses the transfer buffer.
        if (editing_.textScratch.size() < capacity) editing_.textScratch.resize(capacity);
        buffer = editing_.textScratch.data();
    }
    std::memcpy(buffer,value->c_str(),value->size()+1);
    ImGui::PushID(this); ImGui::PushID(label);
    ImGui::SetCursorScreenPos(field.min);
    ImGui::SetNextItemWidth((std::max)(1.0f,field.width()));
    pushFieldStyle(theme_,scale_,options.appearance,field.height(),detail::selectTextInset);
    if (options.disabled) ImGui::BeginDisabled();
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);
    const bool changed=ImGui::InputText("##value",buffer,capacity);
    auto response = snapshot(id,bounds);
    const bool active=response.active, hovered=response.hovered;
    response.changed = changed && !options.disabled && *value != buffer;
    response.committed = !options.disabled && !escape &&
        (ImGui::IsItemDeactivatedAfterEdit() || (enter && active && response.changed)) &&
        inputDiffersFromOriginal(buffer);
    if (options.disabled) ImGui::EndDisabled();
    popFieldStyle(); ImGui::PopID(); ImGui::PopID();
    if (response.changed) value->assign(buffer);
    paint(renderers_.controlLabel,painter,{bounds,visibleLabel(label),options.disabled,ratio,options.appearance});
    const float target=!options.disabled && (active||hovered)?1.0f:0.0f;
    const float progress=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{id},"text-focus",target,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    if (progress>0.001f)
        painter.Draw<Shape::Rect | ShapeModifier::Round>(field,
            Stroke{1.2f*scale_,choose(options.appearance.accent,theme_.colors.accent),progress},
            Rounded{detail::controlRounding(theme_,options.appearance)*scale_});
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}

void AureliaContext::dragCommit(Response& response, bool disabled, float& first, float* second,
                                float startFirst, float startSecond, bool immediate, bool started) {
    if (started)
        editing_.dragEdit = {response.id.value,startFirst,startSecond,false};
    if (editing_.dragEdit.id == response.id.value) {
        editing_.dragEdit.seen = frameSerial_;
        if (disabled) editing_.dragEdit.cancelled = true;
        if (!disabled && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            response.changed |= first != editing_.dragEdit.first || (second && *second != editing_.dragEdit.second);
            first = editing_.dragEdit.first;
            if (second) *second = editing_.dragEdit.second;
            editing_.dragEdit.cancelled = true;
        }
        if (response.deactivated || !response.active) {
            immediate |= !editing_.dragEdit.cancelled && !disabled &&
                (first != editing_.dragEdit.first || (second && *second != editing_.dragEdit.second));
            editing_.dragEdit = {};
        }
    }
    response.committed = immediate;
}

Response AureliaContext::slider(const char* label, float* value,
                            float minimum, float maximum, SliderOptions options) {
    requirePanel(); validateLabel(label); Controls::validateBounds(minimum,maximum);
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
    const auto mouse = ImGui::GetMousePos();
    const bool validMouse = ImGui::IsMousePosValid(&mouse);
    const bool started = !options.disabled && input.response.active && track.width() > 0 &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && validMouse && trackPressed(bounds,mouse,scale_);
    const bool captured = editing_.dragEdit.id == input.response.id.value;
    if (!options.disabled) {
        if (track.width() > 0 && validMouse && input.response.active && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            (started || (captured && !editing_.dragEdit.cancelled))) {
            const float next = Controls::valueAt(mouse.x,track.min.x,track.max.x,minimum,maximum);
            changed = next != *value;
            *value = next;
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
    dragCommit(drag,options.disabled,*value,nullptr,startFirst,0,immediate,started);
    response.changed = drag.changed;
    response.committed = drag.committed;
    const float hoverTarget=!options.disabled && input.response.hovered?1.0f:0.0f;
    const float hover=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"slider-hover",hoverTarget,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):hoverTarget;
    const float target=Controls::fraction(*value,minimum,maximum);
    const WidgetID id{input.response.id.value};
    const bool animateValue = options.motionSeconds > 0 && theme_.motion.enabled && !captured && !started;
    if (!animateValue) animations_.snapTween(id,"slider-value",target);
    const float progress = animateValue ? animations_.animate<Tween>(id,"slider-value",target,
        TweenConfig{options.motionSeconds,Easing::OutCubic}) : target;
    const std::string text=Controls::formatNumber(*value,options.decimals);
    auto painter=paintContext();
    paint(renderers_.slider,painter,SliderPaintData{bounds,visibleLabel(label),text,progress,
        input.interaction(),options.disabled,editable,editor,hover,options.appearance});
    if (inspector_) inspectItem(label,bounds,response);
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
    Controls::validateRange({*low,*high},minimum,maximum);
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
    if (options.disabled && editing_.rangeActiveId==input.response.id.value) editing_.rangeActiveId=0;
    const bool validMouse = ImGui::IsMousePosValid(&mouse);
    const bool started = !options.disabled && input.response.active && track.width() > 0 &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && validMouse && trackPressed(bounds,mouse,scale_);
    const bool captured = editing_.dragEdit.id == input.response.id.value;
    if (!options.disabled) {
        if (started) {
            editing_.rangeActiveId=input.response.id.value; editing_.rangeKeyboardId=input.response.id.value;
            editing_.rangeActiveHandle=Controls::nearestHandle(mouse.x,track.min.x,track.max.x,
                                                       {*low,*high},minimum,maximum);
        }
        if (track.width() > 0 && validMouse && !(captured && editing_.dragEdit.cancelled) && editing_.rangeActiveId==input.response.id.value && input.response.active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const float raw=Controls::valueAt(mouse.x,track.min.x,track.max.x,minimum,maximum);
            const auto next=Controls::setHandle({*low,*high},editing_.rangeActiveHandle,raw,minimum,maximum);
            changed=next.low!=*low || next.high!=*high; *low=next.low; *high=next.high;
        }
        if (input.response.focused) {
            if (editing_.rangeKeyboardId!=input.response.id.value) { editing_.rangeKeyboardId=input.response.id.value; editing_.rangeActiveHandle=Controls::Handle::Low; }
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) editing_.rangeActiveHandle=Controls::Handle::Low;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) editing_.rangeActiveHandle=Controls::Handle::High;
            const int dir=int(ImGui::IsKeyPressed(ImGuiKey_RightArrow))-int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
            if (dir) {
                const float current=editing_.rangeActiveHandle==Controls::Handle::Low?*low:*high;
                const auto next=Controls::setHandle({*low,*high},editing_.rangeActiveHandle,
                    applyStep(current,minimum,maximum,dir,ImGui::GetIO().KeyCtrl,options.step),minimum,maximum);
                immediate |= next.low!=*low || next.high!=*high; changed |= immediate;
                *low=next.low; *high=next.high;
            }
        }
    }
    if (editable) {
        if (auto entered=numericEditor(input.response.id.value,"##low",lower,*low,minimum,maximum,
                                       options.decimals,options.disabled,options.appearance,response)) {
            const auto next=Controls::setHandle({*low,*high},Controls::Handle::Low,*entered,minimum,maximum);
            changed=changed || next.low!=*low; *low=next.low;
        }
        if (auto entered=numericEditor(input.response.id.value,"##high",upper,*high,minimum,maximum,
                                       options.decimals,options.disabled,options.appearance,response)) {
            const auto next=Controls::setHandle({*low,*high},Controls::Handle::High,*entered,minimum,maximum);
            changed=changed || next.high!=*high; *high=next.high;
        }
    }
    auto drag = trackState;
    drag.changed = changed;
    dragCommit(drag,options.disabled,*low,high,startFirst,startSecond,immediate,started);
    response.changed = drag.changed;
    response.committed = drag.committed;
    const auto animateProgress=[&](std::string_view prop,float target) {
        return (options.motionSeconds>0 && theme_.motion.enabled)?
            animations_.animate<Tween>(WidgetID{input.response.id.value},prop,target,
                TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    };
    const WidgetID id{input.response.id.value};
    float lo = Controls::fraction(*low,minimum,maximum);
    float hi = Controls::fraction(*high,minimum,maximum);
    if (captured || started || !theme_.motion.enabled || options.motionSeconds == 0) {
        animations_.snapTween(id,"range-low",lo);
        animations_.snapTween(id,"range-high",hi);
    } else {
        lo = animateProgress("range-low",lo);
        hi = animateProgress("range-high",hi);
    }
    const float hover=animateProgress("range-hover",!options.disabled&&input.response.hovered?1.0f:0.0f);
    const std::string text=Controls::formatNumber(*low,options.decimals)+" - "+Controls::formatNumber(*high,options.decimals);
    auto painter=paintContext();
    paint(renderers_.range,painter,RangePaintData{bounds,visibleLabel(label),text,lo,hi,input.interaction(),
        options.disabled,editable,lower,upper,hover,options.appearance});
    if (inspector_) inspectItem(label,bounds,response);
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
#ifdef IMGUI_HAS_VIEWPORT
        const auto* viewport = ImGui::GetWindowViewport();
#else
        const auto* viewport = ImGui::GetMainViewport();
#endif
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
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(count),rowHeight+gap);
            if (selected >= 0 && ImGui::IsWindowAppearing()) clipper.IncludeItemByIndex(selected);
            while (clipper.Step()) {
                for (int i=clipper.DisplayStart; i<clipper.DisplayEnd; ++i) {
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
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(6);
        ImGui::PopFont();
    }
    const bool popupActive = !options.disabled && ImGui::IsPopupOpen("##choices");
    ImGui::PopID(); ImGui::PopID();
    const bool wasActive = editing_.activeSelect == input.response.id.value;
    response.activated |= popupActive && !wasActive;
    response.deactivated |= !popupActive && wasActive;
    response.active |= popupActive;
    if (popupActive) { editing_.activeSelect = input.response.id.value; editing_.selectFrame = frameSerial_; }
    else if (wasActive) editing_.activeSelect = 0;
    response.changed = response.committed = changed;
    if (changed && assign) assign(destination,items,static_cast<std::size_t>(selected));
    auto painter = paintContext();
    paint(renderers_.enumSelect,painter,EnumPaintData{bounds,field,visibleLabel(label),
        selected < 0 ? std::string_view{"Select..."} : choice(items,static_cast<std::size_t>(selected)),
        open,options.disabled,hover,opening,options.appearance,input.response.focused});
    if (inspector_) inspectItem(label,bounds,response);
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
    const bool wasCapturing = editing_.capturingKeybind == input.response.id.value;
    bool changed=false;
    if (options.disabled && editing_.capturingKeybind==input.response.id.value) editing_.capturingKeybind=0;
    bool accepted=false;
    bool started=false;
    if (!options.disabled && input.pressed) {
        if (editing_.capturingKeybind==input.response.id.value) editing_.capturingKeybind=0;
        else { editing_.capturingKeybind=input.response.id.value; started=true; }
    }
    if (editing_.capturingKeybind==input.response.id.value && !options.disabled) {
        editing_.keybindSeenThisFrame=true;
        if (!started) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) editing_.capturingKeybind=0;
            else if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
                changed=*key!=ImGuiKey_None; *key=ImGuiKey_None; editing_.capturingKeybind=0;
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !input.response.hovered)
                editing_.capturingKeybind=0;
            else for (int candidate=ImGuiKey_NamedKey_BEGIN;candidate<ImGuiKey_NamedKey_END;++candidate) {
                auto pressed=static_cast<ImGuiKey>(candidate);
                if (ImGui::IsKeyPressed(pressed,false) && (!options.acceptKey || options.acceptKey(pressed))) {
                    accepted=true; changed=*key!=pressed; *key=pressed; editing_.capturingKeybind=0; break;
                }
            }
        }
    }
    const bool capturing=editing_.capturingKeybind==input.response.id.value;
    const char* name=capturing?"Press a key...":*key==ImGuiKey_None?"Unbound":ImGui::GetKeyName(*key);
    if (!name || !*name) name="Unknown key";
    const std::string_view display = !capturing && !options.displayName.empty() ?
                                    options.displayName : std::string_view(name);
    const float target=capturing?1.0f:0.0f;
    const float progress=(options.motionSeconds>0 && theme_.motion.enabled)?
        animations_.animate<Tween>(WidgetID{input.response.id.value},"keybind-capture",target,
            TweenConfig{options.motionSeconds,Easing::OutCubic}):target;
    const float ratio=options.labelRatio<0?theme_.metrics.controlLabelRatio:options.labelRatio;
    const Rect field=inputField(bounds,ratio,scale_);
    auto painter=paintContext();
    paint(renderers_.keybind,painter,KeybindPaintData{bounds,visibleLabel(label),display,capturing,
        input.interaction(),options.disabled,progress,options.appearance,field});
    auto response = input.response;
    response.active = capturing;
    response.activated = capturing && !wasCapturing;
    response.deactivated = !capturing && wasCapturing;
    response.changed = changed;
    response.committed = changed || accepted;
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}

bool AureliaContext::popup(WidgetID trigger, bool open, const std::function<void()>& body,
                           ImVec2 size, float motionSeconds) {
    requirePanel();
    if (!trigger || !body || !std::isfinite(size.x) || !std::isfinite(size.y) ||
        size.x <= 0 || size.y <= 0 || !std::isfinite(motionSeconds) || motionSeconds < 0)
        throw std::invalid_argument("Aurelia: invalid popup");
    ImGui::PushID(static_cast<int>(trigger.value));
    if (open) ImGui::OpenPopup("##popup");
    const bool active = ImGui::IsPopupOpen("##popup");
    const auto motion = popupMotion(trigger,active,motionSeconds);
    if (!active) {
        ImGui::PopID();
        return false;
    }

    const auto& colors = theme_.colors;
    const auto work = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize({(std::min)(size.x*scale_,work.x),(std::min)(size.y*scale_,work.y)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{theme_.metrics.paddingX*scale_,theme_.metrics.paddingY*scale_});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,theme_.metrics.rounding*scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,theme_.metrics.borderWidth*scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*(std::max)(0.2f,motion.progress));
    ImGui::PushStyleColor(ImGuiCol_PopupBg,colors.overlay);
    ImGui::PushStyleColor(ImGuiCol_Border,colors.border);
    const bool visible = ImGui::BeginPopup("##popup",ImGuiWindowFlags_NoSavedSettings);
    const auto clear = [&] {
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(4);
        ImGui::PopID();
    };
    if (visible) {
        const auto area = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
        bool layoutPushed = false;
        try {
            layout_.push({area,{area.x+(std::max)(0.0f,available.x),area.y+(std::max)(0.0f,available.y)}},
                         {},theme_.metrics.itemSpacing*scale_);
            layoutPushed = true;
            const bool closeOnEscape = !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape,false);
            body();
            if (closeOnEscape) ImGui::CloseCurrentPopup();
        } catch (...) {
            if (layoutPushed) layout_.pop();
            ImGui::EndPopup();
            clear();
            throw;
        }
        layout_.pop();
        ImGui::EndPopup();
    }
    clear();
    return visible;
}

namespace {
std::string hexColor(ImVec4 rgba) {
    const auto byte = [](float value) { return static_cast<unsigned>(std::round(value*255)); };
    char text[10];
    std::snprintf(text,sizeof(text),"#%02X%02X%02X%02X",byte(rgba.x),byte(rgba.y),byte(rgba.z),byte(rgba.w));
    return text;
}

bool readHex(std::string_view text, ImVec4& rgba) {
    if (text.starts_with('#')) text.remove_prefix(1);
    if (text.size() != 6 && text.size() != 8) return false;
    std::uint32_t bits{};
    const auto end = text.data()+text.size();
    const auto [last,error] = std::from_chars(text.data(),end,bits,16);
    if (error != std::errc{} || last != end) return false;
    const auto alpha = text.size() == 8 ? float(bits&255)/255 : rgba.w;
    if (text.size() == 6) bits <<= 8;
    rgba = {float((bits>>24)&255)/255,float((bits>>16)&255)/255,float((bits>>8)&255)/255,alpha};
    return true;
}
}

Response AureliaContext::colorPicker(const char* label, ImVec4& rgba, ColorPickerOptions options) {
    requirePanel(); validateLabel(label);
    options.disabled |= effectivelyDisabled();
    validateRatio(options.labelRatio); validateVisual(options.appearance,options.motionSeconds);
    for (const auto channel : {rgba.x,rgba.y,rgba.z,rgba.w}) {
        if (!(channel >= 0 && channel <= 1)) throw std::invalid_argument("Aurelia: invalid RGBA channel");
    }
    const Rect bounds = layout_.allocate(theme_.metrics.controlHeight*scale_);
    const Rect field = inputField(bounds,options.labelRatio < 0 ? theme_.metrics.controlLabelRatio : options.labelRatio,scale_);
    const auto input = registerInput(label,field,true,options.disabled,false);
    auto response = input.response;
    response.clicked = input.pressed;
    const auto original = rgba;
    response.active = popup(response.id,input.pressed && !options.disabled,[&] {
        if (options.disabled) { ImGui::CloseCurrentPopup(); return; }
        float hue, saturation, value;
        ImGui::ColorConvertRGBtoHSV(rgba.x,rgba.y,rgba.z,hue,saturation,value);
        if (editing_.colorHueOwner != response.id.value || ImGui::IsWindowAppearing()) {
            editing_.colorHueOwner = response.id.value;
            editing_.colorHue = hue;
            editing_.colorHexActive = false;
        }
        if (saturation > 0 && value > 0) editing_.colorHue = hue;
        hue = editing_.colorHue;

        const Rect rect = layout_.allocate(116*scale_);
        const auto sv = registerInput("##sv",rect,true,false,true);
        bool hsvChanged = false;
        if (rect.width() > 0 && rect.height() > 0 && (sv.pressed || sv.response.active) &&
            ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const auto point = ImGui::GetMousePos();
            saturation = (std::clamp)((point.x-rect.min.x)/rect.width(),0.0f,1.0f);
            value = 1.0f-(std::clamp)((point.y-rect.min.y)/rect.height(),0.0f,1.0f);
            hsvChanged = true;
        }
        if (sv.response.focused) {
            const int x = ImGui::IsKeyPressed(ImGuiKey_RightArrow) - ImGui::IsKeyPressed(ImGuiKey_LeftArrow);
            const int y = ImGui::IsKeyPressed(ImGuiKey_UpArrow) - ImGui::IsKeyPressed(ImGuiKey_DownArrow);
            if (x || y) {
                saturation = (std::clamp)(saturation+x*0.02f,0.0f,1.0f);
                value = (std::clamp)(value+y*0.02f,0.0f,1.0f);
                hsvChanged = true;
            }
        }
        ImVec4 tint{0,0,0,1};
        ImGui::ColorConvertHSVtoRGB(hue,1,1,tint.x,tint.y,tint.z);
        auto& list = *ImGui::GetWindowDrawList();
        const auto bright = ImGui::GetColorU32(tint);
        const auto white = ImGui::GetColorU32(IM_COL32_WHITE);
        const auto black = ImGui::GetColorU32(IM_COL32_BLACK);
        const auto transparent = ImGui::GetColorU32(IM_COL32(0,0,0,0));
        list.AddRectFilledMultiColor(rect.min,rect.max,white,bright,bright,white);
        list.AddRectFilledMultiColor(rect.min,rect.max,transparent,transparent,black,black);
        const ImVec2 marker{rect.min.x+saturation*rect.width(),rect.min.y+(1-value)*rect.height()};
        list.AddCircle(marker,5*scale_,black,0,3*scale_);
        list.AddCircle(marker,5*scale_,white,0,1.5f*scale_);
        if (sv.response.focused) list.AddRect(rect.min,rect.max,ImGui::GetColorU32(theme_.colors.focus));

        hsvChanged |= slider("Hue",hue,{.min=0,.max=1,.step=0.002f}).changed;
        if (hsvChanged) {
            editing_.colorHue = hue;
            ImGui::ColorConvertHSVtoRGB(hue == 1 ? 0 : hue,saturation,value,rgba.x,rgba.y,rgba.z);
        }
        slider("Alpha",rgba.w,{.min=0,.max=1,.step=0.005f});
        const auto rgbaChannel = [&](const char* name, float& channel) {
            float byte = std::round(channel*255);
            if (slider(name,byte,{.min=0,.max=255,.step=1,.decimals=0}).changed) channel = byte/255;
        };
        row({}, {Size::fill(),Size::fill()},[&] {
            cell(0,[&] { rgbaChannel("R",rgba.x); });
            cell(1,[&] { rgbaChannel("G",rgba.y); });
        });
        row({}, {Size::fill(),Size::fill()},[&] {
            cell(0,[&] { rgbaChannel("B",rgba.z); });
            cell(1,[&] { rgbaChannel("A",rgba.w); });
        });
        if (!editing_.colorHexActive) editing_.colorHex = hexColor(rgba);
        const auto hex = textInput("HEX",editing_.colorHex,{.maxBytes=9});
        if (hex.changed || hex.committed) readHex(editing_.colorHex,rgba);
        editing_.colorHexActive = hex.active;
        row({}, {Size::fill(),Size::fill()},[&] {
            cell(0,[&] { if (button("Copy HEX")) ImGui::SetClipboardText(hexColor(rgba).c_str()); });
            cell(1,[&] { if (button("Paste HEX")) {
                if (const char* clipboard = ImGui::GetClipboardText()) readHex(clipboard,rgba);
            } });
        });
        const Rect preview = layout_.allocate(24*scale_);
        ImGui::SetCursorScreenPos(preview.min);
        ImGui::Dummy(preview.size());
        detail::colorSwatch(list,preview,rgba,scale_,detail::controlRounding(theme_,options.appearance)*scale_);
    },{370,440},options.motionSeconds);
    auto painter = paintContext();
    paint(renderers_.colorPicker,painter,ColorPickerPaintData{bounds,field,visibleLabel(label),rgba,input.interaction(),
                                                            response.active,options.disabled,options.appearance});
    response.changed = response.committed = original.x != rgba.x || original.y != rgba.y ||
                           original.z != rgba.z || original.w != rgba.w;
    if (inspector_) inspectItem(label,bounds,response);
    return response;
}
} // namespace Aurelia
