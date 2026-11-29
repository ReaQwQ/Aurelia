#include <Aurelia/context.hpp>
#include <lunasvg.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace Aurelia {
namespace {

constexpr std::size_t maxSourceBytes = 1024 * 1024;
constexpr int maxDimension = 2048;
constexpr std::size_t maxPixels = 4u * 1024 * 1024;

std::unique_ptr<lunasvg::Document> parseSvg(std::string_view source, SvgLoadOptions options) {
    if (source.empty() || source.size() > maxSourceBytes ||
        source.find('\0') != std::string_view::npos ||
        (options.mode != SvgMode::Original && options.mode != SvgMode::Monochrome))
        return nullptr;
    auto document = lunasvg::Document::loadFromData(source.data(), source.size());
    if (document) {
        const auto valid = [](float size) { return size >= 0.0001f && size <= 1e7f; };
        const auto box = document->boundingBox();
        if (!valid(document->width()) || !valid(document->height()) ||
            !std::isfinite(box.w) || !std::isfinite(box.h) || box.w <= 0 || box.h <= 0)
            document.reset();
    }
    return document;
}

int rasterDimension(double pixels) {
    const int size = static_cast<int>(std::ceil((std::clamp)(pixels, 1.0, double(maxDimension))));
    constexpr int bucket = 16;
    return size <= 64 ? size : ((size + bucket - 1) / bucket) * bucket;
}

void preparePixels(lunasvg::Bitmap& bitmap, SvgMode mode) {
    if (mode == SvgMode::Original) bitmap.convertToRGBA();
    auto* data = bitmap.data();
    const int width = bitmap.width(), height = bitmap.height(), stride = bitmap.stride();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            auto* pixel = data + y * stride + x * 4;
            if (mode == SvgMode::Monochrome) {
                // LunaSVG stores a native-endian premultiplied ARGB32 word.
                std::uint32_t argb;
                std::memcpy(&argb, pixel, sizeof argb);
                pixel[0] = pixel[1] = pixel[2] = 255;
                pixel[3] = static_cast<unsigned char>(argb >> 24);
            } else if (pixel[3] == 0) {
                // Supply RGB for filtering without altering painted pixels.
                const auto* best = pixel;
                for (int ny = (std::max)(0, y - 1); ny <= (std::min)(height - 1, y + 1); ++ny) {
                    for (int nx = (std::max)(0, x - 1); nx <= (std::min)(width - 1, x + 1); ++nx) {
                        const auto* neighbor = data + ny * stride + nx * 4;
                        if (neighbor[3] > best[3]) best = neighbor;
                    }
                }
                if (best != pixel) std::memcpy(pixel, best, 3);
            }
        }
    }
}

} // namespace

struct SvgCache::Impl {
    struct Key {
        std::uint64_t id, revision;
        int width, height;
        bool operator==(const Key&) const = default;
    };
    struct KeyHash {
        std::size_t operator()(const Key& key) const noexcept {
            return std::hash<std::uint64_t>{}(key.id * 0x9e3779b97f4a7c15ull +
                key.revision * 0xbf58476d1ce4e5b9ull + (key.width << 12) + key.height);
        }
    };
    struct Asset {
        std::unique_ptr<lunasvg::Document> document;
        std::shared_ptr<void> identity;
        SvgMode mode;
        float aspect;
        std::uint64_t revision = 1;
    };
    struct Texture {
        ImTextureID id = ImTextureID_Invalid;
        std::size_t bytes = 0;
        std::uint64_t used = 0, submission = 0;
        int firstPinFrame = -1;
        bool stale = false;
    };
    using Textures = std::unordered_map<Key, Texture, KeyHash>;

    explicit Impl(const AureliaContext& owner) : context(owner) {}
    ~Impl() { clearTextures(); }

    Asset* find(const SvgHandle& handle) {
        const auto it = assets.find(handle.id_);
        if (it == assets.end() || handle.owner_.owner_before(it->second.identity) ||
            it->second.identity.owner_before(handle.owner_)) return nullptr;
        return &it->second;
    }

    Textures::iterator retire(Textures::iterator it) {
        backend.retire(backend.user, it->second.id);
        stats.textureBytes -= it->second.bytes;
        return textures.erase(it);
    }

