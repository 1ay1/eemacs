#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/resizer/resizer.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages_panel/pages_panel.hpp>

namespace eemacs::gui {

namespace {

using mayag::Rect;
using mayag::Vec2;

struct Marks {
    std::vector<mayag::DrawList::RectFill> of;
    Vec2                                   size{1, 1};
};

void add_boxes(Marks& m, const PageWords& w, int a, int b, const mayag::Color<mayag::Srgb>& ink) {
    for (const Rect& r : Pages::lines(w, a, b)) m.of.push_back({r, ink});
}

/// Where `find` (small letters) is on the page: the letters it begins at. A line end is a space.
[[nodiscard]] std::vector<int> finds(const PageWords& w, std::string_view find) {
    std::vector<int> out;
    if (find.empty()) return out;
    const std::string& t = w.text;
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c == '\n' ? ' ' : c; };
    for (std::size_t i = 0; i + find.size() <= t.size(); ++i) {
        std::size_t k = 0;
        while (k < find.size() && low(t[i + k]) == find[k]) ++k;
        if (k == find.size()) out.push_back(static_cast<int>(std::ranges::lower_bound(w.starts, i) - w.starts.begin()));
    }
    return out;
}

/// What is typed into a field, as it is laid out in it. Its page is k pixels in a point.
struct Typed {
    std::string              shown;    // (a password: dots)
    std::vector<std::size_t> rows;     // where each line of it begins
    std::size_t              row = 0;  // the caret's
    float                    size = 0, line = 0, pad = 0, top = 0, caret = 0;
    Vec2                     off{};    // how far it is scrolled, for the caret to be in sight
    bool                     secret = false;

    Typed(const Ctx& c, const Look& l, const PageField& f, const mayag::TextEditState& t, float k) : shown(t.text), secret(f.secret) {
        if (secret) { shown.clear(); for (int i = col_count(t.text); i > 0; --i) shown += "\u2022"; }
        const std::size_t at = here(t, t.caret);
        rows.push_back(0);
        for (std::size_t i = 0; i < shown.size(); ++i) if (shown[i] == '\n') rows.push_back(i + 1);
        while (row + 1 < rows.size() && rows[row + 1] <= at) ++row;
        size = std::max(6.0f, std::min(f.lines ? 11.0f : f.at.size.y * 0.72f, 12.0f) * k), line = std::round(size * 1.25f), pad = std::round(2 * k);
        top = f.lines ? pad : std::round((f.at.size.y * k - line) / 2);
        caret = l.advance(c, std::string_view(shown).substr(rows[row], at - rows[row]), size);
        off = {std::max(0.0f, caret + 2 * pad + 2 - f.at.size.x * k), f.lines ? std::max(0.0f, top + static_cast<float>(row + 1) * line - f.at.size.y * k) : 0.0f};
    }
    [[nodiscard]] std::size_t here(const mayag::TextEditState& t, std::size_t i) const { return secret ? static_cast<std::size_t>(col_count(std::string_view(t.text).substr(0, i))) * 3 : i; }
    [[nodiscard]] std::string_view text(std::size_t r) const { return std::string_view(shown).substr(rows[r], (r + 1 < rows.size() ? rows[r + 1] - 1 : shown.size()) - rows[r]); }
};

constexpr float kBar = 372;   // the bar's width, with neither a chapter's name nor a word on its first button

/// A field with what is typed over what the page's picture has there.
struct TypedField {
    const Look&                 l;
    const PageField&            f;
    const mayag::TextEditState& t;
    float                       k = 1;
    bool                        dark = false, focused = false;
    [[nodiscard]] Node view(const Ctx& c) const;
};
Node TypedField::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Ink = mayag::Color<mayag::Srgb>;
    const Typed y(c, l, f, t, k);
    const Ink ink = dark ? Ink{0.92f, 0.92f, 0.92f, 1} : Ink{0, 0, 0, 1};
    std::vector<Node> layers;
    const std::size_t a = y.here(t, t.selection_start()), b = y.here(t, t.selection_end());
    for (std::size_t r = 0; r < y.rows.size(); ++r) {
        const std::string_view text = y.text(r);
        const float at = y.top + static_cast<float>(r) * y.line - y.off.y;
        if (at + y.line < 0 || at > f.at.size.y * k) continue;
        if (const std::size_t from = std::max(a, y.rows[r]), to = std::min(b, y.rows[r] + text.size()); focused && from < to) {
            const float x = l.advance(c, text.substr(0, from - y.rows[r]), y.size), x2 = l.advance(c, text.substr(0, to - y.rows[r]), y.size);
            layers.push_back((box() | size(x2 - x, y.line) | absolute(y.pad + x - y.off.x, at) | bg(Ink{0.2f, 0.45f, 1.0f, 0.35f})).build());
        }
        if (!text.empty()) layers.push_back((h(text_owned(std::string(text)) | font(y.size) | fg(ink)) | height(y.line) | align(mayag::Align::center) | absolute(y.pad - y.off.x, at)).build());
    }
    if (focused) layers.push_back((box() | size(std::max(1.5f, std::round(k)), y.line) | absolute(y.pad + y.caret - y.off.x, y.top + static_cast<float>(y.row) * y.line - y.off.y) | bg(ink) | opacity(l.caret_glow(c, l.typed))).build());
    return (z(std::move(layers)) | size(f.at.size.x * k, f.at.size.y * k) | clip | bg(dark ? Ink{0.14f, 0.16f, 0.22f, 1} : Ink{0.93f, 0.95f, 1, 1})).build();
}

} // namespace

