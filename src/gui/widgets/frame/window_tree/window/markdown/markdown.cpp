#include <eemacs/gui/widgets/frame/window_tree/window/markdown/markdown.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

#include <eemacs/core/markdown.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>

namespace eemacs::gui {

namespace {
namespace md = eemacs::core::markdown;

/// On the way to a line of the text (the text's own pane scrolled) or a place
/// on the page (a link to a heading): the view glides there over a few frames.
void glide(DocState& d, mayag::ScrollState& scroll) {
    if (d.want >= 0) {
        d.goal = d.want == 0 ? 0.0f : d.page->y_of(d.want) + Markdown::kAbove - 20;   // (the top is the page's, with its margin)
        d.want = -1;
    }
    if (d.to_end) d.goal = scroll.max_offset.y;
    if (d.goal < 0) return;
    const float goal = std::clamp(static_cast<float>(d.goal), 0.0f, scroll.max_offset.y), left = goal - scroll.offset.y;
    if (std::abs(left) < 1.0f) {
        scroll.scroll_to({0, goal});
        d.goal = -1;
        d.to_end = false;
        return;
    }
    scroll.scroll_to({0, scroll.offset.y + left * 0.3f});
    mayag::request_animation_frame();
}

[[nodiscard]] std::string plain_name(std::string_view s) {   // %20 and capitals: a link is as people type it
    std::string out;
    const auto hex = [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) ? ch - '0' : (std::tolower(static_cast<unsigned char>(ch)) - 'a') + 10; };
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
        } else out += static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
    }
    return out;
}
} // namespace

bool Markdown::go_to(DocState& d, std::string_view name) {
    if (!d.blocks) return false;
    const std::string is = plain_name(name);
    if (is.empty() || is == "top") { d.goal = 0; return true; }
    for (const auto& b : *d.blocks) {
        if (plain_name(b.anchor) != is && std::ranges::none_of(b.names, [&](const auto& n) { return plain_name(n) == is; })) continue;
        for (int f = b.fold; f >= 0; f = (*d.blocks)[static_cast<std::size_t>(f)].fold) {   // in a closed <details>: opened
            int n = 0;
            for (int i = 0; i < f; ++i) n += (*d.blocks)[static_cast<std::size_t>(i)].kind == md::Block::Kind::fold;
            const bool open = (*d.blocks)[static_cast<std::size_t>(f)].open != d.folds.contains(n);
            if (!open && !d.folds.erase(n)) d.folds.insert(n);
        }
        d.want = b.line;
        d.goal = -1;
        d.to_end = false;
        return true;
    }
    return false;
}

std::string Markdown::selected(const DocState& d) {
    if (!d.page || d.from == d.to) return {};
    const auto a = std::min(d.from, d.to), e = std::max(d.from, d.to);
    return a >= d.page->words.size() ? std::string() : d.page->words.substr(a, e - a);
}
int Markdown::line_at(const DocState& d, mayag::Vec2 at) {
    const int k = d.page ? d.page->part_at(at.y) : -1;
    return k < 0 ? 0 : d.page->parts[static_cast<std::size_t>(k)].line;
}

Node Markdown::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float vp_w = scroll->viewport.x > 0 ? scroll->viewport.x : c.size.x * 0.5f;
    const float vp_h = scroll->viewport.y > 0 ? scroll->viewport.y : c.size.y;
    const float col_w = std::floor(std::clamp(vp_w - 64.0f, 240.0f, 760.0f * l.ui / 13.0f)), side = std::floor(std::max(24.0f, (vp_w - col_w) / 2));
    const auto d = doc ? doc : std::make_shared<DocState>();
    if (!d->blocks || d->of != text.get()) {   // (the program reads it when the text changes, and asks for its pictures)
        std::string s;
        for (int i = 0; i < text->line_count(); ++i) s += std::string(text->line(i)) + "\n";
        d->blocks = std::make_shared<const std::vector<md::Block>>(md::parse(s));
        d->of = text.get();
        ++d->pictured;
    }
    const auto& g = l.theme->bg_window;
    std::uint64_t key = std::hash<const void*>{}(d->blocks.get());
    const auto stir = [&](auto v) { key = key * 1099511628211ull ^ std::hash<decltype(v)>{}(v); };
    for (const float v : {col_w, l.ui, l.code, l.line_h, g.c0, g.c1, g.c2}) stir(v);
    stir(d->pictured);
    for (const int f : d->folds) stir(f);
    if (!d->page || d->page_key != key) {
        d->page = std::make_shared<const DocPage>(DocPage::of(c, *d->blocks, {.look = l, .column = col_w, .document = true, .pictures = &d->pictures, .folds = &d->folds}));
        d->page_key = key;
        d->from = std::min<std::uint32_t>(d->from, static_cast<std::uint32_t>(d->page->words.size()));
        d->to = std::min<std::uint32_t>(d->to, static_cast<std::uint32_t>(d->page->words.size()));
    }
    if (d->press) d->from = d->to = d->page->letter(c, *std::exchange(d->press, std::nullopt));
    if (d->drag) d->to = d->page->letter(c, *std::exchange(d->drag, std::nullopt));
    glide(*d, *scroll);

    const float top = scroll->offset.y - kAbove;
    Node page = Prose{.look = l, .column = col_w, .document = window, .page = d->page.get(), .pictures = &d->pictures,
                      .top = top - 200, .bottom = top + vp_h + 200, .from = d->from, .to = d->to, .find = d->find, .find_line = d->find_line}.view(c);
    return (v(node((h(node(std::move(page))) | pad(kAbove, side, kBelow, side)).build())) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip |
            bg(active ? face::bg_window : face::bg_window_dim) | on(target::TextArea{window}) |
            role(mayag::a11y::Role::group) | label("preview"))
        .build();
}

} // namespace eemacs::gui
