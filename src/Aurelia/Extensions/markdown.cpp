#include <Aurelia/Extensions/markdown.hpp>
#include <Aurelia/context.hpp>
#define md_parse aurelia_md_parse
#include <md4c.h>
#undef md_parse
#include <algorithm>
#include <cfloat>
#include <exception>
#include <limits>
#include <stdexcept>

namespace Aurelia::Extensions::Markdown {
namespace {

struct Parser {
    std::vector<Block> blocks;
    std::exception_ptr failure;
    unsigned quote = 0, listDepth = 0;
    bool startItem = false;
    bool hasBlock = false;
    std::optional<std::size_t> linkStart;
    std::string destination;

    template<class Body> int protect(Body&& body) noexcept {
        try { body(); return 0; }
        catch (...) { failure = std::current_exception(); return 1; }
    }

    void open(BlockKind kind, unsigned level = 0) {
        blocks.push_back({kind,kind == BlockKind::ListItem ? "- " : "",{},level});
        hasBlock = true;
    }
};

int enter(MD_BLOCKTYPE type, void* detail, void* user) {
    auto& p = *static_cast<Parser*>(user);
    return p.protect([&] {
        switch (type) {
        case MD_BLOCK_QUOTE: ++p.quote; break;
        case MD_BLOCK_LI: ++p.listDepth; p.startItem = true; p.hasBlock = false; break;
        case MD_BLOCK_H: p.open(BlockKind::Heading,static_cast<MD_BLOCK_H_DETAIL*>(detail)->level); break;
        case MD_BLOCK_CODE: p.open(BlockKind::Code); break;
        case MD_BLOCK_HR: p.open(BlockKind::Rule); p.hasBlock = false; break;
        case MD_BLOCK_P:
            p.open(p.startItem ? BlockKind::ListItem : p.quote ? BlockKind::Quote : BlockKind::Paragraph,
                   p.startItem ? p.listDepth : p.quote);
            p.startItem = false;
            break;
        default: break;
        }
    });
}

int leave(MD_BLOCKTYPE type, void*, void* user) {
    auto& p = *static_cast<Parser*>(user);
    switch (type) {
    case MD_BLOCK_QUOTE: --p.quote; break;
    case MD_BLOCK_LI: --p.listDepth; p.startItem = false; [[fallthrough]];
    case MD_BLOCK_P: case MD_BLOCK_H: case MD_BLOCK_CODE: p.hasBlock = false; break;
    default: break;
    }
    return 0;
}

int enterSpan(MD_SPANTYPE type, void* detail, void* user) {
    auto& p = *static_cast<Parser*>(user);
    if (type != MD_SPAN_A) return 0;
    return p.protect([&] {
        if (!p.hasBlock) {
            p.open(p.startItem ? BlockKind::ListItem : p.quote ? BlockKind::Quote : BlockKind::Paragraph,
                   p.startItem ? p.listDepth : p.quote);
            p.startItem = false;
        }
        const auto& href = static_cast<MD_SPAN_A_DETAIL*>(detail)->href;
        p.destination.assign(href.text ? href.text : "",href.size);
        p.linkStart = p.blocks.back().text.size();
    });
}

int leaveSpan(MD_SPANTYPE type, void*, void* user) {
    auto& p = *static_cast<Parser*>(user);
    if (type != MD_SPAN_A || !p.linkStart) return 0;
    return p.protect([&] {
        auto& block = p.blocks.back();
        block.links.push_back({block.text.substr(*p.linkStart),std::move(p.destination)});
        p.linkStart.reset();
    });
}

int text(MD_TEXTTYPE type, const MD_CHAR* data, MD_SIZE size, void* user) {
    auto& p = *static_cast<Parser*>(user);
    return p.protect([&] {
        if (!p.hasBlock) {
            p.open(p.startItem ? BlockKind::ListItem : p.quote ? BlockKind::Quote : BlockKind::Paragraph,
                   p.startItem ? p.listDepth : p.quote);
            p.startItem = false;
        }
        auto& result = p.blocks.back().text;
        if (type == MD_TEXT_BR) result += '\n';
        else if (type == MD_TEXT_SOFTBR) result += ' ';
        else if (type == MD_TEXT_NULLCHAR) result += "\xef\xbf\xbd";
        else result.append(data,size);
    });
}

constexpr FontRole roles[] = {FontRole::Body,FontRole::Display,FontRole::Heading,FontRole::Mono};

unsigned role(const Block& block) {
    if (block.kind == BlockKind::Code) return 3;
    if (block.kind == BlockKind::Heading) return block.level == 1 ? 1 : 2;
    return 0;
}

float indent(const Block& block, float width, float fontSize) {
    if (block.kind != BlockKind::ListItem && block.kind != BlockKind::Quote) return 0;
    return (std::min)(width*.35f,float(block.level)*fontSize);
}

}

void Document::setSource(std::string_view markdown) {
    if (markdown.size() > (std::numeric_limits<MD_SIZE>::max)())
        throw std::length_error("Aurelia: Markdown input is too large");
    const MD_PARSER hooks{.abi_version=0,.flags=MD_FLAG_NOHTML,.enter_block=enter,.leave_block=leave,
                          .enter_span=enterSpan,.leave_span=leaveSpan,.text=text};
    Parser parser;
    const int status = aurelia_md_parse(markdown.empty() ? "" : markdown.data(),static_cast<MD_SIZE>(markdown.size()),&hooks,&parser);
    if (parser.failure) std::rethrow_exception(parser.failure);
    if (status || parser.blocks.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
        throw std::invalid_argument("Aurelia: Markdown parse failed");
    rows_.reset();
    blocks_.swap(parser.blocks);
}

Layout::VisibleRange Document::draw(AureliaContext& ui, void (*link)(void*,std::string_view), void* user) {
    (void)ui.frameInfo();
    if (blocks_.empty()) return {};
    const float width = (std::max)(1.0f,ImGui::GetContentRegionAvail().x);
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    const float density = ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain;
    std::array<const ImFont*,4> fonts;
    std::array<float,4> sizes;
    for (unsigned i=0; i<4; ++i) {
        fonts[i] = ui.fonts().get(roles[i]);
        sizes[i] = ui.theme().typography.size(roles[i]);
    }
    if (!rows_ || width != width_ || fonts != fonts_ || sizes != fontSizes_ ||
        density != density_ || spacing != spacing_ || linksEnabled_ != bool(link)) {
        Layout::VirtualRows rows(static_cast<int>(blocks_.size()),1);
        for (int i=0; i<rows.size(); ++i) {
            const auto& block = blocks_[i];
            const auto font = role(block);
            auto fontScope = ui.font(roles[font]);
            const float textWidth = width - indent(block,width,ImGui::GetFontSize());
            const float height = block.kind == BlockKind::Rule ? 2.0f :
                ImGui::CalcTextSize(block.text.data(),block.text.data()+block.text.size(),false,textWidth).y;
            const float links = link ? block.links.size()*ImGui::GetFrameHeightWithSpacing() : 0;
            rows.setExtent(i,(std::max)(1.0f,height+2*spacing+links));
        }
        rows_ = std::move(rows);
        width_=width; fonts_=fonts; fontSizes_=sizes; density_=density; spacing_=spacing; linksEnabled_=bool(link);
    }
    // Defer host callbacks until the draw traversal no longer borrows the document.
    const std::string* activated = nullptr;
    const auto range = Layout::VirtualList(*rows_,{},[&](int i) {
        const auto& block = blocks_[i];
        auto fontScope = ui.font(roles[role(block)]);
        if (block.kind == BlockKind::Rule) {
            ImGui::Separator();
            return;
        }
        const float margin = indent(block,width,ImGui::GetFontSize());
        if (margin > 0) ImGui::Indent(margin);
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(block.text.data(),block.text.data()+block.text.size());
        ImGui::PopTextWrapPos();
        if (link) {
            ImGui::PushID(i);
            int id = 0;
            for (const auto& item : block.links) {
                ImGui::PushID(id++);
                if (ImGui::SmallButton(item.label.empty() ? "Open link" : item.label.c_str()))
                    activated = &item.destination;
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        if (margin > 0) ImGui::Unindent(margin);
    });
    if (activated) {
        // Copy only after all native scopes are closed. A callback may replace
        // the document, so the destination must survive independently.
        const std::string destination(*activated);
        link(user,destination);
    }
    return range;
}

}
