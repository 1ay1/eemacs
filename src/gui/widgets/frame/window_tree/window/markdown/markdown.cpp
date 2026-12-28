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

std::optional<int> Markdown::anchor(const Text& text, std::string_view name) {
    for (const auto& b : md::parse(whole(text)))
        if (!b.anchor.empty() && b.anchor == name) return b.line;
    return std::nullopt;
}
std::vector<std::string> Markdown::pictures(const Text& text) {
    std::vector<std::string> out;
    each_span(md::parse(whole(text)), [&](const md::Span& s) { if (s.image && !s.link.empty()) out.push_back(s.link); });
    return out;
}
std::string Markdown::code(const Text& text, int line) {
    for (const auto& b : md::parse(whole(text)))
        if (b.kind == md::Block::Kind::code && b.line == line) return b.text;
    return {};
}

namespace {
/// On the way to a line of the text (a link to a heading, the text's own pane
/// scrolled): the blocks around it are measured by one frame's layout, and the
/// view glides there over the next ones.
void glide(const Ctx& c, DocState& d, WindowId window, const std::string& source, mayag::ScrollState& scroll) {
    if (d.want < 0 && !d.to_end) return;
    if (d.to_end) d.goal = scroll.max_offset.y;
    if (d.goal < 0) {
        const auto doc = md::parse(source);
        int at = -1, after = -1;
        for (const auto& b : doc) {
            if (b.line <= static_cast<int>(d.want)) at = b.line;
            else { after = b.line; break; }
        }
        if (at < 0 || d.want == 0) d.goal = 0;   // (the top is the page's, with its margin)
        else {
            const auto a = encode(target::DocLine{window, static_cast<std::uint32_t>(at)}), pane = encode(target::TextArea{window});
            const auto n = after >= 0 ? encode(target::DocLine{window, static_cast<std::uint32_t>(after)}) : a;
            if (d.from.observed_id == a && d.next.observed_id == n && d.pane.observed_id == pane) {
                const float y = d.from.position.target().y - d.pane.position.target().y;
                const float far = after > at ? static_cast<float>((d.want - at) / (after - at)) : 0.0f;
                d.goal = std::clamp(scroll.offset.y + y + far * (d.next.position.target().y - d.from.position.target().y) - 20.0f, 0.0f, scroll.max_offset.y);
                d.from.observed_id = 0;   // (measured for this once: the next time, again)
            } else {
                c.track(d.pane, pane);
                c.track(d.from, a);
                c.track(d.next, n);
            }
        }
    }
    if (d.goal >= 0) {
        const float left = static_cast<float>(d.goal) - scroll.offset.y;
        if (std::abs(left) < 1.0f) {
            scroll.scroll_to({0, static_cast<float>(d.goal)});
            d.want = d.goal = -1;
            d.to_end = false;
            return;
        }
        scroll.scroll_to({0, scroll.offset.y + left * 0.3f});
    }
    mayag::request_animation_frame();
}
} // namespace

Node Markdown::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float vp_w = scroll->viewport.x > 0 ? scroll->viewport.x : c.size.x * 0.5f;
    const float col_w = std::clamp(vp_w - 64.0f, 240.0f, 760.0f), side = std::max(24.0f, (vp_w - col_w) / 2);
    const std::string source = whole(*text);

    if (doc) glide(c, *doc, window, source, *scroll);

    const auto build = [&] {
        return (h(node(Prose{.look = l, .source = source, .column = col_w, .links = true, .document = window,
                             .pictures = doc ? &doc->pictures : nullptr}.view(c))) | pad(28, side, 60, side)).build();
    };
    std::uint64_t shown = std::to_underlying(window);   // the pictures there are so far
    if (doc)
        for (const auto& [name, pic] : doc->pictures) shown = shown * 31 + pic.handle * 2 + static_cast<std::uint64_t>(pic.w);
    Node page = mayag::memo(mayag::MemoKey{}.add(source).add(vp_w).add(l.ui).add(l.code).add(shown).add(std::uint64_t{0x3a7c'd0c5}), build);
    return (v(node(std::move(page))) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip |
            bg(active ? face::bg_window : face::bg_window_dim) | on(target::TextArea{window}) |
            role(mayag::a11y::Role::group) | label("preview"))
        .build();
}

} // namespace eemacs::gui
