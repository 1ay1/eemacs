#include <eemacs/gui/widgets/frame/window_tree/window/pages_panel/pages_panel.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

namespace eemacs::gui {

using Panel = PagesState::Panel;

int PagesPanel::page(const PagesState& s, const mayag::ScrollState& scroll) noexcept {
    if (s.sizes.empty() || scroll.viewport.x <= 0) return 0;
    return Pages::seen(s, scroll.viewport, scroll.offset.y + scroll.viewport.y * 0.4f).first;
}

float PagesPanel::row_height(Panel p) noexcept { return p == Panel::thumbs ? kThumb + 34 : p == Panel::outline ? 28.0f : 48.0f; }

std::vector<int> PagesPanel::headings(const PagesState& s) {
    std::vector<int> out;
    int shut = 1 << 20;   // what is deeper than this is folded away
    for (std::size_t i = 0; i < s.outline.size(); ++i) {
        const auto& h = s.outline[i];
        if (h.depth > shut) continue;
        out.push_back(static_cast<int>(i));
        shut = h.open ? 1 << 20 : h.depth;
    }
    return out;
}

int PagesPanel::section(const PagesState& s, int at) noexcept {
    int out = -1, best = -1;
    for (std::size_t i = 0; i < s.outline.size(); ++i)   // (the first on this very page, or else the last before it)
        if (const int p = s.outline[i].page; p >= 0 && p <= at && p > best) best = p, out = static_cast<int>(i);
        else if (p == best && best >= 0 && best < at) out = static_cast<int>(i);
    return out;
}

namespace {
/// The headings that are chapters: a book whose outline is one title with all of it under that has them deeper.
[[nodiscard]] int chapter_depth(const PagesState& s) noexcept {
    for (int depth = 0; depth < 4; ++depth)
        if (std::ranges::count_if(s.outline, [&](const PageHeading& h) { return h.depth == depth && h.page >= 0; }) > 1) return depth;
    return 0;
}
[[nodiscard]] bool before(PagesState::Place a, PagesState::Place b) noexcept { return a.page != b.page ? a.page < b.page : a.y < b.y; }
} // namespace

int PagesPanel::chapter(const PagesState& s, PagesState::Place at) noexcept {
    const int depth = chapter_depth(s);
    int out = -1;
    for (std::size_t i = 0; i < s.outline.size(); ++i)
        if (const auto& h = s.outline[i]; h.depth <= depth && h.page >= 0 && !before(at, {h.page, h.y})) out = static_cast<int>(i);
    return out;
}

int PagesPanel::chapter_by(const PagesState& s, PagesState::Place at, int by) noexcept {
    const int depth = chapter_depth(s), is = chapter(s, at);
    if (by < 0 && is >= 0) {   // (well into it: to where it begins)
        const auto& h = s.outline[static_cast<std::size_t>(is)];
        if (at.page > h.page || at.y > h.y + s.sizes[static_cast<std::size_t>(std::clamp(h.page, 0, static_cast<int>(s.sizes.size()) - 1))].y * 0.6f) return is;
    }
    for (int i = is + (by < 0 ? -1 : 1); i >= 0 && i < static_cast<int>(s.outline.size()); i += by < 0 ? -1 : 1)
        if (const auto& h = s.outline[static_cast<std::size_t>(i)]; h.depth <= depth && h.page >= 0) return i;
    return -1;
}

std::vector<std::pair<int, int>> PagesPanel::marks(const PagesState& s) {
    std::vector<std::pair<int, int>> out;
    for (const auto& [page, all] : s.marks)
        for (std::size_t i = 0; i < all.size() && i < 4096; ++i) out.emplace_back(page, static_cast<int>(i));
    return out;
}

int PagesPanel::rows(const PagesState& s) {
    switch (s.panel) {
        case Panel::outline: return static_cast<int>(headings(s).size());
        case Panel::thumbs: return static_cast<int>(s.sizes.size());
        case Panel::marks: return static_cast<int>(marks(s).size());
        case Panel::finds: return static_cast<int>(s.finds.size());
        case Panel::about: return static_cast<int>(s.about.size());
        case Panel::none: break;
    }
    return 0;
}

std::pair<int, int> PagesPanel::seen(const PagesState& s, float tall) {
    const float high = row_height(s.panel);
    const int first = std::max(0, static_cast<int>(s.panel_scroll->offset.y / high)), last = static_cast<int>((s.panel_scroll->offset.y + tall) / high);
    return {first, std::min(last, rows(s) - 1)};
}

void PagesPanel::follow(PagesState& s, int at) {
    int row = -1;
    if (s.panel == Panel::thumbs) row = at;
    else if (s.panel == Panel::outline) {
        const auto all = headings(s);
        row = static_cast<int>(std::ranges::upper_bound(all, section(s, at)) - all.begin()) - 1;   // (its own, or the one it is folded under)
    }
    if (row < 0 || row == s.panel_at || s.panel_scroll->viewport.y <= 0) return;
    s.panel_at = row;
    const float high = row_height(s.panel), y = static_cast<float>(row) * high, tall = s.panel_scroll->viewport.y;
    auto& offset = s.panel_scroll->offset.y;
    if (y < offset) offset = std::max(0.0f, y - high / 2);
    else if (y + high > offset + tall) offset = y + high * 1.5f - tall;
}

mayag::Vec2 PagesPanel::thumb(const PagesState& s, int page) noexcept {
    const mayag::Vec2 z = s.shown(page);
    const float k = kThumb / std::max({z.x, z.y, 1.0f});
    return {std::max(1.0f, std::round(z.x * k)), std::max(1.0f, std::round(z.y * k))};
}

Node PagesPanel::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const auto& s = *state;
    const float wide = s.panel_w, high = row_height(s.panel), tall = s.panel_scroll->viewport.y > 0 ? s.panel_scroll->viewport.y : 600;

