#include <eemacs/tui/widgets/frame/popup/completion_popup/completion_popup.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

struct KindLook { std::string_view glyph; Face face; };

[[nodiscard]] constexpr KindLook look(CompletionKind k) noexcept {
    switch (k) {
        case CompletionKind::function: return {glyph::kind_function, Face::font_lock_function};
        case CompletionKind::variable: return {glyph::kind_variable, Face::font_lock_variable};
        case CompletionKind::type:     return {glyph::kind_type, Face::font_lock_type};
        case CompletionKind::keyword:  return {glyph::kind_keyword, Face::font_lock_keyword};
        case CompletionKind::snippet:  return {glyph::kind_snippet, Face::font_lock_string};
        case CompletionKind::field:    return {glyph::kind_field, Face::font_lock_property};
        case CompletionKind::module:   return {glyph::kind_module, Face::font_lock_preprocessor};
        case CompletionKind::text:     return {glyph::kind_text, Face::font_lock_comment};
    }
    return {" ", Face::default_};
}

struct Cols { int label = 0, ann = 0; };

[[nodiscard]] Cols measure(const std::vector<CompletionItem>& items) {
    Cols c;
    for (const auto& it : items) {
        c.label = std::max(c.label, width_of(it.label));
        c.ann = std::max(c.ann, width_of(it.annotation));
    }
    c.label = std::min(c.label, 32);
    c.ann = std::min(c.ann, 28);
    return c;
}

} // namespace

Extent CompletionPopup::extent() const noexcept {
    const Cols c = measure(items);
    // " icon label  annotation ▐"
    const int w = 1 + 2 + c.label + (c.ann ? 2 + c.ann : 0) + 1 + 1;
    const int h = std::min(rows, static_cast<int>(items.size()));
    return {std::max(w, 16), std::max(h, 1)};
}

Element CompletionPopup::view() const {
    using namespace maya::dsl;
    const Extent ext = extent();
    const Cols c = measure(items);
    const int n = static_cast<int>(items.size());
    const bool scrollable = n > rows;
    const int bar_len = scrollable ? std::max(1, rows * rows / n) : 0;
    const int bar_beg = scrollable ? (rows - bar_len) * offset / std::max(1, n - rows) : 0;
    const maya::Style bg = style(Face::popup);

    std::vector<Element> lines;
    for (int r = 0; r < ext.h; ++r) {
        const int i = offset + r;
        if (i >= n) break;
        const auto& it = items[static_cast<std::size_t>(i)];
        const Target t = target::PopupItem{static_cast<std::uint16_t>(i)};
        const bool sel = i == selected;
        const maya::Style b = sel ? style(Face::popup_selected) : ix.hot(t) ? bg + Face::hl_line : bg;
        Runs row(b);
        const KindLook k = look(it.kind);
        row.pad(1).add(k.glyph, k.face).pad(1);
        const std::string label = ellipsize(it.label, c.label);
        std::size_t pos = 0;
        for (int cp = 0; pos < label.size(); ++cp) {
            const std::size_t s = pos;
            (void)maya::decode_utf8(label, pos);
            row.add(std::string_view(label).substr(s, pos - s),
                    std::ranges::contains(it.matches, cp) ? Face::completions_match : Face::default_);
        }
        if (c.ann) {
            row.pad_to(1 + 2 + c.label + 2);
            row.add(ellipsize(it.annotation, c.ann), Face::popup_annotation);
        }
        row.pad_to(ext.w - 1);
        const bool bar = scrollable && r >= bar_beg && r < bar_beg + bar_len;
        row.add(bar ? "\u2590" : " ", Face::scroll_bar_thumb);
        lines.push_back(chip(std::move(row), t));
    }
    return maya::detail::vstack().bg(bg_of(Face::popup))(std::move(lines));
}

} // namespace eemacs::tui
