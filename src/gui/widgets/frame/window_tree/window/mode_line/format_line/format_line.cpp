#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/format_line/format_line.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node FormatLineBar::view(const Ctx&) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const std::string_view s = line.text;
    const auto* styles = faces ? &faces->styles : nullptr;
    const auto rgb = [](std::uint32_t x) {
        return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
    };
    const auto base = active ? face::fg_default : face::fg_dim;
    std::vector<Node> runs;
    const auto plain = [&](std::size_t a, std::size_t b) {
        if (b > a) runs.push_back((text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures |
                                   clip_text | fg(base)).build());
    };
    // clickable parts (a local-map): their own nodes, so the mouse finds them
    struct Piece { std::size_t beg, end; const eemacs::core::FormatLine::Click* click; };
    std::vector<Piece> cuts;
    {
        std::size_t p = 0;
        for (const auto& k : line.clicks) {
            if (k.beg > p) cuts.push_back({p, k.beg, nullptr});
            cuts.push_back({k.beg, std::min<std::size_t>(k.end, s.size()), &k});
            p = std::min<std::size_t>(k.end, s.size());
        }
        if (p < s.size()) cuts.push_back({p, s.size(), nullptr});
    }
    std::vector<Node> pieces;
    const auto emit = [&](std::size_t a, std::size_t b, const eemacs::core::FormatLine::Click* k) {
        if (runs.empty()) return;
        Node row = h_list(std::move(runs)).build();
        runs.clear();
        if (!k) { pieces.push_back(std::move(row)); return; }
        auto part = h(node(std::move(row))) | cursor(mayag::CursorShape::pointer) |
                    on(target::FormatLinePart{window, static_cast<std::uint8_t>(area), static_cast<std::uint16_t>(k->charpos)});
        pieces.push_back(k->help.empty() ? std::move(part).build() : (std::move(part) | tooltip(k->help)).build());
        (void)a; (void)b;
    };
    std::size_t at = 0;
    const auto draw_range = [&](std::size_t lo, std::size_t hi) {
    at = lo;
    for (const auto& r : line.runs) {
        if (r.end <= lo || r.beg >= hi) continue;
        const std::size_t a = std::max<std::size_t>(r.beg, at), b = std::min<std::size_t>({r.end, s.size(), hi});
        if (b <= a) continue;
        plain(at, a);
        auto run = text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures | clip_text;
        if (styles && r.face < styles->size()) {
            const auto& fs = (*styles)[r.face];
            run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(base);
            if (fs.bold) run = std::move(run) | bold;
            if (fs.italic) run = std::move(run) | italic;
            if (fs.underline) run = std::move(run) | underline;
            if (fs.has_bg) runs.push_back((h(node(std::move(run).build())) | bg(rgb(fs.bg))).build());
            else runs.push_back(std::move(run).build());
        } else {
            runs.push_back((std::move(run) | fg(base)).build());
        }
        at = b;
    }
    plain(at, hi);
    };
    for (const auto& c : cuts) {
        draw_range(c.beg, c.end);
        emit(c.beg, c.end, c.click);
    }
    const bool header = area != Area::mode_line;
    const float hgt = area == Area::tab_line ? l.tab_h : header ? l.header_h : l.mode_h;
    return (h(h_list(std::move(pieces)) | align(mayag::Align::center)) | height(hgt) | width(pct(100)) | pad(0, 8) |
            clip | align(mayag::Align::center) |
            bg(area == Area::tab_line ? face::bg_bar : header ? face::bg_window : active ? face::bg_bar_active : face::bg_bar) |
            role(mayag::a11y::Role::group) | label(area == Area::tab_line ? "tab line" : header ? "header line" : "mode line"))
        .build();
}

} // namespace eemacs::gui
