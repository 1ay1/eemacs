#include <eemacs/gui/widgets/frame/window_tree/window/find_page/find_page.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/button/button.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>
#include <eemacs/gui/widgets/controls/toggle_chip/toggle_chip.hpp>

namespace eemacs::gui {

namespace {
using Row = eemacs::core::Snapshot::FindPage::Row;
using Rgb_ = mayag::Color<mayag::Srgb>;

/// A match's line: the match marked, and beside it what would replace it.
[[nodiscard]] Node line_of(const Ctx&, const Look& l, const Row& r, const std::string* with, bool selected) {
    using namespace mayag::dsl;
    std::vector<Node> runs;
    const auto plain = [&](std::string_view s) {
        if (!s.empty())
            runs.push_back((text_owned(std::string(s)) | font(l.code - 1) | monospace | fg(selected ? face::fg_default : face::fg_dim)).build());
    };
    int at = 0;
    const int n = col_count(r.text);
    const auto slice = [&](int a, int b) {
        const auto x = byte_of_col(r.text, a), y = byte_of_col(r.text, b);
        return std::string_view(r.text).substr(x, y - x);
    };
    for (const auto& [b0, e0] : r.spans) {
        const int b = std::clamp(b0, at, n), e = std::clamp(e0, b, n);
        plain(slice(at, b));
        auto hit = text_owned(std::string(slice(b, e))) | font(l.code - 1) | monospace;
        if (with) {
            runs.push_back((h(std::move(hit) | strikethrough | fg(face::fg_error)) | radius(corner(3)) | bg(face::fade(face::fg_error, 0.14f))).build());
            if (!with->empty())
                runs.push_back((h(text_owned(*with) | font(l.code - 1) | monospace | fg(face::fg_success)) | radius(corner(3)) |
                                bg(face::fade(face::fg_success, 0.16f))).build());
        } else
            runs.push_back((h(std::move(hit) | fg(face::fg_default)) | radius(corner(3)) | bg(face::lazy_highlight)).build());
        at = e;
    }
    plain(slice(at, n));
    return (h_list(std::move(runs), 0) | grow() | min_size(0, 0) | clip).build();
}
} // namespace

Node FindPage::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const auto& s = *state;
    const auto act = [](Do what, int arg) { return target::Act{what, static_cast<std::uint16_t>(arg)}; };

    // ── what is looked for ──────────────────────────────────────────────
    const auto field = [&](const std::string& text, std::string_view hint, int which, bool bad) {
        const bool on_ = active && s.field == which;
        return (h(node(InputLine{.look = l, .text = text, .placeholder = std::string(hint), .cursor = on_ ? s.at : -1,
                                 .mark = on_ && s.all ? (s.at == 0 ? col_count(text) : 0) : -1, .focused = on_, .height = 28,
                                 .ink = bad ? face::fg_error : face::fg_default}.view(c))) |
                grow() | min_size(0, 0) | height(28) | pad(0, 9) | radius(corner(6)) | clip | bg(face::fade(face::fg_default, 0.05f)) |
                border(1, on_ ? face::fg_accent : face::line_border) | transition() |
                mayag::dsl::cursor(mayag::CursorShape::text) | on(act(Do::find_field, which)))
            .build();
    };
    const auto toggle = [&](std::string_view f, bool on_, std::string_view tip, std::string_view keys, int what) {
        return ToggleChip{.look = l, .face = std::string(f), .on = on_, .target = act(Do::find_toggle, what), .tip = std::string(tip),
                          .keys = std::string(keys)}.view(c);
    };
    const bool none = s.note == "No results" || s.note.starts_with("That pattern");
    const auto gap_box = [] { using namespace mayag::dsl; return (box() | size(24, 1)).build(); };
    std::vector<Node> head;
    head.push_back((h(node(IconButton{.icon = s.replacing ? Icon::chevron_down : Icon::chevron_right,
                                      .target = act(Do::find_toggle, 3), .tip = s.replacing ? "Hide Replace" : "Replace", .keys = "Ctrl+H"}.view(c)),
                      node(field(s.query, "Find in every file", 0, none && !s.query.empty())),
                      h(node(toggle("Aa", s.match_case, "Match case", "Alt+C", 0)), node(toggle("W", s.whole_word, "Whole words", "Alt+W", 1)),
                        node(toggle(".*", s.regexp, "Regular expression", "Alt+R", 2))) | gap(2))
                    | gap(8) | align(mayag::Align::center)).build());
    if (s.replacing)
        head.push_back((h(node(gap_box()), node(field(s.replace, "Replace with", 1, false)),
                          node(Button{.look = l, .text = "Replace All", .target = act(Do::find_replace, 0xFFFF),
                                      .enabled = s.rows && !s.rows->empty(), .height = 28, .tip = "Replace every match listed",
                                      .keys = "Ctrl+Alt+Enter"}.view(c)))
                        | gap(8) | align(mayag::Align::center)).build());
    {
        std::vector<Node> cells;
        cells.push_back(gap_box());
        cells.push_back(field(s.files, "Which files: *.cpp, src/, !test", 2, false));
        if (!s.scope.empty())   // one folder of the project: said, and a click looks everywhere again
            cells.push_back((h(node(icon(c, Icon::folder, 12, Rgb_(face::fg_accent))), text_owned("in " + s.scope) | font(l.ui_small) | fg(face::fg_default),
                               node(icon(c, Icon::close, 11, Rgb_(face::fg_dim))))
                             | gap(6) | align(mayag::Align::center) | height(28) | pad(0, 10) | radius(corner(6)) |
                             bg(face::fade(face::fg_accent, 0.14f)) | hovered(bg(face::fade(face::fg_accent, 0.24f))) | pointer_cursor |
                             on(act(Do::find_toggle, 4)) | tooltip("Look in the whole project")).build());
        head.push_back((h_list(std::move(cells), 8) | align(mayag::Align::center)).build());
    }
    head.push_back((h(node(gap_box()), text_owned(s.note.empty() ? std::string("Type to search. The arrows pick a match, Enter opens it.") : s.note) |
                                           font(l.ui_small) | fg(none ? face::fg_error : face::fg_faint) | ellipsis | shrink() | min_size(0, 0))
                    | gap(8) | height(16) | align(mayag::Align::center)).build());

