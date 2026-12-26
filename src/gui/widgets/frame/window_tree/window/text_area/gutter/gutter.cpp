#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/gutter.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sticky/sticky.hpp>

namespace eemacs::gui {

namespace {

constexpr float kBarX = 3, kDotX = 9, kNumX = 18, kTrail = 14;

[[nodiscard]] int digits(int n) noexcept {
    int d = 1;
    while (n >= 10) { n /= 10; ++d; }
    return d;
}

[[nodiscard]] mayag::var::Token severity_token(Severity s) noexcept {
    switch (s) {
        case Severity::error:   return face::fg_error;
        case Severity::warning: return face::fg_warning;
        case Severity::note:    return face::fg_info;
    }
    return face::fg_info;
}

} // namespace

/// One Lisp margin / fringe mark as a node, `w` wide and `h` tall: margin
/// text in its face; a fringe bitmap by its name (Emacs's standard ones:
/// bars and rectangles as a bar, exclamation and question marks as the
/// glyph, arrows as a chevron, anything else a small square).
Node mark_node(const eemacs::core::WindowView::Mark& mk, const eemacs::core::FaceSet* faces, const Look& l, float w, float ht) {
    using namespace mayag::dsl;
    const eemacs::core::FaceStyle* fs = faces && mk.face < faces->styles.size() && mk.face ? &faces->styles[mk.face] : nullptr;
    const auto colour = [&](auto node_) {
        if (fs && fs->has_fg)
            return std::move(node_) | fg(mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8),
                                                      static_cast<std::uint8_t>(fs->fg)));
        return std::move(node_) | fg(face::fg_dim);
    };
    const auto tint = [&]() -> mayag::Color<mayag::Srgb> {
        if (fs && fs->has_fg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8), static_cast<std::uint8_t>(fs->fg));
        if (fs && fs->has_bg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->bg >> 16), static_cast<std::uint8_t>(fs->bg >> 8), static_cast<std::uint8_t>(fs->bg));
        return mayag::rgb<0x888888>;
    };
    std::string glyph = mk.text;
    if (mk.fringe) {
        const std::string& b = mk.text;
        const auto has = [&](std::string_view x) { return b.find(x) != std::string::npos; };
        if (has("bar") || has("rectangle") || has("line")) {
            const float bw = has("filled-rectangle") ? 5.0f : 3.0f;
            return (h(box() | size(bw, ht) | radius(1.5f) | bg(tint())) | size(w, ht) | justify(mayag::Justify::center)).build();
        }
        glyph = has("double-exclamation") ? "\u203c" : has("exclamation") ? "!" : has("question") ? "?"
              : has("arrow") || has("triangle") ? "\u203a" : "";
        if (glyph.empty())
            return (h(box() | size(5, 5) | radius(1) | bg(tint())) | size(w, ht) | align(mayag::Align::center) |
                    justify(mayag::Justify::center)).build();
    }
    auto t = colour(text_owned(std::move(glyph)) | font(l.code * 0.9f) | monospace | no_ligatures | semibold | clip_text);
    return (h(std::move(t).build()) | size(w, ht) | align(mayag::Align::center) | justify(mayag::Justify::center)).build();
}

float Gutter::px_width() const noexcept {
    const int d = numbers == LineNumbers::off ? 0 : std::max(3, digits(std::max(1, total_lines)));
    // whole pixels: the text beside it then starts on one, and its hairlines can sit on the grid
    return std::ceil(kNumX + static_cast<float>(d) * look.cell_w + kTrail);
}

