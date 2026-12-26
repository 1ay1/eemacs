#include <eemacs/gui/widgets/frame/window_tree/window/markdown/markdown.hpp>

#include <algorithm>

#include <eemacs/core/markdown.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>

namespace eemacs::gui {

namespace {
namespace md = eemacs::core::markdown;

[[nodiscard]] std::string whole(const Text& t) {
    std::string s;
    for (int i = 0; i < t.line_count() && s.size() < 600'000; ++i) s += std::string(t.line(i)) + "\n";
    return s;
}
template <class F> void each_span(const std::vector<md::Block>& doc, F f) {
    for (const auto& b : doc) {
        for (const auto& s : b.spans) f(s);
        for (const auto& row : b.rows)
            for (const auto& cell : row)
                for (const auto& s : cell) f(s);
    }
}
} // namespace

std::string Markdown::link(const Text& text, int i) {
    std::string out;
    each_span(md::parse(whole(text)), [&](const md::Span& s) {
        if (!s.link.empty() && i-- == 0) out = s.link;
    });
    return out;
}

Node Markdown::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float vp_w = scroll->viewport.x > 0 ? scroll->viewport.x : c.size.x * 0.5f;
    const float col_w = std::clamp(vp_w - 64.0f, 240.0f, 760.0f), side = std::max(24.0f, (vp_w - col_w) / 2);
    const std::string source = whole(*text);

    const auto build = [&] {
        return (h(node(Prose{.look = l, .source = source, .column = col_w, .links = true}.view(c))) | pad(28, side, 60, side)).build();
    };
    Node page = mayag::memo(mayag::MemoKey{}.add(source).add(vp_w).add(l.ui).add(l.code).add(std::uint64_t{0x3a7c'd0c5}), build);
    return (v(node(std::move(page))) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip |
            bg(active ? face::bg_window : face::bg_window_dim) | on(target::TextArea{window}) |
            role(mayag::a11y::Role::group) | label("preview"))
        .build();
}

} // namespace eemacs::gui
