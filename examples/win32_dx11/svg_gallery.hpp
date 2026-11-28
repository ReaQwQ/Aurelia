#pragma once
#include <Aurelia/Extensions/SVG/Core/svg.hpp>
#include <array>

class SvgGallery {
public:
    explicit SvgGallery(Aurelia::AureliaContext&);
    bool draw(Aurelia::AureliaContext&);
    [[nodiscard]] ImVec2 actionCenter() const noexcept { return actionCenter_; }

private:
    std::array<Aurelia::SvgHandle, 10> icons_;
    std::array<Aurelia::SvgHandle, 4> artwork_;
    ImVec2 actionCenter_{};
    bool alternateTint_ = false;
};
