#pragma once
#include <Aurelia/Layout/virtual.hpp>
#include <Aurelia/Style/font.hpp>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace Aurelia {
class AureliaContext;
namespace Extensions::Markdown {

enum class BlockKind { Paragraph, Heading, Code, ListItem, Quote, Rule };
struct Link { std::string label, destination; };
struct Block {
    BlockKind kind = BlockKind::Paragraph;
    std::string text;
    std::vector<Link> links;
    unsigned level = 0;
};

// Owns parsed blocks and its optional measured layout. Submit inside a native
// ImGui scrolling region. The link callback may dispatch a host action.
class Document {
public:
    void setSource(std::string_view markdown);
    [[nodiscard]] const std::vector<Block>& blocks() const noexcept { return blocks_; }
    Layout::VisibleRange draw(AureliaContext&, void (*link)(void*,std::string_view) = nullptr,
                              void* user = nullptr);
private:
    std::vector<Block> blocks_;
    std::optional<Layout::VirtualRows> rows_;
    std::array<const ImFont*,4> fonts_{};
    std::array<float,4> fontSizes_{};
    bool linksEnabled_ = false;
    float width_ = 0, density_ = 0, spacing_ = 0;
};

}
}
