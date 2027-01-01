#include <eemacs/gui/widgets/frame/window_tree/window/table/table.hpp>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

#include <mayag/render/painter.hpp>

#include <eemacs/core/display.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {

using mayag::Rect;
using mayag::Vec2;
using Ink = mayag::Color<mayag::Srgb>;
using eemacs::core::Sheet;

/// Everything's place, from the look and the pane alone: the painter and the
/// pointer read the same numbers.
struct Lay {
    float cell, size, row, head, foot, gutter, pad;
    Vec2  pane;

    Lay(const Look& l, Vec2 pane_, int rows) : pane(pane_) {
        size = std::floor(std::max(9.0f, l.code * 0.93f) * 2) / 2;
        cell = l.cell_w * size / std::max(1.0f, l.code);
        pad = std::round(cell);
        row = std::max(std::round(size * 1.75f), l.tree_row);
        head = row + 4;
        foot = row + 2;
        int digits = 1;
        for (int n = std::max(rows, 1); n >= 10; n /= 10) ++digits;
        gutter = std::round(static_cast<float>(std::max(digits, 2)) * cell + 2 * pad);
    }
    [[nodiscard]] float wide(const TableState& s, int c) const { return std::round(static_cast<float>(s.view.width(c)) * cell + 2 * pad); }
    [[nodiscard]] float body() const { return std::max(0.0f, pane.y - head - foot); }
    [[nodiscard]] float across() const { return std::max(0.0f, pane.x - gutter); }
    [[nodiscard]] double visible() const { return static_cast<double>(body() / row); }
    [[nodiscard]] double most_top(const TableState& s) const { return std::max(0.0, s.view.sheet()->rows() - visible() + 0.4); }
    [[nodiscard]] float total(const TableState& s) const {
        float w = 0;
        for (int c = 0; c < s.view.sheet()->columns(); ++c) w += wide(s, c);
        return w;
    }
    [[nodiscard]] float most_left(const TableState& s) const { return std::max(0.0f, total(s) + 24 - across()); }
};

struct Thumb { float at = 0, size = 0; };   // size 0: everything is in sight
constexpr float kBar = 8, kGrab = 14;

[[nodiscard]] Thumb down_thumb(const Lay& y, const TableState& s) {
    const double most = y.most_top(s), rows = s.view.sheet()->rows();
    if (most <= 0 || y.body() < 40) return {};
    const float h = std::max(28.0f, static_cast<float>(y.body() * y.visible() / (rows + 0.4)));
    return {y.head + static_cast<float>(s.top / most) * (y.body() - h), h};
}
[[nodiscard]] Thumb across_thumb(const Lay& y, const TableState& s) {
    const float most = y.most_left(s);
    if (most <= 0 || y.across() < 40) return {};
    const float w = std::max(28.0f, y.across() * y.across() / (most + y.across()));
    return {y.gutter + s.left / most * (y.across() - w), w};
}

void hold_in(const Lay& y, TableState& s) {
    s.top = std::clamp(s.top, 0.0, y.most_top(s));
    s.left = std::clamp(s.left, 0.0f, y.most_left(s));
}

[[nodiscard]] bool holds(std::string_view cell, std::string_view low) {   // whatever the case
    if (low.empty() || cell.size() < low.size()) return false;
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    for (std::size_t i = 0; i + low.size() <= cell.size(); ++i) {
        std::size_t k = 0;
        while (k < low.size() && lower(cell[i + k]) == low[k]) ++k;
        if (k == low.size()) return true;
    }
    return false;
}

struct Drawn {
    std::shared_ptr<TableState> s;
    Look l;
    Vec2 pane;
    bool active;
};

class Painter {
  public:
    Painter(mayag::DrawList& dl, const Rect& f, const Drawn& d) : dl_(dl), f_(f), d_(d), s_(*d.s), th_(*d.l.theme), y_(d.l, d.pane, d.s->view.sheet()->rows()) {
        z_ = d.pane.x > 0 ? f.width() / d.pane.x : 1;
    }

