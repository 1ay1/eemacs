#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

using Rgb_ = mayag::Color<mayag::Srgb>;

[[nodiscard]] Rgb_ ink(const EmacsTheme& t, Syn s) noexcept {
    switch (s) {
        case Syn::keyword:  return t.fl_keyword;
        case Syn::type:     return t.fl_type;
        case Syn::function: return t.fl_function;
        case Syn::number:   return t.fl_number;
        case Syn::string:   return t.fl_string;
        case Syn::comment:  return t.fl_comment;
        case Syn::constant: return t.fl_constant;
        case Syn::op:       return t.fl_operator;
        case Syn::punct:    return t.fl_punctuation;
        case Syn::preproc:  return t.fl_preprocessor;
        case Syn::property: return t.fl_property;
        case Syn::builtin:  return t.fl_builtin;
        case Syn::heading:  return t.fl_heading;
        case Syn::text:     break;
    }
    return t.fg_default;
}

struct Bars {
    std::vector<mayag::DrawList::RectFill> bars;
    float w = 0, h = 0;
};

/// One node that draws `data`'s rectangles, however many there are.
[[nodiscard]] Node canvas_of(std::shared_ptr<Bars> data) {
    mayag::Style st;
    st.layout.width = mayag::px(data->w);
    st.layout.height = mayag::px(data->h);
    const mayag::CanvasFn paint = [](mayag::DrawList& dl, const mayag::Rect& f, const void* u) {
        const auto& d = *static_cast<const Bars*>(u);
        dl.fill_rects(d.bars, f.origin, {d.w > 0 ? f.width() / d.w : 1.0f, d.h > 0 ? f.height() / d.h : 1.0f});
    };
    return Node::make_canvas(paint, std::shared_ptr<const void>(std::move(data)), std::move(st));
}

} // namespace

double Minimap::first_line(int lines, double top, double rows, float height) noexcept {
    const double fit = height / kRow;
    if (lines <= fit) return 0;
    const double span = std::max(1.0, lines - rows);
    return std::clamp(top / span, 0.0, 1.0) * (lines - fit);
}

double Minimap::top_for(float y, int lines, double rows, float height) noexcept {
    const double fit = height / kRow, last = std::max(0.0, lines - rows);
    // the view's middle at y:  top + rows/2 = first_line(top) + y/kRow
    if (lines <= fit) return std::clamp(y / kRow - rows / 2, 0.0, last);
    if (fit - rows < 1) return std::clamp(static_cast<double>(y) / height, 0.0, 1.0) * last;
    return std::clamp((y / kRow - rows / 2) / (fit - rows), 0.0, 1.0) * last;
}

