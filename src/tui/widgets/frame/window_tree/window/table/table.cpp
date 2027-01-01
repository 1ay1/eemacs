#include <eemacs/tui/widgets/frame/window_tree/window/table/table.hpp>

#include <algorithm>
#include <string_view>
#include <vector>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

namespace eemacs::tui {

namespace {

constexpr int kGap = 2;   // between two columns

/// `s` in `w` cells, cut with an ellipsis or filled out.
[[nodiscard]] std::string fitted(std::string_view s, int w, bool to_right) {
    int n = maya::string_width(s);
    std::string out;
    if (n > w) {
        std::size_t i = 0;
        int at = 0;
        while (i < s.size()) {
            std::size_t k = i + 1;
            while (k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) ++k;
            const int cell = maya::string_width(s.substr(i, k - i));
            if (at + cell > w - 1) break;
            at += cell;
            i = k;
        }
        out = std::string(s.substr(0, i)) + "\u2026";
        n = at + 1;
    } else out = s;
    const std::string fill(static_cast<std::size_t>(std::max(0, w - n)), ' ');
    return to_right ? fill + out : out + fill;
}

[[nodiscard]] std::string shown(std::string_view raw) {
    std::string out;
    for (const char c : eemacs::core::Sheet::plain(raw.substr(0, 4096))) {
        if (c == '\n') out += "\u21B5 ";
        else if (c != '\r') out += static_cast<unsigned char>(c) < 0x20 || c == 0x7F ? ' ' : c;
    }
    return out;
}
[[nodiscard]] bool holds(std::string_view cell, std::string_view low) {
    const auto same = [](char a, char b) { return (a >= 'A' && a <= 'Z' ? static_cast<char>(a + 32) : a) == b; };
    return !low.empty() && !std::ranges::search(cell, low, same).empty();
}

} // namespace

int TableState::gutter() const noexcept {
    int digits = 1;
    for (int n = view.sheet() ? view.sheet()->rows() : 0; n >= 10; n /= 10) ++digits;
    return std::max(2, digits) + 2;
}
void TableState::scroll_to(int row) noexcept { top_ = view.sheet() ? std::clamp(row, 0, std::max(0, view.sheet()->rows() - height_)) : 0; }
void TableState::scroll_by(int rows) noexcept { scroll_to(top_ + rows); }
void TableState::across(int columns) noexcept { first_ = view.sheet() ? std::clamp(first_ + columns, 0, std::max(0, view.sheet()->columns() - 1)) : 0; }

void TableState::room(int width, int height) noexcept {
    width_ = width;
    height_ = std::max(1, height);
    if (!view.sheet()) return;
    if (view.take_reveal()) {
        if (view.row() < top_) top_ = view.row();
        else if (view.row() >= top_ + height_) top_ = view.row() - top_ > 2 * height_ ? view.row() - height_ / 2 : view.row() - height_ + 1;
        if (view.col() < first_) first_ = view.col();
        else {   // whole, if there is room
            int need = gutter();
            for (int c = first_; c <= view.col(); ++c) need += view.width(c) + kGap;
            while (need > width_ && first_ < view.col()) need -= view.width(first_++) + kGap;
        }
    }
    scroll_to(top_);
    across(0);
}

TableState::Hit TableState::at(Cell c) const noexcept {
    using K = Hit::Kind;
    if (!view.sheet() || view.sheet()->columns() == 0 || c.y > height_) return {};
    const K kind = c.y == 0 ? K::name : K::cell;
    const int row = top_ + c.y - 1;
    if (kind == K::cell && row >= view.sheet()->rows()) return {};
    int x = gutter();
    if (c.x < x) return kind == K::cell ? Hit{K::number, row, 0} : Hit{};
    for (int col = first_; col < view.sheet()->columns(); ++col) {
        x += view.width(col) + kGap;
        if (c.x < x) return {kind, row, col};
    }
    return {};
}

Element Table::view() const {
    return sized([self = *this](int w, int h) { return self.render(w, h); });
}

Element Table::render(int w, int h) const {
    using namespace maya::dsl;
    const int tw = std::max(1, w - 1);
    std::vector<Element> lines;
    const auto* t = state->view.sheet();
    if (!t || t->columns() == 0) {
        Runs r;
        r.pad(2).add(t ? "There is nothing in this file yet" : "Reading\u2026", Face::shadow).pad_to(tw);
        lines.push_back(std::move(r).element());
        while (static_cast<int>(lines.size()) < h) lines.push_back(Runs{}.pad(tw).element());
        return (v(std::move(lines)) | width(tw) | region(target::TextArea{window})).build();
    }
    state->room(tw, h - 2);
    const auto& v_ = state->view;
    const int gutter = state->gutter();
    struct Col { int c, w; };
    std::vector<Col> cols;
    for (int c = state->first_, x = gutter; c < t->columns() && x < tw; ++c) {
        const int wide = std::min(v_.width(c), tw - x);
        cols.push_back({c, wide});
        x += wide + kGap;
    }
    const auto r = v_.chosen();
    {
        Runs row(style(Face::header_line));
        row.pad(gutter);
        for (const Col& c : cols) {
            const auto& of = t->column(c.c);
            const bool by = v_.sorted_by() == c.c;
            const std::string arrow = by ? v_.sorted_down() ? " \u25BE" : " \u25B4" : "";
            row.add(fitted(of.name, c.w - (by ? 2 : 0), of.number), c.c >= r.left && c.c <= r.right ? Face::strong : Face::shadow).add(arrow, Face::strong).pad(kGap);
        }
        row.pad_to(tw);
        lines.push_back(std::move(row).element());
    }
    std::vector<std::string_view> cells;
    for (int k = 0; k < h - 2; ++k) {
        const int at = state->top_ + k;
        if (at >= t->rows()) { lines.push_back(Runs{}.pad(tw).element()); continue; }
        const bool in = at >= r.top && at <= r.bottom;
        Runs row(in && r.one() ? style(Face::hl_line) : maya::Style{});
        const std::string n = std::to_string(v_.record(at) + 1);
        row.pad(gutter - 2 - static_cast<int>(n.size())).add(n, in ? Face::line_number_current : Face::line_number).pad(2);
        t->cells(v_.record(at), cells);
        for (const Col& c : cols) {
            const std::string_view raw = static_cast<std::size_t>(c.c) < cells.size() ? cells[static_cast<std::size_t>(c.c)] : std::string_view{};
            const bool chosen = in && c.c >= r.left && c.c <= r.right;
            row.add(fitted(shown(raw), c.w, t->column(c.c).number), chosen ? Face::region : holds(raw, state->find) ? Face::lazy_highlight : Face::default_);
            row.pad(kGap, chosen && c.c < r.right ? Face::region : Face::default_);
        }
        row.pad_to(tw);
        lines.push_back(std::move(row).element());
    }
    {
        const std::string sum = v_.summed();
        const int sum_w = maya::string_width(sum);
        Runs row(style(Face::header_line));
        row.pad(1);
        if (const int left = tw - sum_w - 6; left >= 12) row.add(fitted(v_.said(), left, false)).pad(3);
        row.add(fitted(sum, std::max(1, tw - row.width() - 1), true), Face::shadow).pad_to(tw);
        lines.push_back(std::move(row).element());
    }
    Element page = (v(std::move(lines)) | width(tw) | region(target::TextArea{window})).build();
    return maya::dsl::h(std::move(page), ScrollBar{.window = window, .total = t->rows(), .top = state->top_, .rows = h, .ix = ix}).build();
}

} // namespace eemacs::tui