    void clearTextures() {
        while (!textures.empty()) retire(textures.begin());
        hasStale = false;
    }

    void invalidate(std::uint64_t id) {
        for (auto it = textures.begin(); it != textures.end();) {
            if (it->first.id != id) { ++it; continue; }
            if (it->second.submission != submission) {
                it = retire(it);
            } else {
                it->second.stale = hasStale = true;
                ++it;
            }
        }
    }

    bool canFit(std::size_t bytes) const {
        if (bytes > limits.textureBytes) return false;
        auto count = textures.size();
        auto remaining = stats.textureBytes;
        if (count < limits.textures && remaining <= limits.textureBytes - bytes) return true;
        for (const auto& [key, texture] : textures) {
            if (texture.submission == submission) continue;
            --count;
            remaining -= texture.bytes;
            if (count < limits.textures && remaining <= limits.textureBytes - bytes) return true;
        }
        return false;
    }

    void makeRoom(std::size_t bytes, Textures::iterator incoming) {
        while (textures.size() > limits.textures || stats.textureBytes > limits.textureBytes - bytes) {
            auto oldest = textures.end();
            for (auto it = textures.begin(); it != textures.end(); ++it) {
                if (it == incoming || it->second.submission == submission) continue;
                if (oldest == textures.end() || it->second.used < oldest->second.used) oldest = it;
            }
            IM_ASSERT(oldest != textures.end());
            retire(oldest);
            ++stats.evictions;
        }
    }

    Texture* create(const Key& key, Asset& asset) {
        const auto pixels = std::size_t(key.width) * key.height;
        if (pixels > maxPixels || !canFit(pixels * 4)) return nullptr;
        ++stats.rasterizations;
        auto bitmap = asset.document->renderToBitmap(key.width, key.height);
        if (bitmap.isNull()) return nullptr;
        preparePixels(bitmap, asset.mode);
        const auto bytes = std::size_t(bitmap.stride()) * bitmap.height();
        auto it = textures.try_emplace(key).first;
        ++stats.uploads;
        const auto id = backend.upload(backend.user, {bitmap.width(), bitmap.height(), bitmap.stride(),
            {reinterpret_cast<const std::byte*>(bitmap.data()), bytes}});
        if (id == ImTextureID_Invalid) {
            textures.erase(it);
            return nullptr;
        }
        makeRoom(pixels * 4, it);
        it->second.id = id;
        it->second.bytes = pixels * 4;
        stats.textureBytes += it->second.bytes;
        return &it->second;
    }

    const AureliaContext& context;
    SvgTextureBackend backend{};
    SvgCacheLimits limits{};
    SvgCacheStats stats{};
    std::unordered_map<std::uint64_t, Asset> assets;
    Textures textures;
    std::vector<Key> failedKeys;
    int failureFrame = -1;
    std::uint64_t nextId = 0, submission = 1, lastUse = 0;
    bool hasDraws = false, hasStale = false;
};

SvgCache::SvgCache(const AureliaContext& ui) : impl_(std::make_unique<Impl>(ui)) {}
SvgCache::~SvgCache() = default;

SvgCache& AureliaContext::svg() {
    if (!imgui_) throw std::logic_error("Aurelia: context is not initialized");
    if (!svg_) {
        svg_.reset(new SvgCache(*this));
        discardSvgFrame_ = [](SvgCache& cache, int frame) noexcept {
            auto& state = *cache.impl_;
            state.hasDraws = false;
            for (auto it = state.textures.begin(); it != state.textures.end();) {
                auto& texture = it->second;
                if (texture.submission == state.submission && texture.firstPinFrame == frame) {
                    texture.submission = 0;
                    if (texture.stale) {
                        it = state.retire(it);
                        continue;
                    }
                }
                state.hasDraws |= texture.submission == state.submission;
                ++it;
            }
        };
    }
    return *svg_;
}

SvgHandle SvgCache::load(std::string_view source, SvgLoadOptions options) {
    auto document = parseSvg(source, options);
    if (!document) return {};
    const auto aspect = document->width() / document->height();
    auto identity = std::make_shared<int>(0);
    SvgHandle handle;
    handle.id_ = ++impl_->nextId;
    handle.owner_ = identity;
    impl_->assets.emplace(handle.id_, Impl::Asset{
        std::move(document), std::move(identity), options.mode, aspect});
    return handle;
}

