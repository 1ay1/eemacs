#include <eemacs/gui/widgets/frame/echo_area/lisp_lines/lisp_lines.hpp>

#include <algorithm>
#include <string>
#include <string_view>

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/input_caret/input_caret.hpp>

namespace eemacs::gui {

Node LispLinesView::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    if (!lines) return (box() | size(0, 0)).build();
    const Look& l = look;
    const auto& lines_ = *lines;
    const auto* styles = faces ? &faces->styles : nullptr;
    const auto rgb = [](std::uint32_t x) {
        return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
    };
    std::vector<Node> rows;
    for (std::size_t li = 0; li < lines_.size(); ++li) {
        const auto& ln = lines_[li];
        const std::string_view s = ln.text;
        std::vector<Node> runs;
        const auto plain = [&](std::size_t a, std::size_t b) {
            if (b > a) runs.push_back((text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures |
                                       fg(face::fg_default)).build());
        };
        std::size_t at = 0;
        for (const auto& r : ln.runs) {
            const std::size_t a = std::max<std::size_t>(r.beg, at), b = std::min<std::size_t>(r.end, s.size());
            if (b <= a) continue;
            plain(at, a);
            auto run = text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures;
            if (styles && r.face < styles->size()) {
                const auto& fs = (*styles)[r.face];
                run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(face::fg_default);
                if (fs.bold) run = std::move(run) | bold;
                if (fs.italic) run = std::move(run) | italic;
                if (fs.underline) run = std::move(run) | underline;
                if (fs.has_bg) runs.push_back((h(node(std::move(run).build())) | bg(rgb(fs.bg))).build());
                else runs.push_back(std::move(run).build());
            } else {
                runs.push_back((std::move(run) | fg(face::fg_default)).build());
            }
            at = b;
        }
        plain(at, s.size());
        Node row = (h_list(std::move(runs)) | height(l.line_h) | align(mayag::Align::center) | pad(0, pad_x)).build();
        if (static_cast<int>(li) == cursor_line) {
            const float x = pad_x + static_cast<float>(cursor_col) * l.cell_w;
            const std::size_t on = byte_of_col(s, cursor_col);
            row = z(node(std::move(row)),
                    node(InputCaret{.look = l, .at = {x, 2}, .height = l.line_h - 4,
                                    .under = on < s.size() ? std::string(s.substr(on, mayag::typo::seg::next_grapheme(s, on) - on)) : std::string(),
                                    .size = l.code, .mono = true}.view(c))).build();
        }
        rows.push_back(std::move(row));
    }
    return (v_list(std::move(rows)) | width(pct(100))).build();
}

} // namespace eemacs::gui
