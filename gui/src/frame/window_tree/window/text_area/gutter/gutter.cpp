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
        const int hid = display ? display->hidden_in(first, line) : 0;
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
        // diagnostic dot (worst severity on the line)
        if (diagnostics) {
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