SvgHandle SvgCache::load(std::span<const std::byte> source, SvgLoadOptions options) {
    if (source.empty()) return {};
    return load(std::string_view(reinterpret_cast<const char*>(source.data()), source.size()), options);
}

bool SvgCache::replace(const SvgHandle& handle, std::string_view source, SvgLoadOptions options) {
    auto* asset = impl_->find(handle);
    if (!asset) return false;
    auto document = parseSvg(source, options);
    if (!document) return false;
    asset->aspect = document->width() / document->height();
    asset->document = std::move(document);
    asset->mode = options.mode;
    ++asset->revision;
    impl_->invalidate(handle.id_);
    return true;
}

bool SvgCache::unload(const SvgHandle& handle) {
    if (!impl_->find(handle)) return false;
    impl_->invalidate(handle.id_);
    impl_->assets.erase(handle.id_);
    return true;
}

void SvgCache::finishFrame() {
    if (impl_->context.imguiContext()->WithinFrameScope)
        throw std::logic_error("Aurelia: finish SVG submission after ending the ImGui frame");
    ++impl_->submission;
    impl_->hasDraws = false;
    if (!impl_->hasStale) return;
    for (auto it = impl_->textures.begin(); it != impl_->textures.end();) {
        if (it->second.stale) it = impl_->retire(it);
        else ++it;
    }
    impl_->hasStale = false;
}

void SvgCache::setTextureBackend(SvgTextureBackend backend, SvgCacheLimits limits) {
    if (bool(backend.upload) != bool(backend.retire) || !limits.textures || !limits.textureBytes)
        throw std::invalid_argument("Aurelia: invalid SVG texture backend or limits");
    if (impl_->hasDraws)
        throw std::logic_error("Aurelia: finish SVG submission before rebinding the texture backend");
    impl_->clearTextures();
    impl_->failedKeys.clear();
    ++impl_->submission;
    impl_->backend = backend;
    impl_->limits = limits;
}

SvgCacheStats SvgCache::stats() const noexcept {
    auto stats = impl_->stats;
    stats.assets = impl_->assets.size();
    stats.textures = impl_->textures.size();
    return stats;
}

void SvgCache::draw(ImDrawList& list, const SvgHandle& handle, Rect bounds, ImU32 tint, ImVec2 density) {
    detail::validateRect(bounds);
    const float width = bounds.width(), height = bounds.height();
    if (!impl_->backend.upload || width == 0 || height == 0 || !(tint & IM_COL32_A_MASK)) return;
    const auto clipMin = list.GetClipRectMin(), clipMax = list.GetClipRectMax();
    if (bounds.max.x <= clipMin.x || bounds.max.y <= clipMin.y ||
        bounds.min.x >= clipMax.x || bounds.min.y >= clipMax.y) return;
    auto* asset = impl_->find(handle);
    if (!asset) return;

    const float fittedWidth = static_cast<float>((std::min)(double(width), double(height) * asset->aspect));
    const float fittedHeight = (std::min)(height, fittedWidth / asset->aspect);
    const ImVec2 min{bounds.min.x + (width - fittedWidth) * .5f,
                     bounds.min.y + (height - fittedHeight) * .5f};
    const ImVec2 max{min.x + fittedWidth, min.y + fittedHeight};
    if (min.x >= max.x || min.y >= max.y || max.x <= clipMin.x || max.y <= clipMin.y ||
        min.x >= clipMax.x || min.y >= clipMax.y) return;
    if (!std::isfinite(density.x) || !std::isfinite(density.y) || density.x <= 0 || density.y <= 0)
        throw std::invalid_argument("Aurelia: invalid SVG framebuffer scale");

    const double pixelsX = double(fittedWidth) * density.x, pixelsY = double(fittedHeight) * density.y;
    const double downsample = (std::max)({1.0, pixelsX / maxDimension, pixelsY / maxDimension});
    const Impl::Key key{handle.id_, asset->revision,
        rasterDimension(pixelsX / downsample), rasterDimension(pixelsY / downsample)};
    Impl::Texture* texture;
    if (const auto it = impl_->textures.find(key); it != impl_->textures.end()) {
        ++impl_->stats.hits;
        texture = &it->second;
    } else {
        ++impl_->stats.misses;
        const int frame = ImGui::GetFrameCount();
        if (impl_->failureFrame != frame) {
            impl_->failureFrame = frame;
            impl_->failedKeys.clear();
        }
        constexpr std::size_t maxFailedKeys = 256;
        if (impl_->failedKeys.size() >= maxFailedKeys) return;
        for (const auto& failed : impl_->failedKeys)
            if (failed == key) return;
        texture = impl_->create(key, *asset);
        if (!texture) {
            impl_->failedKeys.push_back(key);
            return;
        }
    }
    texture->used = ++impl_->lastUse;
    if (texture->submission != impl_->submission)
        texture->firstPinFrame = ImGui::GetFrameCount();
    texture->submission = impl_->submission;
    impl_->hasDraws = true;
    list.AddImage(ImTextureRef(texture->id), min, max, {0, 0}, {1, 1}, tint);
}