Node Gutter::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float gw = px_width();
    const float numw = gw - kNumX - kTrail;
    const auto row_y = [&](int line) {
        const int hid = display ? display->hidden_in(first, line) - display->extra_in(first, line) : 0;
        return static_cast<float>(line - first - hid) * l.line_h - frac;
    };

    std::vector<FringeAt> near;   // of a file's marks, those on screen
    for (const auto& f : fringe)
        if (f.line >= first && f.line < last) near.push_back(f);
    std::vector<Node> layers;
    for (int li = first; li < last && li < total_lines; ++li) {
        if (display && display->hidden(li)) continue;
        const float y = row_y(li);
        const float high = static_cast<float>(1 + (display ? display->extra_rows(li) : 0)) * l.line_h;   // wrapped: all its rows
        // VCS bar / breakpoint
        if (all_new)
            layers.push_back((box() | size(3, high) | bg(face::git_added) | absolute(kBarX - 2, y)).build());
        for (const auto& f : near) {
            if (f.line != li) continue;
            if (f.mark == FringeMark::breakpoint) {
                layers.push_back((box() | size(9, 9) | radius(4.5f) | bg(face::fg_error) |
                                  absolute(kDotX - 4, y + (l.line_h - 9) / 2)).build());
                continue;
            }
            const auto tok = f.mark == FringeMark::added ? face::git_added
                           : f.mark == FringeMark::removed ? face::git_removed : face::git_modified;
            const float hgt = f.mark == FringeMark::removed ? 5.0f : high;
            const float top = f.mark == FringeMark::removed ? y + high - 3 : y;
            layers.push_back((box() | size(3, hgt) | radius(f.mark == FringeMark::removed ? corner(1.5f) : 0.0f) | bg(tok) | absolute(kBarX - 2, top)).build());
        }
        // breakpoints, and where the program is; a faint dot under the pointer where one would go
        bool dbg_mark = false;
        if (debug) {
            int kind = 0;
            for (const auto& [line, k] : *debug)
                if (line == li) kind = k;
            dbg_mark = kind != 0;
            Node dot = kind & 2 ? icon(c, Icon::chevron_right, 13, mayag::Color<mayag::Srgb>(kind & 1 ? face::fg_error : face::fg_warning))
                                : (box() | size(9, 9) | radius(4.5f) | bg(face::fg_error)).build();
            auto spot = h(node(std::move(dot))) | size(16, l.line_h) | center | pointer_cursor | absolute(kDotX - 7, y) |
                        on(target::BreakAt{window, static_cast<std::uint32_t>(li)}) | role(mayag::a11y::Role::button) | label("breakpoint");
            layers.push_back(kind ? std::move(spot).build() : (std::move(spot) | opacity(0.0f) | hovered(opacity(0.45f))).build());
        }
        // Lisp's own marks (flymake's indicator, diff-hl, git-gutter) win the column
        bool lisp_mark = dbg_mark;
        if (marks && !dbg_mark)
            for (const auto& mk : *marks)
                // (a fringe mark without a bitmap, flymake's when it has none to use, is nothing)
                if (mk.line == li && !mk.right && (mk.fringe ? !mk.text.empty() && mk.text != "nil" : left_margin == 0)) {
                    // the language server has a fix here (eglot's margin sign): a bulb to click
                    if (!mk.fringe && (mk.text == "\u21af" || mk.text == "\u2b4d" || mk.text == "\u26a1" || mk.text == "\U0001F4A1"))
                        layers.push_back((h(node(icon(c, Icon::lightbulb, 13, mayag::Color<mayag::Srgb>(face::fg_warning)))) |
                                          size(16, l.line_h) | center | pointer_cursor | opacity(0.8f) | hovered(opacity(1.0f)) |
                                          transition() | absolute(kDotX - 8, y) | on(target::QuickFix{window}) |
                                          role(mayag::a11y::Role::button) | label("quick fix")).build());
                    else
                        layers.push_back((h(mark_node(mk, faces, l, 14, l.line_h)) | absolute(kDotX - 7, y)).build());
                    lisp_mark = true;
                    break;
                }
        // diagnostic dot (worst severity on the line)
        if (diagnostics && !lisp_mark && !debug) {   // a breakpoint's place: the wave and the message say it
            std::optional<Severity> worst;
            for (const auto& d : *diagnostics)
                if (d.range.beg.line == li && (!worst || d.severity > *worst)) worst = d.severity;
            if (worst)
                layers.push_back((box() | size(6, 6) | radius(3) | bg(severity_token(*worst)) |
                                  absolute(kDotX - 3, y + (l.line_h - 6) / 2)).build());
        }
        // the fold arrow, right of the number: folded always, the rest while the pointer is in the gutter
        if (folds)
            for (const auto& [line, folded] : *folds)
                if (line == li) {
                    auto arrow = h(node(icon(c, folded ? Icon::chevron_right : Icon::chevron_down, 11,
                                             mayag::Color<mayag::Srgb>(folded ? face::fg_accent : face::fg_dim))))
                                 | size(kTrail, l.line_h) | center | pointer_cursor | on(target::FoldMark{window, static_cast<std::uint32_t>(li)}) |
                                 absolute(gw - kTrail, y) | role(mayag::a11y::Role::button) | label(folded ? "unfold" : "fold");
                    layers.push_back(folded ? std::move(arrow).build()
                                            : (std::move(arrow) | opacity(0.0f) | group_hovered(opacity(1.0f)) | transition()).build());
                    break;
                }
        if (numbers == LineNumbers::off) continue;
        const bool cur = li == current_line;
        const int shown = numbers == LineNumbers::relative && !cur ? std::abs(li - current_line) : li + 1;
        auto num = text_owned(std::to_string(shown)) | font(l.code * 0.88f) | monospace | no_ligatures |
                   text_align(mayag::TextAlign::right) |
                   fg(cur && active ? face::line_number_cur : face::line_number);
        layers.push_back((h(cur && active ? (std::move(num) | semibold).build() : std::move(num).build()) |
                          width(numw) | height(l.line_h) | align(mayag::Align::center) |
                          justify(mayag::Justify::end) | absolute(kNumX, y))
                             .build());
    }
    if (sticky && !sticky->empty()) {   // the pinned lines' numbers, over the ones scrolling under them
        const float high = static_cast<float>(sticky->size()) * l.line_h;
        layers.push_back((box() | size(gw - 4, high) | bg(ground) | absolute(4, 0)).build());   // (the change bar runs on beside them)
        for (std::size_t k = 0; k < sticky->size(); ++k) {
            const int li = (*sticky)[k];
            if (numbers == LineNumbers::off) continue;
            const int shown = numbers == LineNumbers::relative ? std::abs(li - current_line) : li + 1;
            layers.push_back((h(text_owned(std::to_string(shown)) | font(l.code * 0.88f) | monospace | no_ligatures |
                                text_align(mayag::TextAlign::right) | fg(face::line_number)) |
                              width(numw) | height(l.line_h) | align(mayag::Align::center) | justify(mayag::Justify::end) |
                              absolute(kNumX, static_cast<float>(k) * l.line_h)).build());
        }
        StickyLines::edge(layers, gw, high);
    }
    const float hh = std::max(1.0f, height_px);
    return (h(h_list(std::move(layers)) | size(gw, hh)) | size(gw, hh) | clip | group() | on(target::Gutter{window}) |
            role(mayag::a11y::Role::none))
        .build();
}

} // namespace eemacs::gui
