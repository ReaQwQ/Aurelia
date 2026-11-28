#pragma once
#include <Aurelia/Extensions/SVG/Core/svg.hpp>
#include <array>

class SvgGallery {
public:
    explicit SvgGallery(aurelia::AureliaContext&);
    void draw(aurelia::AureliaContext&);
    [[nodiscard]] ImVec2 actionCenter() const noexcept { return actionCenter_; }

private:
    std::array<aurelia::SvgHandle, 10> icons_;
    std::array<aurelia::SvgHandle, 4> artwork_;
    ImVec2 actionCenter_{};
    bool alternateTint_ = false;
};