std::size_t Pages::typed_at(const Ctx& c, const Look& l, const PageField& f, const mayag::TextEditState& t, float k, Vec2 at) {
    const Typed y(c, l, f, t, k);
    const auto r = static_cast<std::size_t>(std::clamp((at.y + y.off.y - y.top) / std::max(1.0f, y.line), 0.0f, static_cast<float>(y.rows.size() - 1)));
    const std::string_view text = y.text(r);
    const float x = at.x + y.off.x - y.pad;
    std::size_t i = 0;
    for (float was = 0; i < text.size();) {
        const std::size_t next = mayag::typo::seg::next_grapheme(text, i);
        const float to = l.advance(c, text.substr(0, next), y.size);
        if (x < (was + to) / 2) break;
        was = to, i = next;
    }
    return f.secret ? byte_of_col(t.text, static_cast<int>((y.rows[r] + i) / 3)) : y.rows[r] + i;
}

void PagesState::resize(std::vector<Vec2> s) {
    sizes = std::move(s);
    at = std::clamp(at, 0, std::max(0, static_cast<int>(sizes.size()) - 1));
    from.reset(), to.reset(), found.reset(), filling.reset(), box.reset();
    relay();
}

void PagesState::relay() {
    const int rows = sizes.empty() ? 0 : row(static_cast<int>(sizes.size()) - 1) + 1;
    above.assign(static_cast<std::size_t>(rows) + 1, 0);
    for (int r = 0; r < rows; ++r) {
        float tall = 0;
        for (int p = first(r); p <= last_of(r); ++p) tall = std::max(tall, shown(p).y);
        above[static_cast<std::size_t>(r) + 1] = above[static_cast<std::size_t>(r)] + static_cast<double>(tall);
    }
}

std::string PagesState::label(int page) const {
    const auto i = static_cast<std::size_t>(page);
    return i < labels.size() && !labels[i].empty() ? labels[i] : std::to_string(page + 1);
}

/// What the bar takes of the pane's foot: a page fitted to the pane stays clear of it.
static float under_bar(Vec2 pane) noexcept { return pane.x > kBar + 16 && pane.y > 120 ? Pages::kBarH + 14 : 0; }

float Pages::scale(const PagesState& s, Vec2 pane) noexcept {
    if (s.zoom > 0) return s.zoom;
    const int n = static_cast<int>(s.sizes.size());
    const bool pairs = s.side != PagesState::Side::one && n > 1;
    float wide = 1, tall = 1;
    for (int i = 0; i < n; ++i) {   // (of a few thousand pages: nothing)
        const Vec2 p = s.shown(i);
        wide = std::max(wide, p.x), tall = std::max(tall, p.y);
    }
    const float across = (pane.x - 2 * kPad - (pairs ? kGap : 0)) / (pairs ? 2 * wide : wide);
    return s.whole ? std::clamp(std::min(across, (pane.y - 2 * kGap - under_bar(pane)) / tall), kLeast, kMost) : std::clamp(across, 0.2f, 1.9f);
}

Rect Pages::place(const PagesState& s, Vec2 pane, int page) noexcept {
    const float k = scale(s, pane);
    const auto size = [&](int p) { const Vec2 z = s.shown(p); return Vec2{std::round(z.x * k), std::round(z.y * k)}; };
    const int row = s.row(page), first = s.first(row), last = s.last_of(row);
    const Vec2 own = size(page);
    float wide = own.x, before = 0, tall = own.y;
    if (last > first) {
        const Vec2 other = size(page == first ? last : first);
        wide += other.x + kGap, tall = std::max(tall, other.y);
        if (page == last) before = other.x + kGap;
    }
    const double y = s.single ? static_cast<double>(std::max(kPad, (pane.y - (s.whole ? under_bar(pane) : 0) - tall) / 2)) : static_cast<double>(kPad) + s.above[static_cast<std::size_t>(row)] * static_cast<double>(k) + row * static_cast<double>(kGap);
    return {{std::round(std::max(kPad, (pane.x - wide) / 2)) + before, static_cast<float>(std::round(y))}, own};
}