Node Minimap::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Text& t = *text;
    const Look& l = look;
    const int n = t.line_count();
    const float vh = std::max(1.0f, height_px);
    const double first = first_line(n, top, rows, vh);
    const int from = static_cast<int>(first), fit = static_cast<int>(vh / kRow) + 2, to = std::min(n, from + fit);
    const float shift = -static_cast<float>(first - from) * kRow;   // the map scrolls by the pixel too
    const int max_cols = static_cast<int>((kWidth - 10) / kCell);

    // the bars are built again only when a line among them changed
    mayag::MemoKey key;
    key.add(t.doc.id()).add(from).add(to).add(t.faces ? t.faces->tick : 0).add(tab).add(std::uint64_t{0x3141'7a90});
    for (const Rgb_ c : {l.theme->fg_default, l.theme->fl_keyword, l.theme->fl_string, l.theme->fl_comment, l.theme->fg_error})
        key.add(mayag::pack_rgba8(c));
    for (int li = from; li < to; ++li) {
        const auto st = t.stamp(li);
        key.add(st.id).add(st.version);
    }
    if (diagnostics)
        for (const auto& d : *diagnostics) key.add(d.range.beg.line).add(static_cast<int>(d.severity));
    if (changes)
        for (const auto& f : *changes) key.add(f.line).add(static_cast<int>(f.mark));
    const float canvas_h = static_cast<float>(fit) * kRow;
    Node bars = mayag::memo(key, [&] {
        auto data = std::make_shared<Bars>();
        data->w = kWidth;
        data->h = canvas_h;
        const EmacsTheme& th = *l.theme;
        const auto row_y = [&](int li) { return static_cast<float>(li - from) * kRow; };
        // changed lines down the left edge, problems as a wash across their row
        if (changes)
            for (const auto& f : *changes) {
                if (f.line < from || f.line >= to || f.mark == FringeMark::breakpoint) continue;
                const Rgb_ c = f.mark == FringeMark::added ? th.fg_success : f.mark == FringeMark::removed ? th.fg_error : th.fg_warning;
                data->bars.push_back({mayag::Rect{0, row_y(f.line), 2, kRow}, c.fade(0.8f)});
            }
        if (diagnostics)
            for (const auto& d : *diagnostics) {
                const int li = d.range.beg.line;
                if (li < from || li >= to || d.severity == Severity::note) continue;
                const Rgb_ c = d.severity == Severity::error ? th.fg_error : th.fg_warning;
                data->bars.push_back({mayag::Rect{4, row_y(li) - 0.5f, kWidth - 4, kRow}, c.fade(0.30f)});
            }
        for (int li = from; li < to; ++li) {
            const std::string_view s = t.line(li);
            if (s.empty()) continue;
            const float y = row_y(li);
            const auto spans = t.syntax(li);
            std::size_t si = 0, i = 0;
            int col = 0;
            // a bar a run of letters in one colour; what is past the map's edge is not drawn
            while (i < s.size() && col < max_cols) {
                const char ch = s[i];
                if (ch == ' ') { ++i; ++col; continue; }
                if (ch == '\t') { ++i; col += tab - col % tab; continue; }
                while (si < spans.size() && spans[si].end <= i) ++si;
                const bool in = si < spans.size() && spans[si].beg <= i;
                const std::size_t stop = std::min<std::size_t>(s.size(), in ? spans[si].end : si < spans.size() ? spans[si].beg : s.size());
                const Syn syn = in ? spans[si].syntax : Syn::text;
                const int c0 = col;
                while (i < stop && s[i] != ' ' && s[i] != '\t') {
                    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++col;   // a column a character, not a byte
                    ++i;
                }
                const int c1 = std::min(col, max_cols);
                if (c1 > c0)
                    data->bars.push_back({mayag::Rect{6 + static_cast<float>(c0) * kCell, y, static_cast<float>(c1 - c0) * kCell, kRow - 1},
                                          ink(th, syn).fade(syn == Syn::comment ? 0.45f : 0.62f)});
            }
        }
        return canvas_of(std::move(data));
    });

    std::vector<Node> layers;
    // what is selected: a wash under its rows
    if (sel_first >= 0 && sel_last >= from && sel_first < to) {
        const int a = std::max(sel_first, from), b = std::min(sel_last + 1, to);
        layers.push_back((box() | size(kWidth - 4, static_cast<float>(b - a) * kRow) | bg(face::region) |
                          absolute(4, static_cast<float>(a - first) * kRow)).build());
    }
    layers.push_back((h(node(std::move(bars))) | absolute(0, shift)).build());
    // every match of a search, over the bars (they change at each key of the
    // search; the bars under them do not, and stay as they were built)
    if (decorations && !decorations->empty()) {
        auto data = std::make_shared<Bars>();
        data->w = kWidth;
        data->h = canvas_h;
        const Rgb_ other = l.theme->fg_warning.fade(0.9f), here = l.theme->fg_accent;
        std::vector<eemacs::core::OverlayOnLine> on;
        for (int li = from; li < to; ++li) {
            decorations->on(li, on);
            for (const auto& o : on) {
                const bool at = o.kind == eemacs::core::OverlayKind::current_match;
                if (!at && o.kind != eemacs::core::OverlayKind::search) continue;
                // wide enough to see, wherever on the line it is
                const int c0 = std::clamp(o.beg, 0, max_cols - 4), c1 = std::clamp(o.end, c0 + 4, max_cols);
                data->bars.push_back({mayag::Rect{6 + static_cast<float>(c0) * kCell, static_cast<float>(li - from) * kRow - 0.5f,
                                                  static_cast<float>(c1 - c0) * kCell, kRow},
                                      at ? here : other});
            }
        }
        if (!data->bars.empty()) layers.push_back((h(node(canvas_of(std::move(data)))) | absolute(0, shift)).build());
    }
    if (point_line >= from && point_line < to)   // where the cursor is
        layers.push_back((box() | size(kWidth - 4, kRow - 1) | bg(face::fade(face::fg_accent, 0.55f)) |
                          absolute(4, static_cast<float>(point_line - first) * kRow)).build());
    // the part the window shows
    const float sy = static_cast<float>(top - first) * kRow;
    const float sh = std::max(8.0f, static_cast<float>(std::min<double>(rows, n)) * kRow);
    if (top > 0 || rows < n)   // (all of it: nothing to say)
        layers.push_back((box() | size(kWidth, sh) | bg(face::fade(face::fg_default, 0.07f)) |
                          group_hovered(bg(face::fade(face::fg_default, 0.12f))) | transition() | absolute(0, sy)).build());
    layers.push_back((box() | size(1, vh) | bg(face::fade(face::line_border, 0.7f)) | absolute(0, 0)).build());
    // (the rows past the bottom edge are the clip's to cut: the map itself is exactly its strip)
    return (h(h_list(std::move(layers)) | size(kWidth, vh)) | size(kWidth, vh) | clip | group() | cursor(mayag::CursorShape::arrow) |
            eemacs::gui::on(target::Minimap{window}) | role(mayag::a11y::Role::slider) | label("minimap"))
        .build();
}

} // namespace eemacs::gui
