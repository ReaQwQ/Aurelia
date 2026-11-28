#include <Aurelia/Style/font.hpp>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace aurelia {
bool FontManager::loadSystemFonts(ImFontAtlas& atlas) {
#ifdef _WIN32
    const char* windir = std::getenv("WINDIR");
    const std::filesystem::path directory =
        std::filesystem::path(windir && *windir ? windir : "C:/Windows") / "Fonts";
    const auto load = [&](const char* file, float size) -> ImFont* {
        const auto path = directory / file;
        if (!std::filesystem::exists(path)) return nullptr;
        return atlas.AddFontFromFileTTF(path.string().c_str(), size);
    };
    ImFont* body = load("segoeui.ttf", 14.0f);
    if (!body) body = load("arial.ttf",14.0f);
    if (!body) {
        ImFont* fallback = atlas.AddFontDefault();
        for (std::size_t i = 0; i < static_cast<std::size_t>(FontRole::Count); ++i)
            registerFont(static_cast<FontRole>(i),fallback);
        return false;
    }
    ImFont* medium = load("seguisb.ttf",14.0f);
    ImFont* heading = load("seguisb.ttf",18.0f);
    ImFont* mono = load("consola.ttf",13.0f);
    registerFont(FontRole::Body,body);
    registerFont(FontRole::BodyMedium, medium ? medium : body);
    registerFont(FontRole::Heading,heading ? heading : body);
    registerFont(FontRole::Mono,mono ? mono : body);
    registerFont(FontRole::Small,body);
    return true;
#else
    ImFont* fallback = atlas.AddFontDefault();
    for (std::size_t i = 0; i < static_cast<std::size_t>(FontRole::Count); ++i)
        registerFont(static_cast<FontRole>(i),fallback);
    return false;
#endif
}
} // namespace aurelia