    void run() {
        const Sheet& t = *s_.view.sheet();
        const auto r = s_.view.chosen();
        const Ink line = th_.fg_default.fade(0.035f), soft = th_.fg_default.fade(0.010f), accent = th_.fg_accent;
        // the columns in sight
        struct Col { int c; float x, w; };
        std::vector<Col> cols;
        for (float x = y_.gutter - s_.left, c = 0; static_cast<int>(c) < t.columns() && x < y_.pane.x; ++c) {
            const float w = y_.wide(s_, static_cast<int>(c));
            if (x + w > y_.gutter) cols.push_back({static_cast<int>(c), x, w});
            x += w;
        }
        const float right = cols.empty() ? y_.gutter : std::min(y_.pane.x, cols.back().x + cols.back().w);
        const int first = static_cast<int>(s_.top), count = static_cast<int>(y_.visible()) + 2;
        const float shift = static_cast<float>(s_.top - first) * y_.row;
        const float end = y_.pane.y - y_.foot;

        dl_.push_clip(at(0, y_.head, y_.pane.x, std::max(0.0f, end - y_.head)));
        std::vector<std::string_view> cells;
        for (int k = 0; k < count; ++k) {
            const int row = first + k;
            if (row >= t.rows()) break;
            const float top = y_.head + static_cast<float>(k) * y_.row - shift;
            if (row % 2 == 1) dl_.fill_rect(at(0, top, right, y_.row), soft);
            const bool in = row >= r.top && row <= r.bottom;
            t.cells(s_.view.record(row), cells);
            dl_.push_clip(at(y_.gutter, y_.head, y_.pane.x - y_.gutter, std::max(0.0f, end - y_.head)));
            for (const Col& c : cols) {
                const std::string_view raw = static_cast<std::size_t>(c.c) < cells.size() ? cells[static_cast<std::size_t>(c.c)] : std::string_view{};
                if (in && c.c >= r.left && c.c <= r.right) dl_.fill_rect(at(c.x, top, c.w, y_.row), accent.fade(r.one() ? 0.10f : 0.16f));
                if (!s_.find.empty() && holds(raw, s_.find)) dl_.fill_rect(at(c.x + 2, top + 2, c.w - 4, y_.row - 4), th_.lazy_highlight, mayag::Corners{3 * z_});
                if (row == s_.view.row() && c.c == s_.view.col()) dl_.stroke_rect(at(c.x, top, c.w, y_.row), std::max(1.0f, std::round(1.5f * z_)), d_.active ? accent : th_.fg_dim);
                if (!raw.empty()) cell(raw, c.x, top, c.w, t.column(c.c).number);
            }
            dl_.pop_clip();
            const bool picked = in;
            text(std::to_string(s_.view.record(row) + 1), y_.gutter - y_.pad, top, y_.row, y_.gutter - y_.pad, true, picked ? th_.fg_default : th_.fg_faint);
        }
        for (const Col& c : cols) if (c.x + c.w > y_.gutter) dl_.fill_rect(at(c.x + c.w - 1, y_.head, 1, end - y_.head), line);
        dl_.pop_clip();

        // the names, over the rows
        dl_.fill_rect(at(0, 0, y_.pane.x, y_.head), th_.bg_popup);
        dl_.push_clip(at(y_.gutter, 0, y_.pane.x - y_.gutter, y_.head));
        for (const Col& c : cols) {
            const bool by = s_.view.sorted_by() == c.c;
            const float mark = by ? y_.cell * 2 : 0;
            const bool number = t.column(c.c).number;
            const Ink ink = c.c >= r.left && c.c <= r.right ? th_.fg_default : th_.fg_dim;
            text(t.column(c.c).name, number ? c.x + c.w - y_.pad - mark : c.x + y_.pad, 0, y_.head, c.w - 2 * y_.pad - mark, number, ink, mayag::FontWeight::semi_bold);
            if (by) arrow(c.x + c.w - y_.pad - y_.cell * 0.5f, y_.head / 2, s_.view.sorted_down());
            dl_.fill_rect(at(c.x + c.w - 1, 5, 1, y_.head - 10), th_.fg_default.fade(0.14f));
        }
        dl_.pop_clip();
        dl_.fill_rect(at(0, y_.head - 1, y_.pane.x, 1), th_.line_border);
        dl_.fill_rect(at(y_.gutter - 1, y_.head, 1, end - y_.head), line);

        foot(end);
        bars();
    }

