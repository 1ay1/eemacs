#include <eemacs/gui/widgets/controls/choices/choices.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {

/// A segment's width in the strip (what wrapping counts).
[[nodiscard]] float width_of(const Choices& w, const Ctx& c, const Choices::Option& o) {
    return o.color ? 26.0f : 22 + w.look.advance(c, o.label, w.look.ui_small + 0.5f) + 2;
}

/// Which options go on which line, and the widest line.
struct Lines {
    std::vector<std::vector<std::size_t>> lines{1};
    float                                 width = 4;
};
[[nodiscard]] Lines wrapped(const Choices& w, const Ctx& c) {
    Lines out;
    float line_w = 4;
    for (std::size_t i = 0; i < w.options.size(); ++i) {
        const float ow = width_of(w, c, w.options[i]);
        if (line_w + ow > w.max_w && !out.lines.back().empty()) {
            out.lines.emplace_back();
            line_w = 4;
        }
        out.lines.back().push_back(i);
        line_w += ow;
        out.width = std::max(out.width, line_w);
    }
    return out;
}

} // namespace

float Choices::width(const Ctx& c) const { return wrapped(*this, c).width; }

Node Choices::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const auto one = [&](std::size_t i) -> Node {
        const Option& o = options[i];
        const bool cur = static_cast<int>(i) == chosen;
        if (o.color) {
            // a dot of the colour itself; the chosen one wears a ring
            auto dot = z(box() | size(16, 16) | radius(8) | bg(*o.color) | absolute(4, 4)) | size(24, 24) |
                       radius(12) | role(mayag::a11y::Role::button) | label(o.label);
            return cur      ? (std::move(dot) | border(2, face::fg_default)).build()
                   : locked ? std::move(dot).build()
                            : (std::move(dot) | pointer_cursor | on(o.target) | hovered(bg(face::bg_hover))).build();
        }
        auto seg = h(text_owned(o.label) | font(l.ui_small + 0.5f) | fg(cur ? face::fg_default : face::fg_dim))
                   | height(24) | pad(0, 11) | center | radius(corner(6)) |
                   role(mayag::a11y::Role::button) | label(o.label);
        return cur      ? (std::move(seg) | bg(face::bg_window) | border(1, face::line_strong) |
                           elevation(mayag::var::depth(2))).build()
               : locked ? std::move(seg).build()
                        : (std::move(seg) | pointer_cursor | on(o.target) | hovered(bg(face::bg_hover))).build();
    };
    std::vector<Node> strips;
    for (const auto& line : wrapped(*this, c).lines) {
        std::vector<Node> segs;
        for (const std::size_t i : line) segs.push_back(one(i));
        strips.push_back((h(h_list(std::move(segs), 2) | pad(2) | radius(corner(8)) |
                            bg(face::fade(face::fg_default, 0.06f)) | align(mayag::Align::center)))
                             .build());
    }
    return strips.size() == 1 ? std::move(strips.front()) : v_list(std::move(strips), 4).build();
}

} // namespace eemacs::gui
