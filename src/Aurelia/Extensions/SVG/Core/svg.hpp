#pragma once
#include <Utils/geometry.hpp>
#include <Aurelia/control_options.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace Aurelia {

class AureliaContext;
class DrawView;

enum class SvgMode : std::uint8_t { Original, Monochrome };
struct SvgLoadOptions { SvgMode mode = SvgMode::Original; };

class SvgHandle {
public:
    [[nodiscard]] explicit operator bool() const noexcept { return id_ != 0 && !owner_.expired(); }

private:
    friend class SvgCache;
    std::weak_ptr<void> owner_;
    std::uint64_t id_ = 0;
};

struct SvgBitmap {
    int width, height, stride;
    std::span<const std::byte> rgba;
};

struct SvgTextureBackend {
    // Keep the host state and callbacks alive through cache teardown. Callbacks must not reenter the cache.
    void* user = nullptr;
    // Consume the borrowed straight RGBA bytes before returning. Return ImTextureID_Invalid on failure.
    ImTextureID (*upload)(void*, SvgBitmap) noexcept = nullptr;
    // Queue retirement here. The host owns the resource until GPU work completes.
    void (*retire)(void*, ImTextureID) noexcept = nullptr;
};

struct SvgCacheLimits {
    std::size_t textures = 256;
    std::size_t textureBytes = 32 * 1024 * 1024;
};

struct SvgCacheStats {
    std::size_t assets = 0, textures = 0, textureBytes = 0;
    std::uint64_t hits = 0, misses = 0, rasterizations = 0, uploads = 0, evictions = 0;
};

struct SvgIconOptions {
    ImVec2 size{20, 20}; // Unscaled Aurelia layout units.
    ImU32 tint = IM_COL32_WHITE;
};

struct SvgButtonOptions {
    ButtonOptions button{};
    float iconSize = 20; // Unscaled Aurelia layout units.
    std::optional<ImU32> tint;
};

// Use on the UI thread that owns the Aurelia context.
class SvgCache {
public:
    ~SvgCache();
    SvgCache(const SvgCache&) = delete;
    SvgCache& operator=(const SvgCache&) = delete;

    // Load trusted SVG only. Handles are tied to this cache and expire on unload or shutdown.
    [[nodiscard]] SvgHandle load(std::string_view source, SvgLoadOptions options = {});
    [[nodiscard]] SvgHandle load(std::span<const std::byte> source, SvgLoadOptions options = {});
    // Keep the handle. Failed replacement preserves the current revision.
    bool replace(const SvgHandle& handle, std::string_view source, SvgLoadOptions options = {});
    bool unload(const SvgHandle& handle);

    // Call outside the ImGui frame, after the host consumes or discards all affected DrawData.
    // A managed build failure drops only that frame's pins. After a submit failure,
    // the host must resolve any retained DrawData before calling this.
    void finishFrame();
    // Finish pending DrawData before rebinding. Rebinding retires textures and keeps parsed assets.
    void setTextureBackend(SvgTextureBackend backend, SvgCacheLimits limits = {});
    [[nodiscard]] SvgCacheStats stats() const noexcept;

private:
    friend class AureliaContext;
    friend class DrawView;
    friend void DrawTo(ImDrawList&, const SvgHandle&, Rect, ImU32);
    explicit SvgCache(const AureliaContext&);
    void draw(ImDrawList&, const SvgHandle&, Rect, ImU32, ImVec2);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The supplied draw list must belong to the current Aurelia frame.
void DrawTo(ImDrawList& list, const SvgHandle& handle, Rect bounds, ImU32 tint = IM_COL32_WHITE);

} // namespace Aurelia

namespace Aurelia::Extensions::SVG {
using ::Aurelia::SvgMode;
using ::Aurelia::SvgLoadOptions;
using ::Aurelia::SvgHandle;
using ::Aurelia::SvgBitmap;
using ::Aurelia::SvgTextureBackend;
using ::Aurelia::SvgCacheLimits;
using ::Aurelia::SvgCacheStats;
using ::Aurelia::SvgIconOptions;
using ::Aurelia::SvgButtonOptions;
using ::Aurelia::SvgCache;
}