    // ── what was found ──────────────────────────────────────────────────
    static const std::vector<Row> kNone;
    const auto& rows = s.rows ? *s.rows : kNone;
    const int n = static_cast<int>(rows.size());
    const float top = scroll ? scroll->offset.y : 0, seen = scroll && scroll->viewport.y > 0 ? scroll->viewport.y : c.size.y;
    const int first = std::clamp(static_cast<int>(top / kRow) - 12, 0, n), last = std::clamp(static_cast<int>((top + seen) / kRow) + 14, first, n);
    const bool preview = s.replacing && !s.regexp;
    std::vector<Node> list;
    if (first > 0) list.push_back((box() | size(1, static_cast<float>(first) * kRow)).build());
    for (int i = first; i < last; ++i) {
        const Row& r = rows[static_cast<std::size_t>(i)];
        const bool sel = i == s.selected;
        std::vector<Node> cells;
        if (r.file) {
            const auto slash = r.text.rfind('/');
            const std::string name = slash == std::string::npos ? r.text : r.text.substr(slash + 1);
            const std::string dir = slash == std::string::npos ? std::string() : r.text.substr(0, slash);
            cells.push_back(icon(c, r.closed ? Icon::chevron_right : Icon::chevron_down, 12, Rgb_(face::fg_faint)));
            cells.push_back(file_icon(c.theme, name, 13).build());
            cells.push_back((text_owned(name) | font(l.ui) | semibold | fg(face::fg_default)).build());
            cells.push_back((text_owned(dir) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink() | min_size(0, 0)).build());
            cells.push_back(spacer().build());
            if (s.replacing)
                cells.push_back(IconButton{.icon = Icon::replace, .glyph = 13, .box = {22, 22}, .target = act(Do::find_replace, i),
                                           .tip = "Replace in this file", .rest = sel ? 1.0f : 0.0f, .named = false}.view(c));
            cells.push_back((h(text_owned(r.detail) | font(l.ui_small - 0.5f) | fg(face::fg_dim)) | pad(1, 7) | radius(corner(7)) |
                             bg(face::fade(face::fg_default, 0.08f))).build());
        } else {
            cells.push_back((text_owned(r.detail) | font(l.ui_small) | monospace | fg(face::fg_faint) | width(44) |
                             text_align(mayag::TextAlign::right)).build());
            cells.push_back(line_of(c, l, r, preview ? &s.replace : nullptr, sel));
        }
        list.push_back(ListRow{.look = l, .target = act(Do::find_row, i), .height = kRow, .gap = r.file ? 7.0f : 14.0f, .pad_l = 8, .pad_r = 10,
                               .selected = sel, .label = r.text}.view(c, std::move(cells)));
    }
    if (last < n) list.push_back((box() | size(1, static_cast<float>(n - last) * kRow)).build());

    Node found = (v(v_list(std::move(list), 0) | pad(0, 14, 24, 14)) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() |
                  min_size(0, 0) | clip | on(target::TextArea{window})).build();
    return (v(v_list(std::move(head), 8) | pad(16, 20, 10, 14) | width(pct(100)) | max_size(980, 400), node(Hairline{}.view(c)), node(std::move(found)))
            | grow() | min_size(0, 0) | bg(active ? face::bg_window : face::bg_window_dim) | role(mayag::a11y::Role::group) |
            label("Find in Project"))
        .build();
}

} // namespace eemacs::gui
