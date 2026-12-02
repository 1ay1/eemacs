#include <eemacs/gui/frame/window_tree/window/text_area/gutter/gutter.hpp>

#include <algorithm>
#include <cstdlib>
#include <string>

#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

constexpr float kBarX = 3, kDotX = 9, kNumX = 18, kTrail = 14;

[[nodiscard]] int digits(int n) noexcept {
    int d = 1;
    while (n >= 10) { n /= 10; ++d; }
    return d;
}

[[nodiscard]] mayag::var::Token severity_token(Severity s) noexcept {
    switch (s) {
        case Severity::error:   return face::fg_error;
        case Severity::warning: return face::fg_warning;
        case Severity::note:    return face::fg_info;
    }
    return face::fg_info;
}

} // namespace

/// One Lisp margin / fringe mark as a node, `w` wide and `h` tall: margin
/// text in its face; a fringe bitmap by its name (Emacs's standard ones:
/// bars and rectangles as a bar, exclamation and question marks as the
/// glyph, arrows as a chevron, anything else a small square).
Node mark_node(const eemacs::core::WindowView::Mark& mk, const eemacs::core::FaceSet* faces, const Look& l, float w, float ht) {
    using namespace mayag::dsl;
    const eemacs::core::FaceStyle* fs = faces && mk.face < faces->styles.size() && mk.face ? &faces->styles[mk.face] : nullptr;
    const auto colour = [&](auto node_) {
        if (fs && fs->has_fg)
            return std::move(node_) | fg(mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8),
                                                      static_cast<std::uint8_t>(fs->fg)));
        return std::move(node_) | fg(face::fg_dim);
    };
    const auto tint = [&]() -> mayag::Color<mayag::Srgb> {
        if (fs && fs->has_fg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8), static_cast<std::uint8_t>(fs->fg));
        if (fs && fs->has_bg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->bg >> 16), static_cast<std::uint8_t>(fs->bg >> 8), static_cast<std::uint8_t>(fs->bg));
        return mayag::rgb<0x888888>;
    };
    std::string glyph = mk.text;
    if (mk.fringe) {
        const std::string& b = mk.text;
        const auto has = [&](std::string_view x) { return b.find(x) != std::string::npos; };
        if (has("bar") || has("rectangle") || has("line")) {
            const float bw = has("filled-rectangle") ? 5.0f : 3.0f;
            return (h(box() | size(bw, ht) | radius(1.5f) | bg(tint())) | size(w, ht) | justify(mayag::Justify::center)).build();
        }
        glyph = has("double-exclamation") ? "\u203c" : has("exclamation") ? "!" : has("question") ? "?"
              : has("arrow") || has("triangle") ? "\u203a" : "";
        if (glyph.empty())
            return (h(box() | size(5, 5) | radius(1) | bg(tint())) | size(w, ht) | align(mayag::Align::center) |
                    justify(mayag::Justify::center)).build();
    }
    auto t = colour(text_owned(std::move(glyph)) | font(l.code * 0.9f) | monospace | no_ligatures | semibold | clip_text);
    return (h(std::move(t).build()) | size(w, ht) | align(mayag::Align::center) | justify(mayag::Justify::center)).build();
}

float Gutter::px_width() const noexcept {
    const int d = numbers == LineNumbers::off ? 0 : std::max(3, digits(std::max(1, total_lines)));
    return kNumX + static_cast<float>(d) * look.cell_w + kTrail;
}

Node Gutter::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float gw = px_width();
    const float numw = gw - kNumX - kTrail;
    const auto row_y = [&](int line) {
        const int hid = display ? display->hidden_in(first, line) - display->extra_in(first, line) : 0;
        return static_cast<float>(line - first - hid) * l.line_h - frac;
    };

    std::vector<Node> layers;
    for (int li = first; li < last && li < total_lines; ++li) {
        if (display && display->hidden(li)) continue;
        const float y = row_y(li);
        // VCS bar / breakpoint
        for (const auto& f : fringe) {
            if (f.line != li) continue;
            if (f.mark == FringeMark::breakpoint) {
                layers.push_back((box() | size(9, 9) | radius(4.5f) | bg(face::fg_error) |
                                  absolute(kDotX - 4, y + (l.line_h - 9) / 2)).build());
                continue;
            }
            const auto tok = f.mark == FringeMark::added ? face::git_added
                           : f.mark == FringeMark::removed ? face::git_removed : face::git_modified;
            const float hgt = f.mark == FringeMark::removed ? 5.0f : l.line_h;
            const float top = f.mark == FringeMark::removed ? y + l.line_h - 3 : y;
            layers.push_back((box() | size(3, hgt) | radius(corner(1.5f)) | bg(tok) | absolute(kBarX - 2, top)).build());
        }
        // Lisp's own marks (flymake's indicator, diff-hl, git-gutter) win the column
        bool lisp_mark = false;
        if (marks)
            for (const auto& mk : *marks)
                if (mk.line == li && !mk.right && (mk.fringe || left_margin == 0)) {
                    layers.push_back((h(mark_node(mk, faces, l, 14, l.line_h)) | absolute(kDotX - 7, y)).build());
                    lisp_mark = true;
                    break;
                }
        // diagnostic dot (worst severity on the line)
        if (diagnostics && !lisp_mark) {
            std::optional<Severity> worst;
            for (const auto& d : *diagnostics)
                if (d.range.beg.line == li && (!worst || d.severity > *worst)) worst = d.severity;
            if (worst)
                layers.push_back((box() | size(6, 6) | radius(3) | bg(severity_token(*worst)) |
                                  absolute(kDotX - 3, y + (l.line_h - 6) / 2)).build());
        }
        if (numbers == LineNumbers::off) continue;
        const bool cur = li == current_line;
        const int shown = numbers == LineNumbers::relative && !cur ? std::abs(li - current_line) : li + 1;
        auto num = text_owned(std::to_string(shown)) | font(l.code * 0.88f) | monospace | no_ligatures |
                   text_align(mayag::TextAlign::right) |
                   fg(cur && active ? face::line_number_cur : face::line_number);
        layers.push_back((h(cur && active ? (std::move(num) | semibold).build() : std::move(num).build()) |
                          width(numw) | height(l.line_h) | align(mayag::Align::center) |
                          justify(mayag::Justify::end) | absolute(kNumX, y))
                             .build());
    }
    const float hh = std::max(1.0f, height_px);
    return (h(h_list(std::move(layers)) | size(gw, hh)) | size(gw, hh) | clip | on(target::Gutter{window}) |
            role(mayag::a11y::Role::none))
        .build();
}

} // namespace eemacs::gui
