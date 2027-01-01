#include <eemacs/gui/widgets/controls/prose/prose.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <eemacs/core/markdown.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

float Prose::natural_width(const Ctx& c, const Look& l, std::string_view source, float most) {
    float w = 0;
    bool fenced = false;
    for (std::size_t a = 0; a <= source.size() && w < most;) {
        const std::size_t e = std::min(source.find('\n', a), source.size());
        std::string_view line = source.substr(a, e - a);
        a = e + 1;
        if (line.starts_with("```")) { fenced = !fenced; continue; }
        if (fenced) { w = std::max(w, l.advance(c, line, l.code - 1, true) + 22); continue; }
        while (!line.empty() && (line.front() == '#' || line.front() == ' ' || line.front() == '>')) line.remove_prefix(1);
        // (its marks, ` and *, are counted as letters: a little room to spare)
        w = std::max(w, l.advance(c, line, l.ui + 1, false) * 1.04f);
    }
    return std::min(w, most);
}

Node Prose::view(const Ctx& c) const {
    using namespace mayag::dsl;
    DocPage own;
    if (!page) own = DocPage::of(c, eemacs::core::markdown::parse(source), {.look = look, .column = column, .compact = compact});
    const DocPage& p = page ? *page : own;
    std::vector<Node> out;
    if (p.parts.size() < 2) return (box() | size(p.width, 0)).build();
    // the parts in sight, and what is theirs
    const auto first = static_cast<std::size_t>(std::max(0, p.part_at(top)));
    std::size_t last = first + 1;
    while (last + 1 < p.parts.size() && p.parts[last].top < bottom) ++last;
    const auto& a = p.parts[first];
    const auto& e = p.parts[last];

    for (auto i = a.box; i < e.box; ++i) {
        const auto& b = p.boxes[i];
        auto n = box() | size(b.r.width(), b.r.height()) | bg(b.fill) | radius(b.radius >= 5 ? corner(b.radius) : b.radius) | absolute(b.r.left(), b.r.top());
        out.push_back(b.border > 0 ? (std::move(n) | border(b.border, b.line)).build() : std::move(n).build());
    }
    if (!find.empty()) {
        const auto low = [](unsigned char ch) { return std::tolower(ch); };
        for (std::size_t k = first; k < last; ++k) {
            const auto& part = p.parts[k];
            const auto lo = part.run < p.runs.size() ? p.runs[part.run].at : 0u;
            const auto hi = p.parts[k + 1].run < p.runs.size() ? p.runs[p.parts[k + 1].run].at : static_cast<std::uint32_t>(p.words.size());
            const std::string_view words = std::string_view(p.words).substr(lo, hi - lo);
            const bool here = part.line <= find_line && (find_line < p.parts[k + 1].line || k + 2 == p.parts.size());
            for (auto it = words.begin(); (it = std::search(it, words.end(), find.begin(), find.end(), [&](char x, char y) { return low(static_cast<unsigned char>(x)) == low(static_cast<unsigned char>(y)); })) != words.end(); ++it) {
                const auto at = lo + static_cast<std::uint32_t>(it - words.begin());
                for (const auto& r : p.behind(c, at, at + static_cast<std::uint32_t>(find.size()), part.top - 2, part.bottom + 2))
                    out.push_back((box() | size(r.width(), r.height()) | bg(here ? face::match : face::lazy_highlight) | radius(2) | absolute(r.left(), r.top())).build());
            }
        }
    }
    for (const auto& r : p.behind(c, from, to, top, bottom))
        out.push_back((box() | size(r.width(), r.height()) | bg(face::region) | radius(2) | absolute(r.left(), r.top())).build());
    // a link says where it goes; one of our own ("eemacs:play") only does what its words say
    const auto says = [&](int link) {
        const std::string& to = p.links[static_cast<std::size_t>(link)];
        return to.starts_with("eemacs:") ? std::string() : to;
    };
    for (auto i = a.pic; i < e.pic; ++i) {
        const auto& pic = p.pics[i];
        const std::uint32_t handle = [&] {
            if (!pictures) return 0u;
            const auto it = pictures->find(pic.name);
            return it == pictures->end() ? 0u : it->second.handle;
        }();
        // (its room is kept while it is being read: nothing under it jumps)
        Node n = handle ? (image(handle) | size(pic.r.width(), pic.r.height()) | radius(pic.whole ? 0.0f : corner(5))).build()
                 : pic.whole ? (box() | size(pic.r.width(), pic.r.height())).build()
                             : (box() | size(pic.r.width(), pic.r.height()) | radius(corner(5)) | bg(face::fade(face::fg_default, 0.05f))).build();
        auto at = h(node(std::move(n))) | absolute(pic.r.left(), pic.r.top());
        if (pic.link >= 0 && document)
            out.push_back((std::move(at) | pointer_cursor | when(!says(pic.link).empty(), tooltip(says(pic.link))) |
                           on(Target{target::DocLink{*document, static_cast<std::uint32_t>(pic.link)}})).build());
        else if (!pic.tip.empty()) out.push_back((std::move(at) | tooltip(pic.tip)).build());
        else out.push_back(std::move(at).build());
    }
    for (auto i = a.sign; i < e.sign; ++i) {
        const auto& s = p.signs[i];
        out.push_back((h(node(icon(c, s.icon, s.size, s.ink))) | absolute(s.x, s.y)).build());
    }
    for (auto i = a.run; i < e.run; ++i) {
        const auto& r = p.runs[i];
        if (r.len == 0 || r.y > bottom || r.y + r.h < top) continue;
        auto t = text_owned(p.words.substr(r.at, r.len)) | font(r.px) | line_height(r.h / r.px) | fg(r.ink);
        if (r.mono) t = std::move(t) | monospace | no_ligatures;
        if (r.bold) t = std::move(t) | bold;
        else if (r.semi) t = std::move(t) | semibold;
        if (r.italic) t = std::move(t) | italic;
        if (r.strike) t = std::move(t) | strikethrough;
        if (r.under) t = std::move(t) | underline;
        auto at = h(node(std::move(t).build())) | absolute(r.x, r.y);
        if (r.link >= 0 && document)
            out.push_back((std::move(at) | pointer_cursor | when(!says(r.link).empty(), tooltip(says(r.link))) |
                           on(Target{target::DocLink{*document, static_cast<std::uint32_t>(r.link)}})).build());
        else out.push_back(std::move(at).build());
    }
    for (std::size_t i = first; i < last; ++i) {
        const auto& part = p.parts[i];
        if (part.check.width() > 0) {   // a box to tick: the text's "[ ]" follows
            const float side = part.check.width();
            auto tick = h(node(part.done ? icon(c, Icon::check, side - 4, mayag::Color<mayag::Srgb>(face::bg_window)) : box().build())) | size(side, side) | center |
                        radius(corner(4)) | bg(part.done ? face::fg_accent : face::fade(face::fg_default, 0.04f)) |
                        border(1.5f, part.done ? face::fg_accent : face::fade(face::fg_default, 0.4f)) | absolute(part.check.left(), part.check.top());
            if (document)
                out.push_back((std::move(tick) | pointer_cursor | on(Target{target::DocCheck{*document, static_cast<std::uint32_t>(part.line)}}) |
                               role(mayag::a11y::Role::checkbox) | label("task")).build());
            else out.push_back(std::move(tick).build());
        }
        if (part.fold >= 0 && document)
            out.push_back((box() | size(part.fold_at.width(), part.fold_at.height()) | radius(corner(5)) | absolute(part.fold_at.left(), part.fold_at.top()) |
                           hovered(bg(face::fade(face::fg_default, 0.05f))) | pointer_cursor | on(Target{target::DocFold{*document, static_cast<std::uint32_t>(part.fold)}}) |
                           role(mayag::a11y::Role::button) | label("details")).build());
        if (part.copy.width() > 0 && document) {   // under the pointer
            const float h_ = std::max(part.copy.bottom() + 4, part.bottom) - part.top;
            out.push_back((h(h(node(IconButton{.icon = Icon::copy, .glyph = 13, .box = {part.copy.width(), part.copy.height()},
                                               .target = target::DocCopy{*document, static_cast<std::uint32_t>(i)}, .tip = "Copy"}.view(c))) |
                             radius(corner(6)) | bg(face::bg_popup) | border(1, face::line_border) | absolute(part.copy.left(), part.copy.top() - part.top) |
                             opacity(0.0f) | group_hovered(opacity(1.0f)) | transition()) |
                           size(p.width, h_) | absolute(0, part.top) | group()).build());
        }
    }
    auto whole = h_list(std::move(out)) | size(p.width, p.height);
    if (!document) return std::move(whole).build();
    return (std::move(whole) | on(Target{target::DocBody{*document}}) | role(mayag::a11y::Role::group) | label("document")).build();
}

} // namespace eemacs::gui