  private:
    [[nodiscard]] Rect at(float x, float y, float w, float h) const {
        const float l = std::round(x * z_), t = std::round(y * z_);
        return Rect{Vec2{f_.origin.x + l, f_.origin.y + t}, Vec2{std::max(0.0f, std::round((x + w) * z_) - l), std::max(0.0f, std::round((y + h) * z_) - t)}};
    }
    /// `s` in a row `h` tall: from `x`, or ending there.
    void text(std::string_view s, float x, float y, float h, float most, bool to_right, const Ink& ink, mayag::FontWeight weight = mayag::FontWeight::regular) {
        if (s.empty() || most < y_.cell) return;
        const int room = static_cast<int>((most + 0.5f) / y_.cell);
        std::string cut;
        int w = eemacs::core::text_cells(s.substr(0, 2048));
        if (w > room) {   // what fits, and a sign that there is more
            std::size_t i = 0;
            int n = 0;
            while (i < s.size() && n < room - 1) {
                std::size_t k = i + 1;
                while (k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) ++k;
                n += eemacs::core::text_cells(s.substr(i, k - i));
                if (n > room - 1) break;
                i = k;
            }
            cut = std::string(s.substr(0, i)) + "\u2026";
            s = cut;
            w = eemacs::core::text_cells(s);
        }
        const float wide = static_cast<float>(w) * y_.cell;
        mayag::TextStyle st;
        st.size = y_.size;
        st.weight = weight;
        st.color = ink;
        st.line_height = 1.3f;
        st.overflow = mayag::TextOverflow::clip;
        st.family = mayag::FontFamily::mono;
        st.ligatures = false;
        st.cell_px = y_.cell;
        st.set = mayag::text_bits::all;
        mayag::render::canvas_text(dl_, s, Rect{Vec2{to_right ? x - wide : x, y + std::floor((h - y_.size * 1.3f) / 2)}, Vec2{wide + 2 * y_.cell, y_.size * 1.3f}}, st);
    }
    void cell(std::string_view raw, float x, float y, float w, bool number) {
        const bool odd = raw.front() == '"' || raw.front() == ' ' || raw.back() == ' ' || raw.back() == '\r' ||
                         std::ranges::any_of(raw.substr(0, 512), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
        std::string plain;
        std::string_view s = raw;
        if (odd) {
            plain = Sheet::plain(raw.substr(0, 4096));
            std::string shown;   // a line end in a cell shows as one
            for (const char c : plain) {
                if (c == '\n') shown += "\u21B5 ";
                else if (c != '\r') shown += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
            }
            plain = std::move(shown);
            s = plain;
        }
        text(s, number ? x + w - y_.pad : x + y_.pad, y, y_.row, w - 2 * y_.pad, number, th_.fg_default);
    }
    void arrow(float x, float y, bool down) {
        for (int i = 0; i < 4; ++i) {
            const float w = static_cast<float>(1 + 2 * i), row = y + static_cast<float>(down ? 2 - i : i - 2);
            dl_.fill_rect(at(x - w / 2, row, w, 1), th_.fg_accent);
        }
    }
    void foot(float top) {
        dl_.fill_rect(at(0, top, y_.pane.x, y_.foot), th_.bg_popup);
        dl_.fill_rect(at(0, top, y_.pane.x, 1), th_.line_border);
        const std::string sum = s_.view.summed();
        const float w = std::min(y_.pane.x - 2 * y_.pad, static_cast<float>(eemacs::core::text_cells(sum)) * y_.cell);
        const bool both = y_.pane.x - w - 5 * y_.pad > 12 * y_.cell;
        text(sum, both ? y_.pane.x - y_.pad : y_.pad, top, y_.foot, w, both, th_.fg_dim);
        if (both) text(s_.view.said(), y_.pad, top, y_.foot, y_.pane.x - w - 5 * y_.pad, false, th_.fg_default);
    }
    void bars() {
        const Ink ink = th_.fg_default.fade(0.22f), held = th_.fg_default.fade(0.42f);
        if (const Thumb v = down_thumb(y_, s_); v.size > 0)
            dl_.fill_rect(at(y_.pane.x - kBar - 2, v.at, kBar, v.size), s_.hold == TableState::Hold::down ? held : ink, mayag::Corners{kBar / 2 * z_});
        if (const Thumb h = across_thumb(y_, s_); h.size > 0)
            dl_.fill_rect(at(h.at, y_.pane.y - y_.foot - kBar - 2, h.size, kBar), s_.hold == TableState::Hold::across ? held : ink, mayag::Corners{kBar / 2 * z_});
    }

    mayag::DrawList&  dl_;
    const Rect&       f_;
    const Drawn&      d_;
    const TableState& s_;
    const EmacsTheme& th_;
    Lay               y_;
    float             z_ = 1;
};

} // namespace