namespace {
ImVec2 svgDensity(const ImGuiWindow* window) {
#ifdef IMGUI_HAS_VIEWPORT
    if (window && window->Viewport && window->Viewport != ImGui::GetMainViewport())
        return window->Viewport->FramebufferScale;
#else
    (void)window;
#endif
    return ImGui::GetIO().DisplayFramebufferScale;
}
}

void DrawView::svg(const SvgHandle& handle, Rect bounds, ImU32 tint) const {
    auto& list = native();
    if (context_->svg_)
        context_->svg_->draw(list, handle, bounds, tint, svgDensity(window_));
    else
        detail::validateRect(bounds);
}

void DrawTo(ImDrawList& list, const SvgHandle& handle, Rect bounds, ImU32 tint) {
    auto* context = GetContext();
    if (!context) throw std::logic_error("Aurelia: SVG draw needs an active frame");
    context->requireFrame();
    if (!context->imgui_->WithinFrameScope)
        throw std::logic_error("Aurelia: SVG draw needs an active ImGui frame");
    if (context->svg_)
        context->svg_->draw(list, handle, bounds, tint, svgDensity(ImGui::GetCurrentWindowRead()));
    else
        detail::validateRect(bounds);
}

void AureliaContext::icon(const SvgHandle& handle, SvgIconOptions options) {
    const ImVec2 size{options.size.x * scale_, options.size.y * scale_};
    detail::validate(size.x, "Aurelia: invalid SVG icon width", false);
    detail::validate(size.y, "Aurelia: invalid SVG icon height", false);
    draw().svg(handle, iconBounds(size), options.tint);
}

Response AureliaContext::iconButton(const char* label, const SvgHandle& handle, SvgButtonOptions options) {
    const float size = options.iconSize * scale_;
    detail::validate(size, "Aurelia: invalid SVG button icon size", false);
    const bool caption = label && !visibleLabel(label).empty();
    const float leadingWidth = !options.button.loading ? size + (caption ? 18 * scale_ : 0) : 0;
    Rect bounds{};
    auto response = buttonItem(label, options.button, leadingWidth, &bounds);
    if (!response.visible || options.button.loading || !svg_) return response;
    const auto* asset = svg_->impl_->find(handle);
    if (!asset) return response;

    const float inset = caption ? (std::min)(12 * scale_, bounds.width() * .25f) : 0;
    const float side = (std::min)({size, bounds.height(), (std::max)(0.0f, bounds.width() - 2 * inset)});
    const ImVec2 min{bounds.min.x + (caption ? inset : (bounds.width() - side) * .5f),
                     bounds.min.y + (bounds.height() - side) * .5f};
    const bool disabled = effectivelyDisabled() || options.button.disabled;
    const auto& colors = theme_.colors;
    const ImU32 foreground = disabled ? colors.disabled :
        options.button.style == ButtonStyle::Primary ? colors.accentForeground : colors.text;
    const ImU32 tint = options.tint.value_or(asset->mode == SvgMode::Monochrome ? foreground :
        detail::opacity(IM_COL32_WHITE, disabled ? .55f : 1.0f));
    draw().svg(handle, {min, {min.x + side, min.y + side}}, tint);
    return response;
}

} // namespace Aurelia
