#include <Aurelia/Renderer/ImGui/renderer.hpp>
#include <Aurelia/Renderer/ImGui/control_visuals.hpp>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>

namespace Aurelia {
namespace {
float fontSize(const PaintContext& ctx, FontRole role) {
    return ctx.theme.typography.size(role);
}

ImU32 blend(ImU32 a, ImU32 b, float t) {
    t = (std::clamp)(t,0.0f,1.0f);
    if (t == 0.0f || a == b) return a;
    if (t == 1.0f) return b;
    const auto channel = [&](int shift) -> unsigned {
        const float x = float((a>>shift)&0xffu);
        const float y = float((b>>shift)&0xffu);
        return static_cast<unsigned>(x+(y-x)*t+0.5f);
    };
    return IM_COL32(channel(IM_COL32_R_SHIFT),channel(IM_COL32_G_SHIFT),
                    channel(IM_COL32_B_SHIFT),channel(IM_COL32_A_SHIFT));
}

void drawText(PaintContext& ctx, std::string_view value, Rect bounds, ImU32 color,
              FontRole role, float unscaledSize, bool center, bool wrap = false) {
    if (value.empty() || bounds.width() <= 0 || bounds.height() <= 0) return;
    const auto lo = ctx.drawList.GetClipRectMin();
    const auto hi = ctx.drawList.GetClipRectMax();
    const ImVec4 clip{(std::max)(bounds.min.x,lo.x),(std::max)(bounds.min.y,lo.y),
                      (std::min)(bounds.max.x,hi.x),(std::min)(bounds.max.y,hi.y)};
    if (clip.x >= clip.z || clip.y >= clip.w) return;
    const float wrapWidth = wrap ? bounds.width()-2*ctx.scale : 0.0f;
    if (wrap && wrapWidth <= 0) return;
    ImGui::PushFont(ctx.fonts.get(role), unscaledSize);
    const auto* end = value.data()+value.size();
    const ImVec2 measured = ImGui::CalcTextSize(value.data(),end,false,wrapWidth > 0 ? wrapWidth : -1.0f);
    const float x = center ? bounds.min.x + (std::max)(0.0f,(bounds.width() - measured.x) * 0.5f)
                           : bounds.min.x + 2.0f * ctx.scale;
    const float y = detail::centeredTextTop(bounds.min.y,bounds.height(),measured.y);
    // Clip glyphs locally; keep the shared window scissor and batch adjacent items.
    ctx.drawList.AddText(ImGui::GetFont(),ImGui::GetFontSize(),{x,y},color,value.data(),end,wrapWidth,&clip);
    ImGui::PopFont();
}

void focus(PaintContext& ctx, Rect bounds, bool focused, float radius) {
    if (focused && ImGui::GetCurrentContext()->NavCursorVisible && bounds.width() > 0 && bounds.height() > 0)
        ctx.Draw<Shape::Rect | ShapeModifier::Round>(inset(bounds,1.5f*ctx.scale),
            Stroke{1.5f*ctx.scale,ctx.theme.colors.focus},Rounded{radius});
}

void button(PaintContext& ctx, const ButtonPaintData& data) {
    if (data.bounds.width() <= 0) return;
    const auto& c = ctx.theme.colors;
    const auto& m = ctx.theme.metrics;
    // Skip default paint outside the clip, including its AA fringe. Input and motion still run.
    const float margin = m.borderWidth*ctx.scale + 12.0f;
    const Rect painted = expanded(data.bounds,margin);
    if (&ctx.drawList == ImGui::GetWindowDrawList()) {
        const auto lo = ctx.drawList.GetClipRectMin(), hi = ctx.drawList.GetClipRectMax();
        if (painted.max.x < lo.x || painted.max.y < lo.y ||
            painted.min.x > hi.x || painted.min.y > hi.y)
            return;
    }
    const float radius = m.rounding*ctx.scale;
    const bool disabled = data.options.disabled || data.options.loading;
    const bool primary = data.options.style == ButtonStyle::Primary && !disabled;
    const bool quiet = data.options.style == ButtonStyle::Quiet;
    const ImU32 base = primary ? c.accent : c.button;
    ImU32 fill = blend(base,primary ? blend(base,IM_COL32_WHITE,0.10f) : c.buttonHovered,
                       disabled ? 0.0f : data.hoverProgress);
    if (data.interaction.held) {
        const bool lightInk = (c.accentForeground & 0xffu) >= 128u;
        fill = primary ? blend(base,lightInk ? IM_COL32_BLACK : IM_COL32_WHITE,0.18f) : c.buttonHeld;
    }
    if (!quiet || data.interaction.hovered || data.interaction.held)
        ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(data.bounds,
            Fill{fill,disabled ? 0.55f : 1.0f},Rounded{radius});
    if (!quiet && m.borderWidth > 0)
        ctx.Draw<Shape::Rect | ShapeModifier::Round>(data.bounds,
            Stroke{m.borderWidth*ctx.scale,c.border},Rounded{radius});
    focus(ctx,data.bounds,data.interaction.focused,radius);
    const auto color = disabled ? c.disabled : primary ? c.accentForeground : c.text;
    const bool showSpinner = data.options.loading && data.bounds.width() > 26*ctx.scale;
    if (showSpinner) {
        const float s = ctx.scale;
        const ImVec2 center{data.bounds.min.x+14*s,data.bounds.min.y+data.bounds.height()*0.5f};
        const float start = ctx.theme.motion.enabled
            ? static_cast<float>(std::fmod(ImGui::GetTime()*6.0*ctx.theme.motion.speed,6.283185307)) : 0.0f;
        ctx.drawList.PathArcTo(center,5*s,start,start+4.5f,12);
        ctx.drawList.PathStroke(c.mutedText,1.6f*s);
    }
    auto caption = data.bounds;
    if (showSpinner) caption.min.x += 24*ctx.scale;
    caption.min.x = (std::min)(caption.min.x + data.leadingWidth, caption.max.x);
    drawText(ctx,data.label,caption,color,FontRole::Label,fontSize(ctx,FontRole::Label),true);
}

void toggle(PaintContext& ctx, const TogglePaintData& data) {
    const auto& c = ctx.theme.colors;
    const float s = ctx.scale;
    const auto& m = ctx.theme.metrics;
    Rect labelBounds = data.bounds;
    labelBounds.max.x = (std::max)(labelBounds.min.x,data.controlBounds.min.x-6*s);
    if (data.hoverProgress > 0.001f) {
        ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(data.bounds,
            Fill{c.buttonHovered,0.32f*(std::clamp)(data.hoverProgress,0.0f,1.0f)},Rounded{5*s});
    }
    ctx.drawList.AddLine({data.bounds.min.x,data.bounds.max.y+2*s},
                         {data.bounds.max.x,data.bounds.max.y+2*s},c.rowLine);
    drawText(ctx,data.label,labelBounds,data.disabled ? c.disabled : c.text,FontRole::Body,fontSize(ctx,FontRole::Body),false);
    const float trackHeight = (std::min)({m.toggleTrackHeight*s,data.controlBounds.width(),data.controlBounds.height()});
    if (trackHeight <= 0) return;
    if (data.checkbox) {
        const ImVec2 center{data.controlBounds.max.x-trackHeight*0.5f,
                            data.controlBounds.min.y+data.controlBounds.height()*0.5f};
        const ImVec2 lo{center.x-trackHeight*0.5f,center.y-trackHeight*0.5f};
        const ImVec2 hi{center.x+trackHeight*0.5f,center.y+trackHeight*0.5f};
        const float rounding = (std::min)(4*s,trackHeight*0.5f);
        const ImU32 unchecked = data.disabled ? c.button :
            blend(c.button,c.buttonHovered,data.interaction.held ? 1.0f : data.hoverProgress);
        ctx.drawList.AddRectFilled(lo,hi,data.value && !data.disabled ? c.accent : unchecked,rounding);
        if (!data.value && m.borderWidth > 0)
            ctx.drawList.AddRect(lo,hi,c.border,rounding,m.borderWidth*s);
        if (data.value) {
            ctx.drawList.AddLine({center.x-trackHeight*0.24f,center.y},
                                 {center.x-trackHeight*0.07f,center.y+trackHeight*0.19f},data.disabled ? c.disabled : c.accentForeground,1.7f*s);
            ctx.drawList.AddLine({center.x-trackHeight*0.07f,center.y+trackHeight*0.19f},
                                 {center.x+trackHeight*0.27f,center.y-trackHeight*0.21f},data.disabled ? c.disabled : c.accentForeground,1.7f*s);
        }
        focus(ctx,expanded({lo,hi},3*s),data.interaction.focused && !data.disabled,rounding+2*s);
        return;
    }
    const float cy = (data.controlBounds.min.y+data.controlBounds.max.y)*0.5f;
    const Rect track{{data.controlBounds.min.x,cy-trackHeight*0.5f},
                     {data.controlBounds.max.x,cy+trackHeight*0.5f}};
    const float t = (std::clamp)(data.toggleProgress,0.0f,1.0f);
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(track,
        Fill{blend(c.toggleOff,data.disabled ? c.button : c.accent,t)},Rounded{trackHeight*0.5f});
    const float radius = trackHeight*0.5f-3.0f*s;
    const float left = track.min.x+trackHeight*0.5f;
    const float right = track.max.x-trackHeight*0.5f;
    const float x = left+(right-left)*t;
    if (radius > 0)
        ctx.Draw<Shape::FilledCircle>(Circle{{x,cy},radius},Fill{c.toggleKnob});
    focus(ctx,expanded(track,3*s),data.interaction.focused && !data.disabled,trackHeight*0.5f+2*s);
}

void selection(PaintContext& ctx, const SelectionPaintData& data) {
    const auto& c = ctx.theme.colors;
    const float s = ctx.scale;
    const float active = (std::clamp)(data.selectedProgress,0.0f,1.0f);
    const float hover = (std::clamp)(data.hoverProgress,0.0f,1.0f);
    const ImU32 bg = blend(c.button, c.selected, active);
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(data.bounds,
        Fill{blend(bg,c.buttonHovered,hover*0.35f),0.16f+0.84f*(std::max)(active,hover*0.65f)},
        Rounded{8*s});
    if (active > 0.005f)
        ctx.Draw<Shape::Rect | ShapeModifier::Round>(data.bounds,
            Stroke{1.0f,c.accent,active*0.46f},Rounded{8*s});
    focus(ctx,data.bounds,data.interaction.focused,8*s);
    Rect textRect = data.bounds;
    textRect.min.x += 11*s;
    drawText(ctx,data.label,textRect,data.disabled ? c.disabled : blend(c.mutedText,c.text,(std::max)(active,0.55f)),
             active > 0.4f ? FontRole::BodyMedium : FontRole::Body,
             fontSize(ctx,FontRole::Body),false);
}

ImU32 choose(ImU32 overrideColor, ImU32 defaultColor) {
    return overrideColor ? overrideColor : defaultColor;
}
float controlRounding(const PaintContext& ctx, const ControlAppearance& style) {
    return detail::controlRounding(ctx.theme,style) * ctx.scale;
}

void controlLabel(PaintContext& ctx, const ControlLabelPaintData& data) {
    Rect label = data.bounds;
    const float ratio=data.labelRatio<0 ? ctx.theme.metrics.controlLabelRatio : data.labelRatio;
    label.max.x = label.min.x + label.width() * ratio;
    const auto& c=ctx.theme.colors;
    drawText(ctx,data.label,label,data.disabled?c.disabled:choose(data.appearance.foreground,c.text),
             FontRole::Body,fontSize(ctx,FontRole::Body),false);
}

// Clip the value and label to their columns when there is no numeric editor.
float valueColumnStart(const PaintContext& ctx, Rect header) {
    return header.min.x + header.width()*ctx.theme.metrics.controlLabelRatio;
}

void slider(PaintContext& ctx, const SliderPaintData& data) {
    const float s = ctx.scale;
    const auto& c = ctx.theme.colors;
    const auto& a = data.appearance;
    const ImU32 accent=choose(a.accent,c.accent);
    Rect label{data.bounds.min,{data.bounds.max.x,data.bounds.min.y+25.0f*s}};
    Rect valueBounds=label;
    if (data.editable) label.max.x = (std::max)(label.min.x,data.editorBounds.min.x-4*s);
    else {
        valueBounds.min.x=valueColumnStart(ctx,label);
        label.max.x=(std::max)(label.min.x,valueBounds.min.x-4*s);
    }
    drawText(ctx,data.label,label,data.disabled?c.disabled:choose(a.foreground,c.text),
             FontRole::Body,fontSize(ctx,FontRole::Body),false);
    if (!data.editable) {
        drawText(ctx,data.valueText,valueBounds,c.mutedText,FontRole::Mono,
                 fontSize(ctx,FontRole::Mono),true);
    }
    const Rect track = detail::sliderTrack(data.bounds,s);
    if (track.width() <= 0) return;
    focus(ctx,expanded(track,5*s),data.interaction.focused && !data.disabled,7*s);
    const float t=(std::clamp)(data.progress,0.0f,1.0f);
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(track,Fill{choose(a.surface,c.toggleOff)},Rounded{3*s});
    if (t>0.0f) {
        Rect filled=track; filled.max.x=track.min.x+t*track.width();
        ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(filled,
            Fill{accent,data.disabled?0.30f:1.0f},Rounded{3*s});
    }
    const float x=track.min.x+t*track.width();
    const float radius=(std::min)((5.5f+data.hoverProgress)*s,data.bounds.width()*0.25f);
    ctx.Draw<Shape::FilledCircle>(Circle{{x,(track.min.y+track.max.y)*0.5f},radius},
                                 Fill{data.interaction.held?c.text:c.toggleKnob});
}

void range(PaintContext& ctx, const RangePaintData& data) {
    const float s = ctx.scale;
    const auto& c = ctx.theme.colors;
    const auto& a = data.appearance;
    const ImU32 accent=choose(a.accent,c.accent);
    Rect label{data.bounds.min,{data.bounds.max.x,data.bounds.min.y+25*s}};
    Rect valueBounds=label;
    if (data.editable) label.max.x = (std::max)(label.min.x,data.lowEditorBounds.min.x-4*s);
    else {
        valueBounds.min.x=valueColumnStart(ctx,label);
        label.max.x=(std::max)(label.min.x,valueBounds.min.x-4*s);
    }
    drawText(ctx,data.label,label,data.disabled?c.disabled:choose(a.foreground,c.text),
             FontRole::Body,fontSize(ctx,FontRole::Body),false);
    if (!data.editable) {
        drawText(ctx,data.valueText,valueBounds,c.mutedText,FontRole::Mono,fontSize(ctx,FontRole::Mono),true);
    }
    const Rect track = detail::sliderTrack(data.bounds,s);
    if (track.width() <= 0) return;
    focus(ctx,expanded(track,5*s),data.interaction.focused && !data.disabled,7*s);
    const float lo=(std::clamp)(data.lowProgress,0.0f,1.0f);
    const float hi=(std::clamp)(data.highProgress,0.0f,1.0f);
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(track,Fill{choose(a.surface,c.toggleOff)},Rounded{3*s});
    Rect span=track; span.min.x=track.min.x+lo*track.width(); span.max.x=track.min.x+hi*track.width();
    if (span.width()>0.0f) ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(span,
        Fill{accent,data.disabled?0.30f:1.0f},Rounded{3*s});
    const float cy=(track.min.y+track.max.y)*0.5f;
    const float radius=(std::min)((5.5f+data.hoverProgress)*s,data.bounds.width()*0.25f);
    ctx.Draw<Shape::FilledCircle>(Circle{{track.min.x+lo*track.width(),cy},radius},Fill{c.toggleKnob});
    ctx.Draw<Shape::FilledCircle>(Circle{{track.min.x+hi*track.width(),cy},radius},Fill{c.toggleKnob});
}

void enumSelect(PaintContext& ctx, const EnumPaintData& data) {
    const float s=ctx.scale;
    const auto& c=ctx.theme.colors;
    const auto& a=data.appearance;
    Rect label=data.bounds;
    label.max.x=(std::max)(label.min.x,data.field.min.x-4*s);
    drawText(ctx,data.label,label,data.disabled?c.disabled:choose(a.foreground,c.text),
             FontRole::Body,fontSize(ctx,FontRole::Body),false);
    const float glow=(std::clamp)((std::max)(data.hoverProgress,data.openProgress),0.0f,1.0f);
    const ImU32 base=choose(a.surface,c.button);
    const ImU32 fill=blend(base,c.buttonHovered,glow*0.85f);
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(data.field,Fill{fill},Rounded{controlRounding(ctx,a)});
    ctx.Draw<Shape::Rect | ShapeModifier::Round>(data.field,
        Stroke{s,blend(choose(a.border,c.border),choose(a.accent,c.accent),glow*0.65f)},
        Rounded{controlRounding(ctx,a)});
    focus(ctx,data.field,data.focused,controlRounding(ctx,a));
    Rect caption=data.field;
    caption.min.x+=detail::selectTextInset*s; caption.max.x-=24*s;
    drawText(ctx,data.selected,caption,data.disabled?c.disabled:choose(a.foreground,c.text),
             FontRole::Body,fontSize(ctx,FontRole::Body),false);
    if (data.field.width() < 24*s || data.field.height() < 8*s) return;
    const float cx=data.field.max.x-13*s;
    const float cy=(data.field.min.y+data.field.max.y)*0.5f;
    const float progress=(std::clamp)(data.openProgress,0.0f,1.0f);
    const bool turning=progress>0 && progress<1;
    const float angle=IM_PI*progress;
    const float cosine=turning?std::cos(angle):(progress==0?1.0f:-1.0f);
    const float sine=turning?std::sin(angle):0.0f;
    const auto rotate = [&](float x,float y) {
        return ImVec2{cx+(x*cosine-y*sine)*s,cy+(x*sine+y*cosine)*s};
    };
    const ImVec2 arrow[]{rotate(-4,-2),rotate(0,2),rotate(4,-2)};
    ctx.drawList.AddPolyline(arrow,3,data.disabled?c.disabled:choose(a.foreground,c.mutedText),1.25f*s,0);
}

void keybind(PaintContext& ctx, const KeybindPaintData& data) {
    const float s=ctx.scale;
    const auto& c=ctx.theme.colors;
    const auto& a=data.appearance;
    controlLabel(ctx,{data.bounds,data.label,data.disabled,-1,a});
    const Rect field = data.field;
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(field,
        Fill{blend(choose(a.surface,c.button),c.selected,data.captureProgress)},Rounded{controlRounding(ctx,a)});
    ctx.Draw<Shape::Rect | ShapeModifier::Round>(field,
        Stroke{1*s,blend(choose(a.border,c.border),choose(a.accent,c.accent),data.captureProgress)},
        Rounded{controlRounding(ctx,a)});
    focus(ctx,field,data.interaction.focused,controlRounding(ctx,a));
    Rect textBounds=field; textBounds.min.x+=7*s; textBounds.max.x-=4*s;
    drawText(ctx,data.keyName,textBounds,data.capturing?c.text:c.mutedText,
             FontRole::Body,fontSize(ctx,FontRole::Body),true);
}

void panel(PaintContext& ctx, const PanelPaintData& data) {
    const auto& theme = ctx.theme;
    const float rounding = theme.metrics.rounding*ctx.scale;
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(data.bounds,Fill{theme.colors.panel},Rounded{rounding});
    if (theme.metrics.borderWidth > 0)
        ctx.Draw<Shape::Rect | ShapeModifier::Round>(data.bounds,
            Stroke{theme.metrics.borderWidth*ctx.scale,theme.colors.border},Rounded{rounding});
}

void window(PaintContext& ctx, const WindowPaintData& data) {
    const Rect bounds = data.bounds;
    const float radius = data.appearance.rounding;
    const Rect shadow{{bounds.min.x+4.0f,bounds.min.y+7.0f},
                      {bounds.max.x+4.0f,bounds.max.y+7.0f}};
    // Use the background draw list so the window clip leaves the shadow visible.
    DrawTo<Shape::FilledRect | ShapeModifier::Round>(*ImGui::GetBackgroundDrawList(),
        shadow,Fill{IM_COL32(0,0,0,55)},Rounded{radius});
    if (data.appearance.backdropTexture != 0) {
        ctx.drawList.AddImageRounded(data.appearance.backdropTexture,
                                    bounds.min,bounds.max,
                                    data.backdropUV.min,data.backdropUV.max,
                                    IM_COL32_WHITE,radius);
    }
    ctx.Draw<Shape::FilledRect | ShapeModifier::Round>(bounds,
        Fill{data.appearance.tint},Rounded{radius});
    ctx.Draw<Shape::Rect | ShapeModifier::Round>(bounds,
        Stroke{1.0f,data.appearance.border},Rounded{radius});
    if (data.resizable) {
        // ImGui owns grip hit testing. Draw our own affordance above the custom
        // opaque window material so the native grip remains visually discoverable.
        const float s=ctx.scale;
        // At 45 degrees the inside of a rounded corner starts at r - r/sqrt(2).
        const float corner = (std::min)(radius,0.5f*(std::min)(bounds.width(),bounds.height()));
        for (int i=0;i<3;++i) {
            const float inset = corner*0.293f+(3.0f+i*3.0f)*s;
            const float half = (2.0f+i*2.0f)*s;
            ctx.drawList.AddLine({bounds.max.x-inset-half,bounds.max.y-inset+half},
                                 {bounds.max.x-inset+half,bounds.max.y-inset-half},
                                 ctx.theme.colors.mutedText,1.0f*s);
        }
    }
    if (data.draggable || data.closable) {
        const float s = ctx.scale;
        const float dividerY = data.dragHandle.max.y + 5.0f*s;
        ctx.drawList.AddLine({bounds.min.x+14.0f*s,dividerY},
                             {bounds.max.x-14.0f*s,dividerY},ctx.theme.colors.rowLine);
        const float cy = (data.dragHandle.min.y+data.dragHandle.max.y)*0.5f;
        float titleEnd=data.dragHandle.max.x;
        if (data.draggable && data.appearance.showDragGrip) {
            const ImU32 grip = data.dragging ? ctx.theme.colors.accent :
                               data.dragHovered ? ctx.theme.colors.text : ctx.theme.colors.mutedText;
            const float gx=data.dragHandle.max.x-10.0f*s;
            for (int i=0;i<3;++i)
                ctx.drawList.AddCircleFilled({gx+i*4.0f*s,cy},1.1f*s,grip);
            titleEnd=(std::max)(data.dragHandle.min.x,gx-10.0f*s);
        }
        if (!data.title.empty()) {
            Rect caption=data.dragHandle;
            caption.max.x=titleEnd;
            drawText(ctx,data.title,caption,ctx.theme.colors.text,
                     FontRole::BodyMedium,fontSize(ctx,FontRole::Body),false);
        }
        if (data.closable && data.closeBounds.width()>0.0f) {
            const float x=(data.closeBounds.min.x+data.closeBounds.max.x)*0.5f;
            const float y=(data.closeBounds.min.y+data.closeBounds.max.y)*0.5f;
            const float d=4.0f*s;
            const ImU32 color=data.closeHovered?ctx.theme.colors.text:ctx.theme.colors.mutedText;
            ctx.drawList.AddLine({x-d,y-d},{x+d,y+d},color,1.5f*s);
            ctx.drawList.AddLine({x+d,y-d},{x-d,y+d},color,1.5f*s);
        }
    }
}

void colorPicker(PaintContext& ctx, const ColorPickerPaintData& data) {
    auto& draw = ctx.drawList;
    const auto& colors = ctx.theme.colors;
    const auto& field = data.field;
    const Rect label{data.bounds.min,{field.min.x - 4*ctx.scale,data.bounds.max.y}};
    drawText(ctx,data.label,label,data.disabled ? colors.disabled : colors.text,
             FontRole::Label,fontSize(ctx,FontRole::Label),false);
    const float rounding = detail::controlRounding(ctx.theme,data.appearance)*ctx.scale;
    const ImU32 surface = data.appearance.surface ? data.appearance.surface :
                         data.interaction.hovered ? colors.buttonHovered : colors.button;
    draw.AddRectFilled(field.min,field.max,ImGui::GetColorU32(surface),rounding);
    const ImVec2 inset{5*ctx.scale,4*ctx.scale};
    auto color = data.color;
    if (data.disabled) color.w *= 0.45f;
    const Rect swatch{{field.min.x+inset.x,field.min.y+inset.y},
                      {field.max.x-inset.x,field.max.y-inset.y}};
    detail::colorSwatch(draw,swatch,color,ctx.scale,(std::max)(0.0f,rounding-inset.x));
    const ImU32 border = data.interaction.focused || data.open ? colors.focus :
                        data.appearance.border ? data.appearance.border : colors.border;
    draw.AddRect(field.min,field.max,ImGui::GetColorU32(border),rounding);
}

void text(PaintContext& ctx, const TextPaintData& data) {
    const bool important = data.role != FontRole::Small;
    drawText(ctx,data.value,data.bounds,
             important ? ctx.theme.colors.text : ctx.theme.colors.mutedText,
             data.role,data.fontSize,false,data.wrap);
}
} // namespace

RendererRegistry makeDefaultRenderers() {
    return RendererRegistry{button,toggle,panel,text,selection,window,controlLabel,slider,range,keybind,enumSelect,colorPicker};
}

namespace detail {
void colorSwatch(ImDrawList& draw, Rect swatch, ImVec4 color, float scale, float rounding) {
    if (swatch.width() <= 0 || swatch.height() <= 0) return;
    if (color.w >= 1.0f)
        draw.AddRectFilled(swatch.min,swatch.max,ImGui::GetColorU32(color),rounding);
    else
        ImGui::RenderColorRectWithAlphaCheckerboard(&draw,swatch.min,swatch.max,
            ImGui::ColorConvertFloat4ToU32(color),6.0f*scale,{},rounding);
}

template<class Data>
bool isStock(const std::function<void(PaintContext&,const Data&)>& renderer,
             void (*stock)(PaintContext&,const Data&)) {
    const auto* painter = renderer.template target<decltype(stock)>();
    return painter && *painter == stock;
}
bool stockButtonFocus(const RendererRegistry& renderers) {
    return isStock(renderers.button,&button);
}
bool stockToggleFocus(const RendererRegistry& renderers) {
    return isStock(renderers.toggle,&toggle);
}
bool stockSelectFocus(const RendererRegistry& renderers) {
    return isStock(renderers.enumSelect,&enumSelect);
}
bool stockSliderFocus(const RendererRegistry& renderers) {
    return isStock(renderers.slider,&slider);
}
bool stockRangeFocus(const RendererRegistry& renderers) {
    return isStock(renderers.range,&range);
}
bool stockKeybindFocus(const RendererRegistry& renderers) {
    return isStock(renderers.keybind,&keybind);
}
bool stockSelectionFocus(const RendererRegistry& renderers) {
    return isStock(renderers.selection,&selection);
}
}
} // namespace Aurelia