Table::Hit Table::at(const TableState& s, const Look& l, Vec2 pane, Vec2 p) {
    using K = Hit::Kind;
    if (!s.view.sheet() || s.view.sheet()->columns() == 0) return {};
    const Lay y(l, pane, s.view.sheet()->rows());
    if (p.y >= y.pane.y - y.foot) return {};
    if (p.x > pane.x - kGrab && down_thumb(y, s).size > 0 && p.y > y.head) return {K::down, 0, 0};
    if (p.y > pane.y - y.foot - kGrab && across_thumb(y, s).size > 0 && p.x > y.gutter) return {K::across, 0, 0};
    Hit h{.kind = p.y < y.head ? K::name : K::cell, .row = static_cast<int>(s.top + static_cast<double>((p.y - y.head) / y.row)), .col = -1};
    if (h.kind == K::cell && h.row >= s.view.sheet()->rows()) return {};
    if (p.x < y.gutter) return h.kind == K::cell ? Hit{K::number, h.row, 0} : Hit{};
    float x = y.gutter - s.left;
    for (int c = 0; c < s.view.sheet()->columns(); ++c) {
        const float w = y.wide(s, c);
        if (h.kind == K::name && std::abs(p.x - (x + w)) <= 4) return {K::edge, 0, c};
        if (p.x < x + w) { h.col = c; return h; }
        x += w;
    }
    return {};
}

int Table::page(const Look& l, Vec2 pane) noexcept { return std::max(1, static_cast<int>(Lay(l, pane, 0).visible()) - 1); }

void Table::scroll_by(TableState& s, const Look& l, Vec2 pane, Vec2 delta) {
    if (!s.view.sheet()) return;
    const Lay y(l, pane, s.view.sheet()->rows());
    s.top -= static_cast<double>(delta.y / y.row);
    s.left -= delta.x;
    hold_in(y, s);
}

void Table::drag_thumb(TableState& s, const Look& l, Vec2 pane, bool down, float was, float by) {
    if (!s.view.sheet()) return;
    const Lay y(l, pane, s.view.sheet()->rows());
    if (down) {
        const float room = y.body() - down_thumb(y, s).size;
        if (room > 0) s.top = static_cast<double>(was) * y.most_top(s) + static_cast<double>(by / room) * y.most_top(s);
    } else {
        const float room = y.across() - across_thumb(y, s).size;
        if (room > 0) s.left = was * y.most_left(s) + by / room * y.most_left(s);
    }
    hold_in(y, s);
}

void Table::reveal(TableState& s, const Look& l, Vec2 pane) {
    if (!s.view.sheet() || pane.x <= 0) return;
    const Lay y(l, pane, s.view.sheet()->rows());
    const double row = s.view.row(), seen = std::max(1.0, std::floor(y.visible()));
    if (row < s.top) s.top = row;
    else if (row > s.top + seen - 1) s.top = row - s.top > seen * 2 ? row - seen / 2 : row - (y.visible() - 1.05);   // (far off: in the middle)
    float x = 0;
    for (int c = 0; c < s.view.col(); ++c) x += y.wide(s, c);
    const float w = std::min(y.wide(s, s.view.col()), y.across());
    s.left = std::clamp(s.left, x + w - y.across(), x);
    hold_in(y, s);
}

int Table::widened(const Look& l, float was, float by) noexcept {
    return std::max(3, static_cast<int>(std::lround(was + by / Lay(l, {}, 0).cell)));
}

Node Table::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Vec2 pane = scroll->viewport;
    std::vector<Node> layers;
    if (!state || !state->view.sheet())
        layers.push_back((h(text<"Reading\u2026"> | font(look.ui) | fg(face::fg_dim)) | size(mayag::pct(100), mayag::pct(100)) | center).build());
    else if (state->view.sheet()->columns() == 0)
        layers.push_back((h(text<"There is nothing in this file yet"> | font(look.ui) | fg(face::fg_dim)) | size(mayag::pct(100), mayag::pct(100)) | center).build());
    else if (pane.x > 0 && pane.y > 0) {
        if (state->view.take_reveal()) reveal(*state, look, pane);
        else scroll_by(*state, look, pane, {});   // (the pane may have grown past its end)
        mayag::Style st;
        st.layout.width = mayag::px(pane.x);
        st.layout.height = mayag::px(pane.y);
        const mayag::CanvasFn paint = [](mayag::DrawList& dl, const Rect& f, const void* u) { Painter(dl, f, *static_cast<const Drawn*>(u)).run(); };
        layers.push_back(Node::make_canvas(paint, std::shared_ptr<const void>(std::make_shared<Drawn>(state, look, pane, active)), std::move(st)));
    }
    if (layers.empty()) layers.push_back((box() | size(mayag::pct(100), mayag::pct(100))).build());   // (what holds nothing is never measured)
    (void)c;
    return (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) | on(target::TextArea{window}) |
            role(mayag::a11y::Role::group) | label("table") | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical)).build();
}

} // namespace eemacs::gui
