#pragma once
// eemacs::tui — faces.
//
// A face is Emacs's name for "a role a piece of text plays" (region,
// mode-line, font-lock-keyword-face, ...). Widgets never name a colour:
// they name a Face, and this file says what each face looks like in terms
// of maya ThemeSlots. Slots are LATE-BOUND (resolved at SGR-emit time
// against the live theme), so `load-theme` repaints every surface at once
// and nothing caches a stale hue.
//
// ONE LIST. EEMACS_FACES is the only place a face is stated: the enum, the
// style table, and the name table are all generated from it, so a face can
// never exist without a look (the same discipline as MAYA_THEME_SLOTS).

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include <maya/style/color.hpp>
#include <maya/style/style.hpp>

namespace eemacs::tui {

namespace face_detail {
using maya::Style;
using S = maya::ThemeSlot;
[[nodiscard]] constexpr maya::Color slot(S s) noexcept { return maya::Color::slot(s); }
[[nodiscard]] constexpr Style fg(S s) noexcept { return Style{}.with_fg(slot(s)); }
[[nodiscard]] constexpr Style on(S fg_, S bg_) noexcept {
    return Style{}.with_fg(slot(fg_)).with_bg(slot(bg_));
}
[[nodiscard]] constexpr Style bg(S s) noexcept { return Style{}.with_bg(slot(s)); }
} // namespace face_detail

// X(name, style)
#define EEMACS_FACES(X)                                                               \
    /* ── basic ─────────────────────────────────────────────────────────── */       \
    X(default_,              fg(S::Text))                                             \
    X(shadow,                fg(S::Muted))                                            \
    X(strong,                fg(S::Text).with_bold())                                 \
    X(link,                  fg(S::Link).with_underline())                            \
    X(error,                 fg(S::Error).with_bold())                                \
    X(warning,               fg(S::Warning).with_bold())                              \
    X(success,               fg(S::Success).with_bold())                              \
    X(info,                  fg(S::Info))                                             \
    /* ── icons (file-type tints, all theme roles) ──────────────────────── */       \
    X(icon_blue,             fg(S::Primary))                                          \
    X(icon_mauve,            fg(S::Accent))                                           \
    X(icon_teal,             fg(S::Info))                                             \
    X(icon_green,            fg(S::Success))                                          \
    X(icon_peach,            fg(S::Warning))                                          \
    X(icon_pink,             fg(S::Secondary))                                        \
    X(icon_muted,            fg(S::Muted))                                            \
    /* ── text area ─────────────────────────────────────────────────────── */       \
    X(region,                bg(S::Selection))                                        \
    X(hl_line,               bg(S::Surface))                                          \
    X(cursor,                on(S::InverseText, S::Cursor))                           \
    X(cursor_inactive,       fg(S::Cursor).with_underline())                          \
    X(match,                 on(S::InverseText, S::Warning).with_bold())              \
    X(lazy_highlight,        bg(S::Highlight))                                        \
    X(show_paren_match,      fg(S::Accent).with_bold().with_underline())              \
    X(trailing_whitespace,   bg(S::DiffRemoved))                                      \
    X(fill_column_indicator, fg(S::Surface))                                          \
    X(eob_marker,            fg(S::Surface))                                          \
    X(continuation,          fg(S::Muted))                                            \
    /* ── gutter / fringe ───────────────────────────────────────────────── */       \
    X(line_number,           fg(S::Placeholder))                                      \
    X(line_number_current,   fg(S::Accent).with_bold())                               \
    X(fringe_added,          fg(S::Success))                                          \
    X(fringe_modified,       fg(S::Info))                                             \
    X(fringe_removed,        fg(S::Error))                                            \
    X(fringe_error,          fg(S::Error))                                            \
    X(fringe_warning,        fg(S::Warning))                                          \
    X(fringe_breakpoint,     fg(S::Error).with_bold())                                \
    /* ── problems (flymake) ───────────────────────────────────────────────── */       \
    X(flymake_error,         fg(S::Error).with_curly_underline())                     \
    X(flymake_warning,       fg(S::Warning).with_curly_underline())                   \
    X(flymake_note,          fg(S::Info).with_curly_underline())                      \
    X(sideline_error,        fg(S::Error).with_italic())                              \
    X(sideline_warning,      fg(S::Warning).with_italic())                            \
    X(sideline_note,         fg(S::Info).with_italic())                               \
    /* ── scroll bar ────────────────────────────────────────────────────── */       \
    X(scroll_bar_track,      fg(S::Surface))                                          \
    X(scroll_bar_thumb,      fg(S::Border))                                           \
    X(scroll_bar_thumb_hot,  fg(S::Accent))                                           \
    X(scroll_bar_mark,       fg(S::Warning))                                          \
    /* ── window borders ────────────────────────────────────────────────── */       \
    X(vertical_border,       fg(S::Border))                                           \
    X(vertical_border_hot,   fg(S::Accent).with_bold())                               \
    /* ── mode line ─────────────────────────────────────────────────────── */       \
    X(mode_line,             on(S::Text, S::Surface))                                 \
    X(mode_line_inactive,    on(S::Muted, S::Shadow))                                 \
    X(mode_line_buffer_id,   fg(S::Text).with_bold())                                 \
    X(mode_line_emphasis,    fg(S::Accent).with_bold())                               \
    X(mode_line_dim,         fg(S::Muted))                                            \
    X(mode_line_hot,         on(S::Text, S::Highlight))                               \
    X(mode_line_badge,       on(S::InverseText, S::Accent).with_bold())               \
    X(mode_line_badge_off,   on(S::Muted, S::Overlay).with_bold())                    \
    X(mode_line_modified,    fg(S::Warning).with_bold())                              \
    X(mode_line_readonly,    fg(S::Error))                                            \
    X(mode_line_vc,          fg(S::Secondary))                                        \
    X(mode_line_mode,        fg(S::Primary).with_bold())                              \
    /* ── header line ───────────────────────────────────────────────────── */       \
    X(header_line,           fg(S::Muted))                                            \
    X(header_line_crumb,     fg(S::Secondary))                                        \
    X(header_line_leaf,      fg(S::Text).with_bold())                                 \
    X(header_line_hot,       fg(S::Accent).with_underline())                          \
    /* ── tab bar (frame) ───────────────────────────────────────────────── */       \
    X(tab_bar,               on(S::Muted, S::Shadow))                                 \
    X(tab_bar_tab,           on(S::Text, S::Background).with_bold())                  \
    X(tab_bar_tab_inactive,  on(S::Muted, S::Shadow))                                 \
    X(tab_bar_tab_hot,       on(S::Text, S::Surface))                                 \
    X(tab_bar_index,         fg(S::Accent).with_bold())                               \
    X(tab_bar_close,         fg(S::Muted))                                            \
    X(tab_bar_close_hot,     fg(S::Error).with_bold())                                \
    /* ── project panel ────────────────────────────────────────────────────── */       \
    X(sidebar,               on(S::Muted, S::Shadow))                                 \
    X(sidebar_title,         on(S::Muted, S::Shadow).with_bold())                     \
    X(sidebar_dir,           fg(S::Text))                                             \
    X(sidebar_file,          fg(S::Muted))                                            \
    X(sidebar_current,       on(S::Text, S::Selection).with_bold())                   \
    X(sidebar_hot,           on(S::Text, S::Surface))                                 \
    X(sidebar_chevron,       fg(S::Placeholder))                                      \
    X(sidebar_git_modified,  fg(S::Warning))                                          \
    X(sidebar_git_added,     fg(S::Success))                                          \
    X(sidebar_border,        on(S::Border, S::Shadow))                                \
    /* ── rendered pages (start page) ──────────────────────────────────────── */       \
    X(page_logo,             on(S::InverseText, S::Accent).with_bold())               \
    X(page_title,            fg(S::Text).with_bold())                                 \
    X(page_tagline,          fg(S::Muted))                                            \
    X(page_heading,          fg(S::Placeholder).with_bold())                          \
    X(page_card,             on(S::Text, S::Surface))                                 \
    X(page_card_hot,         on(S::Text, S::Selection))                               \
    X(page_card_icon,        fg(S::Accent).with_bold())                               \
    X(page_card_title,       fg(S::Text).with_bold())                                 \
    X(page_card_summary,     fg(S::Muted))                                            \
    X(page_key,              fg(S::Accent))                                           \
    X(page_rule,             fg(S::Surface))                                          \
    X(page_link,             fg(S::Accent).with_bold().with_underline())              \
    X(page_switch_on,        on(S::InverseText, S::Accent).with_bold())               \
    X(page_switch_off,       on(S::Muted, S::Surface))                                \
    X(page_choice,           on(S::Muted, S::Surface))                                \
    X(page_choice_on,        on(S::InverseText, S::Accent).with_bold())               \
    X(page_lisp,             fg(S::Primary))                                          \
    /* ── a document (a Markdown preview) ───────────────────────────────── */       \
    X(doc_title,             fg(S::Accent).with_bold())                               \
    X(doc_title_rule,        fg(S::Accent))                                           \
    X(doc_heading,           fg(S::Text).with_bold())                                 \
    X(doc_heading_minor,     fg(S::Muted).with_bold())                                \
    X(doc_rule,              fg(S::Border))                                           \
    X(doc_dim,               fg(S::Muted))                                            \
    X(doc_marker,            fg(S::Accent))                                           \
    X(doc_done,              fg(S::Success).with_bold())                              \
    X(doc_code,              on(S::Text, S::Raised))                                  \
    X(doc_code_label,        on(S::Muted, S::Raised))                                 \
    X(doc_diagram,           on(S::Accent, S::Raised).with_bold())                    \
    X(doc_mark,              on(S::InverseText, S::Warning))                          \
    X(doc_math,              fg(S::Text).with_italic())                               \
    X(doc_math_operator,     fg(S::Accent))                                           \
    X(doc_note,              fg(S::Info))                                             \
    X(doc_tip,               fg(S::Success))                                          \
    X(doc_important,         fg(S::Accent))                                           \
    X(doc_warning,           fg(S::Warning))                                          \
    X(doc_caution,           fg(S::Error))                                            \
    X(doc_focus,             on(S::InverseText, S::Accent))                           \
    /* ── tab line (per window) ─────────────────────────────────────────── */       \
    X(tab_line,              on(S::Muted, S::Shadow))                                 \
    X(tab_line_tab,          on(S::Text, S::Background))                              \
    X(tab_line_tab_inactive, on(S::Muted, S::Shadow))                                 \
    X(tab_line_tab_hot,      on(S::Text, S::Surface))                                 \
    X(tab_line_accent,       fg(S::Accent))                                           \
    X(tab_line_modified,     fg(S::Warning))                                          \
    /* ── menus ─────────────────────────────────────────────────────────── */       \
    X(menu_bar,              on(S::Text, S::Shadow))                                  \
    X(menu_bar_open,         on(S::InverseText, S::Accent).with_bold())               \
    X(menu_bar_hot,          on(S::Text, S::Surface))                                 \
    X(menu_bar_logo,         fg(S::Accent).with_bold())                               \
    X(menu,                  on(S::Text, S::Overlay))                                 \
    X(menu_selected,         on(S::Text, S::Selection).with_bold())                   \
    X(menu_key,              fg(S::Muted))                                            \
    X(menu_disabled,         fg(S::Placeholder))                                      \
    X(menu_check,            fg(S::Success).with_bold())                              \
    X(menu_border,           on(S::Border, S::Overlay))                               \
    /* ── echo area / minibuffer ────────────────────────────────────────── */       \
    X(minibuffer_prompt,     fg(S::Accent).with_bold())                               \
    X(minibuffer_input,      fg(S::Text))                                             \
    X(minibuffer_default,    fg(S::Placeholder).with_italic())                        \
    X(minibuffer_count,      fg(S::Muted))                                            \
    X(echo_info,             fg(S::Text))                                             \
    X(echo_warning,          fg(S::Warning))                                          \
    X(echo_error,            fg(S::Error))                                            \
    X(echo_hint,             fg(S::Muted).with_italic())                              \
    /* ── completions (vertico / marginalia / orderless) ────────────────── */       \
    X(completions_current,   on(S::Text, S::Selection).with_bold())                   \
    X(completions_hot,       bg(S::Surface))                                          \
    X(completions_match,     fg(S::Accent).with_bold())                               \
    X(completions_annotation,fg(S::Muted).with_italic())                              \
    X(completions_group,     fg(S::Secondary).with_bold().with_underline())           \
    X(completions_marker,    fg(S::Accent).with_bold())                               \
    /* ── popups (corfu / eldoc / which-key / transient) ────────────────── */       \
    X(popup,                 on(S::Text, S::Overlay))                                 \
    X(popup_border,          on(S::Border, S::Overlay))                               \
    X(popup_title,           on(S::Accent, S::Overlay).with_bold())                   \
    X(popup_selected,        on(S::Text, S::Selection).with_bold())                   \
    X(popup_annotation,      on(S::Muted, S::Overlay))                                \
    X(popup_kind,            on(S::Info, S::Overlay))                                 \
    X(which_key_key,         fg(S::Warning).with_bold())                              \
    X(which_key_group,       fg(S::Primary).with_bold())                              \
    X(which_key_command,     fg(S::Text))                                             \
    X(which_key_separator,   fg(S::Muted))                                            \
    X(transient_key,         fg(S::Warning).with_bold())                              \
    X(transient_heading,     fg(S::Secondary).with_bold())                            \
    X(transient_arg_on,      fg(S::Success).with_bold())                              \
    X(transient_arg_off,     fg(S::Muted))                                            \
    /* ── font-lock (syntax) ────────────────────────────────────────────── */       \
    X(font_lock_keyword,     fg(S::SynKeyword))                                       \
    X(font_lock_control,     fg(S::SynKeyword).with_bold())                           \
    X(font_lock_type,        fg(S::SynType))                                          \
    X(font_lock_function,    fg(S::SynFunction))                                      \
    X(font_lock_string,      fg(S::SynString))                                        \
    X(font_lock_number,      fg(S::SynNumber))                                        \
    X(font_lock_comment,     fg(S::SynComment).with_italic())                         \
    X(font_lock_constant,    fg(S::SynConstant))                                      \
    X(font_lock_operator,    fg(S::SynOperator))                                      \
    X(font_lock_punctuation, fg(S::SynPunctuation))                                   \
    X(font_lock_preprocessor,fg(S::Secondary))                                        \
    X(font_lock_attribute,   fg(S::Secondary).with_italic())                          \
    X(font_lock_variable,    fg(S::Text))                                             \
    X(font_lock_property,    fg(S::Link))

enum class Face : std::uint8_t {
#define X(name, style) name,
    EEMACS_FACES(X)
#undef X
};

inline constexpr std::size_t kFaceCount = [] {
    std::size_t n = 0;
#define X(name, style) ++n;
    EEMACS_FACES(X)
#undef X
    return n;
}();

namespace face_detail {
inline constexpr std::array<Style, kFaceCount> table{{
#define X(name, style) style,
    EEMACS_FACES(X)
#undef X
}};
inline constexpr std::array<std::string_view, kFaceCount> names{{
#define X(name, style) #name,
    EEMACS_FACES(X)
#undef X
}};
} // namespace face_detail

/// What a face looks like. Total by construction: the table is generated
/// from the same list as the enum.
[[nodiscard]] constexpr maya::Style style(Face f) noexcept {
    return face_detail::table[std::to_underlying(f)];
}
[[nodiscard]] constexpr std::string_view name(Face f) noexcept {
    return face_detail::names[std::to_underlying(f)];
}

/// Face composition, Emacs-style: later faces override earlier ones
/// attribute by attribute (`(face (region bold))`).
[[nodiscard]] constexpr maya::Style operator+(maya::Style base, Face over) noexcept {
    return base.merge(style(over));
}
[[nodiscard]] constexpr maya::Style operator+(Face a, Face b) noexcept {
    return style(a).merge(style(b));
}

/// The caret of whatever the keys go to: a pane's text, a prompt's field.
enum class CaretShape : std::uint8_t { block, bar, underline };
/// How it is drawn. A program that owns a terminal lets the terminal draw it,
/// as its own cursor: a thin bar is then a thin bar, it blinks as the terminal
/// blinks, an input method opens its window beside it, and it turns hollow
/// when the terminal loses the keyboard. Drawn headlessly (a snapshot, a test:
/// there is no cursor in text) it is painted, a cell in the cursor face.
struct TerminalCaret {
    bool       own = false;                 ///< the terminal's cursor is the caret
    CaretShape shape = CaretShape::block;   ///< the Settings cursor style: a prompt's field has it too
    bool       blink = true;
};
inline TerminalCaret g_caret;
/// The style of the cell the caret is on, over what the cell shows.
[[nodiscard]] inline maya::Style focus_caret(maya::Style under, CaretShape shape) noexcept {
    if (!g_caret.own) return shape == CaretShape::block ? under + Face::cursor : under.with_underline();
    // DECSCUSR: 1 a block, 3 an underline, 5 a bar; the next number is each, steady
    const int code = (shape == CaretShape::block ? 1 : shape == CaretShape::underline ? 3 : 5) + (g_caret.blink ? 0 : 1);
    return under.with_caret_anchor().with_caret_shape(static_cast<std::uint8_t>(code));
}
[[nodiscard]] inline maya::Style focus_caret(maya::Style under) noexcept { return focus_caret(under, g_caret.shape); }

/// A face's colour as a slot, for the few places maya wants a Color (box
/// backgrounds, border colours). Late-bound, like everything else here.
[[nodiscard]] constexpr maya::Color bg_of(Face f) noexcept {
    const auto s = style(f);
    return s.bg ? *s.bg : maya::Color::slot(maya::ThemeSlot::Background);
}
[[nodiscard]] constexpr maya::Color fg_of(Face f) noexcept {
    const auto s = style(f);
    return s.fg ? *s.fg : maya::Color::slot(maya::ThemeSlot::Text);
}

// No face may name a literal colour — that would pin it to one theme.
static_assert([] {
    for (const auto& s : face_detail::table) {
        if (s.fg && s.fg->kind() != maya::ColorKind::Slot) return false;
        if (s.bg && s.bg->kind() != maya::ColorKind::Slot) return false;
    }
    return true;
}(), "every face must be expressed in ThemeSlots so load-theme reaches it");

} // namespace eemacs::tui