int Pages::row_at(const PagesState& s, Vec2 pane, float y) noexcept {
    if (s.single) return s.row(s.at);
    const auto k = static_cast<double>(scale(s, pane));
    int lo = 0, hi = static_cast<int>(s.above.size()) - 2;
    while (lo < hi) {   // the first that ends below it
        const int mid = (lo + hi) / 2;
        if (static_cast<double>(kPad) + s.above[static_cast<std::size_t>(mid) + 1] * k + mid * static_cast<double>(kGap) < static_cast<double>(y)) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

std::pair<int, int> Pages::seen(const PagesState& s, Vec2 pane, float top) noexcept {
    const int first = row_at(s, pane, top);
    int last = row_at(s, pane, top + pane.y);
    if (last > first && place(s, pane, s.first(last)).origin.y >= top + pane.y) --last;   // (only the gap before it)
    return {s.first(first), s.last_of(last)};
}

int Pages::page_at(const PagesState& s, Vec2 pane, Vec2 at) noexcept {
    const int row = row_at(s, pane, at.y), last = s.last_of(row);
    return last > s.first(row) && at.x > place(s, pane, last).origin.x - kGap / 2 ? last : s.first(row);
}

float Pages::tall(const PagesState& s, Vec2 pane) noexcept {
    const int row = s.single ? s.row(s.at) : s.row(static_cast<int>(s.sizes.size()) - 1);
    float under = 0;
    for (int i = s.first(row); i <= s.last_of(row); ++i) { const Rect r = place(s, pane, i); under = std::max(under, r.origin.y + r.size.y); }
    return s.whole && s.single ? std::max(pane.y, under) : under + kPad + kBarH;
}

void Pages::put(const PagesState& s, mayag::ScrollState& scroll, Vec2 to) noexcept {
    const Vec2 pane = scroll.viewport;
    const Rect r = place(s, pane, s.at);
    scroll.offset = {std::clamp(to.x, 0.0f, std::max(0.0f, r.origin.x + r.size.x + kPad - pane.x)), std::clamp(to.y, 0.0f, std::max(0.0f, tall(s, pane) - pane.y))};
    scroll.velocity = {};
}

Rect Pages::turned(const Rect& r, Vec2 size, int turns) noexcept {
    const float x = r.origin.x, y = r.origin.y, w = r.size.x, h = r.size.y;
    switch (turns & 3) {
        case 1: return {{size.y - y - h, x}, {h, w}};
        case 2: return {{size.x - x - w, size.y - y - h}, {w, h}};
        case 3: return {{y, size.x - x - w}, {h, w}};
        default: return r;
    }
}
Vec2 Pages::unturned(Vec2 p, Vec2 size, int turns) noexcept {
    switch (turns & 3) {
        case 1: return {p.y, size.y - p.x};
        case 2: return {size.x - p.x, size.y - p.y};
        case 3: return {size.x - p.y, p.x};
        default: return p;
    }
}

void Pages::arrive(PagesState& s, mayag::ScrollState& scroll) noexcept {
    if (!s.go || s.sizes.empty() || scroll.viewport.x <= 0) return;
    const Vec2 pane = scroll.viewport;
    s.at = std::clamp(s.go->page, 0, static_cast<int>(s.sizes.size()) - 1);
    const Rect r = place(s, pane, s.at);
    const float k = scale(s, pane);
    float y = r.origin.y - kGap;
    if (s.go->top) y = r.origin.y + s.go->y * k;
    else if (s.go->y > 0) y = r.origin.y + turned({{0, s.go->y}, {0, 0}}, s.sizes[static_cast<std::size_t>(s.at)], s.turns).origin.y * k - pane.y * 0.3f;
    put(s, scroll, {scroll.offset.x, y});
    s.go.reset();
}
PagesState::Place Pages::here(const PagesState& s, const mayag::ScrollState& scroll) noexcept {
    if (s.sizes.empty() || scroll.viewport.x <= 0) return {};
    const int page = seen(s, scroll.viewport, scroll.offset.y + 1).first;
    return {page, (scroll.offset.y - place(s, scroll.viewport, page).origin.y) / scale(s, scroll.viewport), true};
}
PagesState::Place Pages::line(const PagesState& s, const mayag::ScrollState& scroll) noexcept {
    if (s.sizes.empty() || scroll.viewport.x <= 0) return {};
    const float y = scroll.offset.y + scroll.viewport.y * 0.4f;
    const int page = seen(s, scroll.viewport, y).first;
    return {page, (y - place(s, scroll.viewport, page).origin.y) / scale(s, scroll.viewport)};
}
void Pages::jump(PagesState& s, const mayag::ScrollState& scroll, PagesState::Place to) {
    s.back.push_back(here(s, scroll));
    if (s.back.size() > 100) s.back.erase(s.back.begin());
    s.ahead.clear();
    s.go = to;
}
void Pages::travel(PagesState& s, const mayag::ScrollState& scroll, bool back) {
    auto& from = back ? s.back : s.ahead;
    if (from.empty()) return;
    (back ? s.ahead : s.back).push_back(here(s, scroll));
    s.go = from.back();
    from.pop_back();
}

std::optional<PagesState::Spot> Pages::letter(const PagesState& s, Vec2 pane, Vec2 at) {
    if (s.sizes.empty()) return std::nullopt;
    const int page = page_at(s, pane, at);
    const auto it = s.words.find(page);
    if (it == s.words.end() || !it->second || it->second->boxes.empty()) return std::nullopt;
    const Rect r = place(s, pane, page);
    const float k = scale(s, pane);
    const Vec2 p = unturned({(at.x - r.origin.x) / k, (at.y - r.origin.y) / k}, s.sizes[static_cast<std::size_t>(page)], s.turns);
    int best = 0;
    float least = std::numeric_limits<float>::max();
    const auto& boxes = it->second->boxes;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const Rect& b = boxes[i];
        if (b.size.x <= 0) continue;
        // (between two columns: the end of the left one's line, not the start of the right one's, with all that is between)
        const float dx = std::max({(b.origin.x - p.x) * 3, 0.0f, p.x - b.origin.x - b.size.x}), dy = std::max({b.origin.y - p.y, 0.0f, p.y - b.origin.y - b.size.y});
        const float d = dx + dy * 6;   // (along the line sooner than up or down)
        if (d < least) least = d, best = static_cast<int>(i) + (p.x > b.origin.x + b.size.x / 2 ? 1 : 0);
    }
    return PagesState::Spot{page, best};
}

std::string Pages::selected(const PagesState& s) {
    if (!s.from || !s.to || *s.from == *s.to) return {};
    const auto a = std::min(*s.from, *s.to), b = std::max(*s.from, *s.to);
    std::string out;
    for (int p = a.first; p <= b.first; ++p) {
        const auto it = s.words.find(p);
        if (it == s.words.end() || !it->second) continue;
        const auto& w = *it->second;
        const auto byte = [&](int i) { return i < static_cast<int>(w.starts.size()) ? w.starts[static_cast<std::size_t>(std::max(0, i))] : w.text.size(); };
        const std::size_t x = p == a.first ? byte(a.second) : 0, y = p == b.first ? byte(b.second) : w.text.size();
        if (!out.empty() && !out.ends_with('\n')) out += '\n';
        if (y > x) out += w.text.substr(x, y - x);
    }
    return out;
}

void Pages::pick_word(PagesState& s, PagesState::Spot at) {
    const auto it = s.words.find(at.first);
    if (it == s.words.end() || !it->second) return;
    const auto& w = *it->second;
    const auto part = [&](int i) {
        if (i < 0 || i >= static_cast<int>(w.starts.size())) return false;
        const char c = w.text[w.starts[static_cast<std::size_t>(i)]];
        return (static_cast<unsigned char>(c) & 0x80) != 0 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '\'';
    };
    int a = at.second, b = at.second;
    if (!part(a) && part(a - 1)) --a, --b;
    while (part(a - 1)) --a;
    while (part(b)) ++b;
    if (b > a) s.from = {at.first, a}, s.to = {at.first, b};
}

void Pages::pick_line(PagesState& s, PagesState::Spot at) {
    const auto it = s.words.find(at.first);
    if (it == s.words.end() || !it->second) return;
    const auto& w = *it->second;
    const auto part = [&](int i) { return i >= 0 && i < static_cast<int>(w.starts.size()) && w.text[w.starts[static_cast<std::size_t>(i)]] != '\n'; };
    int a = at.second, b = at.second;
    if (!part(a) && part(a - 1)) --a, --b;
    while (part(a - 1)) --a;
    while (part(b)) ++b;
    if (b > a) s.from = {at.first, a}, s.to = {at.first, b};
}

std::vector<Rect> Pages::lines(const PageWords& w, int a, int b) {
    std::vector<Rect> out;
    std::optional<Rect> run;
    const auto flush = [&] { if (run && run->size.x > 0) out.push_back(*run); run.reset(); };
    for (int i = std::max(0, a); i < std::min(b, static_cast<int>(w.boxes.size())); ++i) {
        const Rect& r = w.boxes[static_cast<std::size_t>(i)];
        if (w.text[w.starts[static_cast<std::size_t>(i)]] == '\n') { flush(); continue; }
        const bool same = run && std::abs(r.origin.y + r.size.y / 2 - run->origin.y - run->size.y / 2) < std::max(run->size.y, r.size.y) * 0.5f &&
                          r.origin.x >= run->origin.x - 1 && r.origin.x <= run->origin.x + run->size.x + 3 * r.size.y;
        if (!same) { flush(); run = r; continue; }
        const float x2 = std::max(run->origin.x + run->size.x, r.origin.x + r.size.x), y = std::min(run->origin.y, r.origin.y), y2 = std::max(run->origin.y + run->size.y, r.origin.y + r.size.y);
        run = Rect{{run->origin.x, y}, {x2 - run->origin.x, y2 - y}};
    }
    flush();
    return out;
}

Node Pages::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const Vec2 pane = scroll->viewport;
    const auto& s = state;
    std::vector<Node> layers;
    if (!s || s->sizes.empty() || pane.x <= 0) {
        const std::string says = !s || s->why.empty() ? "Opening " + (s ? s->file.substr(s->file.rfind('/') + 1) : std::string()) + "\u2026" : s->why == "locked" ? std::string("This PDF is locked. Click here to type its password.") : s->why == "missing" ? std::string("Install poppler to see PDFs here") : "This PDF can't be shown: " + s->why;
        layers.push_back((v(node(h(text_owned(says) | font(l.ui) | fg(face::fg_dim)).build())) | center | size(mayag::pct(100), mayag::pct(100)) |
                          mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | on(target::TextArea{window})).build());
        return (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) |
                role(mayag::a11y::Role::group) | label("pages")).build();
    }
    const int n = static_cast<int>(s->sizes.size());
    arrive(*s, *scroll);
    const float k = scale(*s, pane), top = scroll->offset.y;
    const auto [first, last] = seen(*s, pane, top);
    std::vector<Node> sheets;
    float wide = pane.x;
    const mayag::Color<mayag::Srgb> paper = s->dark ? mayag::Color<mayag::Srgb>{0.1f, 0.1f, 0.1f, 1} : mayag::Color<mayag::Srgb>{1, 1, 1, 1};
    for (int i = s->single ? first : std::max(0, first - 1); i <= (s->single ? last : std::min(n - 1, last + 1)); ++i) {
        const Rect r = place(*s, pane, i);
        const Vec2 own = s->sizes[static_cast<std::size_t>(i)];
        wide = std::max(wide, r.origin.x + r.size.x + kPad);
        std::vector<Node> page;
        const auto shot = s->shots.find(i);
        if (shot != s->shots.end() && shot->second.handle != 0 && shot->second.look == s->look()) page.push_back((mayag::dsl::image(shot->second.handle) | size(r.size.x, r.size.y)).build());
        if (const auto w = s->words.find(i); w != s->words.end() && w->second) {
            auto marks = std::make_shared<Marks>();
            marks->size = s->shown(i);
            const auto hits = finds(*w->second, s->find);
            int length = 0;
            for (const char ch : s->find) length += (static_cast<unsigned char>(ch) & 0xC0) != 0x80;
            for (std::size_t h = 0; h < hits.size(); ++h) {
                const bool is = s->found && s->found->first == i && std::min<int>(s->found->second, static_cast<int>(hits.size()) - 1) == static_cast<int>(h);
                add_boxes(*marks, *w->second, hits[h], hits[h] + length, mayag::Color<mayag::Srgb>{1.0f, is ? 0.5f : 0.85f, 0.0f, is ? 0.5f : 0.35f});
            }
            if (s->from && s->to && *s->from != *s->to) {
                const auto a = std::min(*s->from, *s->to), b = std::max(*s->from, *s->to);
                if (i >= a.first && i <= b.first)
                    add_boxes(*marks, *w->second, i == a.first ? a.second : 0, i == b.first ? b.second : static_cast<int>(w->second->boxes.size()), mayag::Color<mayag::Srgb>{0.2f, 0.45f, 1.0f, 0.28f});
            }
            if (!marks->of.empty()) {
                for (auto& f : marks->of) f.rect = turned(f.rect, own, s->turns);
                mayag::Style st;
                st.layout.width = mayag::px(r.size.x);
                st.layout.height = mayag::px(r.size.y);
                page.push_back(Node::make_canvas(
                    [](mayag::DrawList& dl, const Rect& f, const void* u) {
                        const auto& m = *static_cast<const Marks*>(u);
                        dl.fill_rects(m.of, f.origin, {f.width() / m.size.x, f.height() / m.size.y});
                    },
                    std::shared_ptr<const void>(std::move(marks)), std::move(st)));
            }
            const auto& links = w->second->links;
            for (std::size_t j = 0; j < (s->boxing ? 0 : std::min<std::size_t>(links.size(), 1000)); ++j) {
                const Rect a = turned(links[j].at, own, s->turns);
                page.push_back((box() | size(a.size.x * k, a.size.y * k) | absolute(a.origin.x * k, a.origin.y * k) | radius(2) | pointer_cursor |
                                when(!links[j].to.empty(), tooltip(links[j].to)) | hovered(bg(face::fade(face::fg_accent, 0.14f))) | on(target::DocLink{window, link(i, static_cast<int>(j))})).build());
            }
        }
        // what is marked: its note shows when it is rested on
        if (const auto ms = s->marks.find(i); ms != s->marks.end() && !s->boxing)
            for (std::size_t j = 0; j < std::min<std::size_t>(ms->second.size(), 1000); ++j) {
                const auto& m = ms->second[j];
                const Rect a = turned(m.at, own, s->turns);
                page.push_back((box() | size(a.size.x * k, a.size.y * k) | absolute(a.origin.x * k, a.origin.y * k) | radius(2) | hovered(bg(face::fade(face::fg_accent, 0.10f))) |
                                when(!m.note.empty(), tooltip(m.by.empty() ? m.note : m.by + ": " + m.note)) | on(target::PagesMark{window, link(i, static_cast<int>(j))})).build());
            }
        // what can be filled in, and what is typed there
        if (const auto fs = s->fields.find(i); fs != s->fields.end() && !s->boxing)
            for (std::size_t j = 0; j < fs->second.size(); ++j) {
                const auto& f = fs->second[j];
                if (f.fixed) continue;
                const bool here = active && s->filling && s->filling->page == i && s->filling->index == static_cast<int>(j), typing = here && f.kind == 3;
                const Rect a = turned(f.at, own, s->turns);
                if (typing || f.fresh) {
                    mayag::TextEditState says;
                    if (!typing) says.text = f.says;
                    page.push_back((h(node(TypedField{l, f, typing ? s->filling->text : says, k, s->dark, typing}.view(c))) | absolute(a.origin.x * k, a.origin.y * k)).build());
                }
                const Vec2 over = typing ? f.at.size : a.size;   // (on a turned page it is typed upright all the same)
                if (f.kind <= 2) {   // (poppler's own tick wants a font that may not be here)
                    using Ink = mayag::Color<mayag::Srgb>;
                    const Ink ink = s->dark ? Ink{0.92f, 0.92f, 0.92f, 1} : Ink{0.1f, 0.1f, 0.15f, 1};
                    const float side = std::min(over.x, over.y) * k;
                    Node mark = !f.on ? box().build() : f.kind == 1 ? mayag::dsl::icon(c, Icon::check, side * 0.8f, ink) : (box() | size(side * 0.5f, side * 0.5f) | radius(side * 0.25f) | bg(ink)).build();
                    page.push_back((h(h(node(std::move(mark))) | size(side, side) | center | radius(f.kind == 1 ? 2.0f : side / 2) | border(1, ink)) | size(over.x * k, over.y * k) | center | bg(paper) |
                                    absolute(a.origin.x * k, a.origin.y * k)).build());
                }
                page.push_back((box() | size(over.x * k, over.y * k) | absolute(a.origin.x * k, a.origin.y * k) | radius(2) | cursor(f.kind == 3 ? mayag::CursorShape::text : mayag::CursorShape::pointer) |
                                bg(mayag::Color<mayag::Srgb>{0.3f, 0.5f, 1.0f, typing ? 0.0f : 0.13f}) | hovered(bg(mayag::Color<mayag::Srgb>{0.3f, 0.5f, 1.0f, typing ? 0.0f : 0.24f})) | when(here, border(2, face::fg_accent)) |
                                when(!here, tooltip(f.kind == 3 ? "Fill this in (Tab goes to the next)" : f.kind == 4 ? "Choose (Tab, then Enter)" : "Tick (Tab, then Space)")) |
                                on(target::PagesField{window, link(i, static_cast<int>(j))})).build());
            }
        if (s->box && s->box->first == i) {   // the part being picked
            const Rect a = turned(s->box->second, own, s->turns);
            page.push_back((box() | size(a.size.x * k, a.size.y * k) | absolute(a.origin.x * k, a.origin.y * k) | bg(face::fade(face::fg_accent, 0.14f)) | border(1.5f, face::fg_accent)).build());
        }
        sheets.push_back((z(std::move(page)) | size(r.size.x, r.size.y) | bg(paper) | absolute(r.origin.x, r.origin.y) | border(1, face::line_border)).build());
    }
    Node all = (z(std::move(sheets)) | size(wide, tall(*s, pane))).build();
    layers.push_back((v(node(std::move(all))) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::both) | size(mayag::pct(100), mayag::pct(100)) | clip |
                      when(s->boxing, cursor(mayag::CursorShape::crosshair)) | on(target::TextArea{window})).build());

    if (const auto from = s->peek && s->peek->shot.handle != 0 ? s->words.find(static_cast<int>(s->peek->link >> 12)) : s->words.end(); from != s->words.end() && from->second && (s->peek->link & 0xFFFu) < from->second->links.size()) {
        const int page = from->first;
        const Rect r = place(*s, pane, page), a = turned(from->second->links[s->peek->link & 0xFFFu].at, s->sizes[static_cast<std::size_t>(page)], s->turns);
        const float w = kPeek.x, tall = std::round(w * static_cast<float>(s->peek->shot.h) / static_cast<float>(std::max(1, s->peek->shot.w)));
        const float up = r.origin.y + a.origin.y * k - top, under = up + a.size.y * k + 8;
        const Vec2 at{std::clamp(r.origin.x + a.origin.x * k - scroll->offset.x, 8.0f, std::max(8.0f, pane.x - w - 8)), under + tall + 8 < pane.y ? under : std::max(8.0f, up - tall - 8)};
        layers.push_back((h(mayag::dsl::image(s->peek->shot.handle) | size(w, tall)) | size(w, tall) | bg(paper) | radius(corner(8)) | clip | border(1, face::line_border) | absolute(std::round(at.x), std::round(at.y))).build());
    }

    // what to do with what is selected, under its end
    if (const auto w = s->inks && s->from && s->to && *s->from != *s->to ? s->words.find(std::max(*s->from, *s->to).first) : s->words.end(); w != s->words.end() && w->second) {
        const auto a = std::min(*s->from, *s->to), b = std::max(*s->from, *s->to);
        const auto rows = lines(*w->second, a.first == b.first ? a.second : 0, b.second);
        const Rect r = place(*s, pane, b.first), e = rows.empty() ? Rect{} : turned(rows.back(), s->sizes[static_cast<std::size_t>(b.first)], s->turns);
        constexpr float kW = 286, kH = 36;
        const float up = r.origin.y + e.origin.y * k - top, under = up + e.size.y * k + 8;
        if (!rows.empty() && under > 0 && up < pane.y && pane.x > kW + 16) {
            static constexpr const char* kNames[]{"Highlight in Yellow", "Highlight in Green", "Highlight in Blue", "Highlight in Pink", "Highlight in Orange"};
            std::vector<Node> cells;
            const auto cell = [&](std::uint8_t what, std::string_view tip, std::string_view keys, Node inside) {
                cells.push_back(Chip{.look = l, .target = target::PagesInk{window, what}, .tip = std::string(tip), .keys = std::string(keys), .height = 28, .pad_x = 0, .label = std::string(tip)}
                                    .view(c, (h(node(std::move(inside))) | size(28, 28) | center).build()));
            };
            for (std::uint8_t i = 0; i < kInks.size(); ++i) {
                const auto part = [&](int shift) { return static_cast<float>(kInks[i] >> shift & 0xFFu) / 255.0f; };
                cell(i, kNames[i], i == 0 ? "H" : "", (box() | size(16, 16) | radius(8) | bg(mayag::Color<mayag::Srgb>{part(16), part(8), part(0), 1})).build());
            }
            const auto letter = [&](const char* of, float line_y) {
                return (z(node((h(text_owned(std::string(of)) | font(l.ui) | fg(face::fg_default)) | size(16, 18) | center).build()), node((box() | size(12, 1.5f) | absolute(2, line_y) | bg(face::fg_default)).build())) | size(16, 18)).build();
            };
            cells.push_back(Hairline{.down = true, .length = 16}.view(c));
            cell(underline, "Underline", "U", letter("U", 16));
            cell(strike, "Strike Out", "S", letter("S", 9));
            cell(note, "Highlight with a Note", "M", mayag::dsl::icon(c, Icon::pencil, 14, mayag::Color<mayag::Srgb>(face::fg_default)));
            cell(copy, "Copy", "Ctrl+C", mayag::dsl::icon(c, Icon::copy, 14, mayag::Color<mayag::Srgb>(face::fg_default)));
            const float x = std::clamp(r.origin.x + (e.origin.x + e.size.x / 2) * k - scroll->offset.x - kW / 2, 8.0f, pane.x - kW - 8);
            const float y = under + kH + 60 < pane.y ? under : std::max(8.0f, up - kH - 8);
            layers.push_back((h_list(std::move(cells), 2) | align(mayag::Align::center) | justify(mayag::Justify::center) | size(kW, kH) | radius(corner(10)) | sheet::popup |
                              absolute(std::round(x), std::round(y)) | role(mayag::a11y::Role::group) | label("What is selected")).build());
        }
    }

    // the chapter's name, then the word on the first button: what a narrow pane has no room for
    const int chapter = PagesPanel::chapter(*s, line(*s, *scroll));
    const bool named = !s->outline.empty() && pane.x > 700, worded = pane.x > 470;
    constexpr float kNamed = 190, kWorded = 66;
    const float kBarW = kBar + (worded ? kWorded : 0) + (named ? kNamed + 11 : 0);
    if (pane.x > kBar + 16 && pane.y > 120) {
        const auto button = [&](Icon i, Do what, std::string_view tip, std::string_view keys, bool can = true) {
            return IconButton{.icon = i, .box = {28, 28}, .target = target::PaneAct{window, what}, .tip = std::string(tip), .keys = std::string(keys), .enabled = can}.view(c);
        };
        const auto words = [&](std::string says, Do what, std::string_view tip, float w) {
            return Chip{.look = l, .target = target::PaneAct{window, what}, .tip = std::string(tip), .height = 28, .pad_x = 4, .label = std::string(tip)}
                .view(c, (h(text_owned(std::move(says)) | font(l.ui_small) | fg(face::fg_default)) | width(w) | center).build());
        };
        std::vector<Node> cells;
        const int at = PagesPanel::page(*s, *scroll);
        const std::string own = s->label(at), number = std::to_string(at + 1);
        const bool shut = s->panel == PagesState::Panel::none;
        const std::string list = s->outline.empty() ? "Pages" : "Contents", tip = (shut ? "Show the " : "Hide the ") + (s->outline.empty() ? std::string("Pages") : std::string("Table of Contents"));
        std::vector<Node> inside;
        inside.push_back(mayag::dsl::icon(c, Icon::list_tree, 14, mayag::Color<mayag::Srgb>(face::fg_default)));
        if (worded) inside.push_back((text_owned(list) | font(l.ui_small) | fg(face::fg_default)).build());
        cells.push_back(Chip{.look = l, .target = target::PaneAct{window, Do::pages_panel}, .tip = tip, .keys = "F9", .height = 28, .pad_x = 7, .selected = !shut, .label = tip}
                            .view(c, (h_list(std::move(inside), 6) | width(worded ? 28 + kWorded - 14 : 14) | align(mayag::Align::center) | justify(mayag::Justify::center)).build()));
        cells.push_back(Hairline{.down = true, .length = 16}.view(c));
        cells.push_back(button(Icon::chevron_left, Do::pages_back, "Back to Where You Were", "Alt+Left", !s->back.empty()));
        if (named) {
            const std::string name = chapter >= 0 ? s->outline[static_cast<std::size_t>(chapter)].title : std::string("Before the first chapter");
            cells.push_back(Chip{.look = l, .target = target::PaneAct{window, Do::pages_chapter}, .tip = name + "\nClick to go to a chapter", .keys = "G", .height = 28, .pad_x = 6, .label = "Chapter: " + name}
                                .view(c, (h(text_owned(name) | font(l.ui_small) | fg(chapter >= 0 ? face::fg_default : face::fg_faint) | ellipsis | shrink() | min_size(0, 0)) | width(kNamed - 12) | clip | center).build()));
            cells.push_back(Hairline{.down = true, .length = 16}.view(c));
        }
        cells.push_back(words((own == number ? number : own + "  (" + number + ")") + " / " + std::to_string(n), Do::page_go, "Go to a Page", 98));
        cells.push_back(Hairline{.down = true, .length = 16}.view(c));
        cells.push_back(button(Icon::minus, Do::pic_out, "Zoom Out", "Ctrl+-"));
        cells.push_back(words(std::to_string(std::max(1, static_cast<int>(std::lround(k * 75)))) + "%", Do::pic_full, "Show it at its own size", 48));   // (100%: a point is 4/3 of a pixel)
        cells.push_back(button(Icon::plus, Do::pic_in, "Zoom In", "Ctrl+="));
        cells.push_back(Hairline{.down = true, .length = 16}.view(c));
        cells.push_back(button(Icon::maximize, Do::pic_fit, "Fit the Width", "Ctrl+0"));
        cells.push_back(button(Icon::eye, Do::pages_view, "How Pages Are Shown", ""));
        layers.push_back((h_list(std::move(cells), 3) | align(mayag::Align::center) | justify(mayag::Justify::center) | size(kBarW, kBarH) |
                          radius(corner(18)) | sheet::popup | absolute(std::round((pane.x - kBarW) / 2), std::round(pane.y - kBarH - 14)) |
                          role(mayag::a11y::Role::group) | label("Page")).build());
    }
    Node shown = (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) |
                  role(mayag::a11y::Role::group) | label("pages")).build();
    if (s->panel == PagesState::Panel::none) return shown;
    std::vector<Node> parts;
    parts.push_back(PagesPanel{.window = window, .look = l, .state = s, .at = PagesPanel::page(*s, *scroll)}.view(c));
    parts.push_back(Resizer{.target = target::PagesEdge{window}, .tip = "Drag to resize", .ground = face::bg_bar, .line = 1, .line_at = mayag::Justify::end}.view(c));
    parts.push_back(std::move(shown));
    return (h_list(std::move(parts)) | grow() | min_size(0, 0) | clip).build();
}

} // namespace eemacs::gui
