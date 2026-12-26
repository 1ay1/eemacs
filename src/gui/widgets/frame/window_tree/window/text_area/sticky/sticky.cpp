#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sticky/sticky.hpp>

#include <eemacs/core/scopes.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_line/text_line.hpp>

namespace eemacs::gui {

std::vector<int> StickyLines::scopes(const Text& t, int line, int tab) { return eemacs::core::scope_lines(t.doc, line, tab); }

std::vector<int> StickyLines::of(const Text& t, int first, int tab, int most) {
    return eemacs::core::sticky_lines(t.doc, first, tab, most);
}

void StickyLines::edge(std::vector<Node>& layers, float w, float y) {
    using namespace mayag::dsl;
    layers.push_back((box() | size(w, 1) | bg(face::line_border) | absolute(0, y)).build());
    layers.push_back((box() | size(w, 2) | bg(mayag::colors::black.with_alpha(0.10f)) | absolute(0, y + 1)).build());
    layers.push_back((box() | size(w, 2) | bg(mayag::colors::black.with_alpha(0.04f)) | absolute(0, y + 3)).build());
}

Node StickyLines::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const Text& t = *text;
    const float lh = l.line_h, high = static_cast<float>(lines.size()) * lh;
    std::vector<Node> layers;
    layers.push_back((box() | size(width, high) | bg(ground) | absolute(0, 0)).build());
    for (std::size_t k = 0; k < lines.size(); ++k) {
        const int li = lines[k];
        const auto stamp = t.stamp(li);
        const std::uint64_t key = mayag::MemoKey{}
                                      .add(t.doc.id()).add(stamp.id).add(stamp.version)
                                      .add(display ? display->line_hash(li) : 0).add(t.faces ? t.faces->tick : 0)
                                      .add(l.code).add(l.line_h).add(l.ligatures).add(l.inactive_code).add(std::uint64_t{0x571c'4b11});
        Node row = mayag::memo(key, [&] {
            return (h(node(TextLine{.look = l, .text = &t, .line = li, .display = display}.view(c))) | height(lh) | align(mayag::Align::center)).build();
        });
        layers.push_back((h_list(std::vector<Node>{(h(node(std::move(row))) | absolute(text_x, 0)).build()}) |
                          size(width, lh) | clip | hovered(bg(face::bg_hover)) | pointer_cursor |
                          on(target::StickyLine{window, static_cast<std::uint32_t>(li)}) | absolute(0, static_cast<float>(k) * lh) |
                          role(mayag::a11y::Role::button) | label("go to this line")).build());
    }
    edge(layers, width, high);
    return (h_list(std::move(layers)) | size(width, high + 5) | absolute(0, 0)).build();
}

} // namespace eemacs::gui
