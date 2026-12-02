#include <eemacs/gui/frame/window_tree/window/mode_line/format_line.hpp>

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
    std::size_t at = 0;
    for (const auto& r : line.runs) {
        const std::size_t a = std::max<std::size_t>(r.beg, at), b = std::min<std::size_t>(r.end, s.size());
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
    plain(at, s.size());
    const float hgt = header ? l.header_h : l.mode_h;
    return (h(h_list(std::move(runs)) | align(mayag::Align::center)) | height(hgt) | width(pct(100)) | pad(0, 8) |
            clip | align(mayag::Align::center) |
            bg(header ? face::bg_window : active ? face::bg_bar_active : face::bg_bar) |
            role(mayag::a11y::Role::group) | label(header ? "header line" : "mode line"))
        .build();
}

} // namespace eemacs::gui