    std::vector<Node> tabs;
    const auto tab = [&](Icon i, Do what, Panel p, std::string_view tip) {
        tabs.push_back(IconButton{.icon = i, .box = {30, 26}, .ink = s.panel == p ? face::fg_accent : face::fg_dim, .target = target::PaneAct{window, what}, .tip = std::string(tip)}.view(c));
    };
    tab(Icon::list_tree, Do::pages_outline, Panel::outline, "Contents");
    tab(Icon::files, Do::pages_thumbs, Panel::thumbs, "Pages");
    tab(Icon::pencil, Do::pages_marks, Panel::marks, "Marks and Notes");
    tab(Icon::search, Do::pages_finds, Panel::finds, "What Was Found");
    tab(Icon::info, Do::pages_about, Panel::about, "About This PDF");
    std::vector<Node> parts;
    parts.push_back((h_list(std::move(tabs), 2) | align(mayag::Align::center) | height(36) | pad(0, 8)).build());

    const int count = rows(s);
    std::vector<Node> list;
    const auto put = [&](int row, std::uint32_t index, bool chosen, std::string says, std::vector<Node> cells, float left) {
        Node r = ListRow{.look = l, .target = target::PagesRow{window, index}, .height = high - 1, .pad_l = left, .width = wide - 12, .selected = chosen, .label = std::move(says)}.view(c, std::move(cells));
        list.push_back((v(node(std::move(r))) | absolute(6, static_cast<float>(row) * high)).build());
    };
    const auto line = [&](std::string says, mayag::var::Token ink, float w) {
        return (h(text_owned(std::move(says)) | font(l.ui_small) | fg(ink) | ellipsis | shrink() | min_size(0, 0)) | width(std::max(10.0f, w)) | clip).build();
    };
    const auto [first, last] = seen(s, tall);
    if (s.panel == Panel::outline) {
        const auto all = headings(s);
        const int is = static_cast<int>(std::ranges::upper_bound(all, section(s, at)) - all.begin()) - 1;
        for (int row = first; row <= last; ++row) {
            const int i = all[static_cast<std::size_t>(row)];
            const auto& h = s.outline[static_cast<std::size_t>(i)];
            const bool folds = static_cast<std::size_t>(i) + 1 < s.outline.size() && s.outline[static_cast<std::size_t>(i) + 1].depth > h.depth;
            const float in = 4 + 12 * static_cast<float>(std::min(h.depth, 8));
            const std::string number = h.page >= 0 ? s.label(h.page) : std::string();
            std::vector<Node> cells;
            if (folds) cells.push_back(IconButton{.icon = h.open ? Icon::chevron_down : Icon::chevron_right, .glyph = 12, .box = {18, 20}, .target = target::PagesFold{window, static_cast<std::uint32_t>(i)}, .tip = h.open ? "Fold" : "Unfold"}.view(c));
            else cells.push_back((box() | size(18, 20)).build());
            const float left = wide - 12 - in - 18 - 8 - 12, num = 8 + 7 * static_cast<float>(number.size());
            cells.push_back(line(h.title, row == is ? face::fg_default : face::fg_dim, left - num));
            cells.push_back(line(number, face::fg_faint, num));
            put(row, static_cast<std::uint32_t>(i), row == is, h.title, std::move(cells), in);
        }
    } else if (s.panel == Panel::thumbs) {
        for (int i = first; i <= last; ++i) {
            const mayag::Vec2 z = thumb(s, i);
            std::vector<Node> sheet;
            if (const auto t = s.thumbs.find(i); t != s.thumbs.end() && t->second.handle != 0 && t->second.look == s.look()) sheet.push_back((image(t->second.handle) | size(z.x, z.y)).build());
            const auto paper = s.dark ? mayag::Color<mayag::Srgb>{0.1f, 0.1f, 0.1f, 1} : mayag::Color<mayag::Srgb>{1, 1, 1, 1};
            std::vector<Node> cells;
            Node picture = (mayag::dsl::z(std::move(sheet)) | size(z.x, z.y) | bg(paper) | border(1, i == at ? face::fg_accent : face::line_border)).build();
            Node number = (h(text_owned(s.label(i)) | font(l.ui_small) | fg(i == at ? face::fg_default : face::fg_dim)) | center | height(18)).build();
            cells.push_back((v(node(std::move(picture)), node(std::move(number))) | width(wide - 32) | align(mayag::Align::center) | justify(mayag::Justify::center)).build());
            put(i, static_cast<std::uint32_t>(i), i == at, "Page " + s.label(i), std::move(cells), 10);
        }
    } else if (s.panel == Panel::marks) {
        const auto all = marks(s);
        for (int row = first; row <= last; ++row) {
            const auto [page, i] = all[static_cast<std::size_t>(row)];
            const auto& k = s.marks.at(page)[static_cast<std::size_t>(i)];
            const std::string kind = k.kind == 9 ? "Highlight" : k.kind == 10 ? "Underline" : k.kind == 12 ? "Strikeout" : k.kind == 1 ? "Note" : "Mark";
            const auto part = [&](unsigned by) { return static_cast<float>(k.ink >> by & 255u) / 255.0f; };
            std::vector<Node> cells;
            cells.push_back((box() | size(8, 8) | radius(4) | bg(mayag::Color<mayag::Srgb>{part(16), part(8), part(0), 1})).build());
            Node says = line(k.note.empty() ? kind : k.note, face::fg_default, wide - 56);
            Node where = line((k.note.empty() ? std::string() : kind + ", ") + "page " + s.label(page) + (k.by.empty() ? "" : ", " + k.by), face::fg_faint, wide - 56);
            cells.push_back((v(node(std::move(says)), node(std::move(where))) | gap(2)).build());
            put(row, Pages::link(page, i), false, kind, std::move(cells), 10);
        }
    } else if (s.panel == Panel::about) {   // a click copies a line, or saves what is attached
        for (int i = first; i <= last; ++i) {
            const auto& [name, value] = s.about[static_cast<std::size_t>(i)];
            Node says = line(value, face::fg_default, wide - 40), of = line(name.empty() ? "Attached: click to save it" : name, face::fg_faint, wide - 40);
            std::vector<Node> cells;
            cells.push_back((v(node(name.empty() ? std::move(says) : std::move(of)), node(name.empty() ? std::move(of) : std::move(says))) | gap(2)).build());
            put(i, static_cast<std::uint32_t>(i), false, value, std::move(cells), 10);
        }
    } else {
        for (int i = first; i <= last; ++i) {
            const auto& f = s.finds[static_cast<std::size_t>(i)];
            const bool is = s.found && s.found->first == f.page && s.found->second == f.nth;
            Node says = line(f.says, face::fg_default, wide - 40), where = line("page " + s.label(f.page), face::fg_faint, wide - 40);
            std::vector<Node> cells;
            cells.push_back((v(node(std::move(says)), node(std::move(where))) | gap(2)).build());
            put(i, static_cast<std::uint32_t>(i), is, f.says, std::move(cells), 10);
        }
    }
    if (s.panel == Panel::finds && !s.finds_for.empty()) parts.push_back((h(text_owned(std::to_string(count) + (count >= 2000 ? " or more" : "") + " found") | font(l.ui_small) | fg(face::fg_dim)) | pad(0, 14, 6, 14)).build());
    if (count == 0) {
        const std::string none = s.panel == Panel::outline ? "This document has no contents list." : s.panel == Panel::marks ? "Nothing is marked in this document." : s.panel == Panel::about ? "Looking\u2026" : s.finds_for.empty() ? "Search with Ctrl+F: what is found is listed here." : "Try another word.";
        list.push_back((h(text_owned(none) | font(l.ui_small) | fg(face::fg_faint) | wrap_text | width(wide - 28)) | absolute(14, 6)).build());
    }
    Node all = (z(std::move(list)) | size(wide - 1, std::max(40.0f, static_cast<float>(count) * high + 8))).build();
    parts.push_back((v(node(std::move(all))) | mayag::dsl::scroll(*s.panel_scroll, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip | on(target::PagesGround{window})).build());
    return (v_list(std::move(parts)) | width(wide) | min_size(wide, 0) | bg(face::bg_bar) | role(mayag::a11y::Role::list) | label("Side Panel")).build();
}

} // namespace eemacs::gui
