#pragma once
// eemacs::gui — faces and themes.
//
// Emacs names the role a piece of text plays (a FACE: region, mode-line,
// font-lock-keyword-face, ...). eemacs widgets never name a colour; they
// name a face. Here a face is a mayag NAMED TOKEN (`var::named`), bound for
// the whole frame by `bind(theme)` at the root. Tokens resolve at render
// time, so `load-theme` swaps one EmacsTheme value and every surface
// restyles — no view rebuilds, nothing caches a stale hue.
//
// ONE LIST. EEMACS_GUI_FACES states every face once; the token table, the
// theme struct's fields and the binder are all generated from it, so a face
// cannot exist without a colour in every theme (the same discipline as
// maya's MAYAG_THEME_SLOTS in the TUI).
//
// An EmacsTheme is also a mayag::Theme (the chrome palette, radii, spacing,
// springs), so mayag's own controls and focus rings follow the same theme.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <eemacs/core/engine_view.hpp>
#include <mayag/mayag.hpp>

namespace eemacs::gui {

using Rgb = mayag::Color<mayag::Srgb>;

// X(field, "token-name")
#define EEMACS_GUI_FACES(X)                                                   \
    /* frame & surfaces */                                                    \
    X(bg_frame,        "frame")          /* behind everything: the chrome  */ \
    X(bg_window,       "window")         /* a text area                    */ \
    X(bg_window_dim,   "window-dim")     /* an unselected text area        */ \
    X(bg_bar,          "bar")            /* menu / tab / mode / echo bars  */ \
    X(bg_bar_active,   "bar-active")     /* the selected window's mode line*/ \
    X(bg_popup,        "popup")          /* menus, corfu, which-key        */ \
    X(bg_hover,        "hover")          /* hover wash on rows / chips     */ \
    X(bg_selected,     "selected")       /* the selected row in a list     */ \
    X(line_border,     "border")         /* hairlines                      */ \
    X(line_strong,     "border-strong")                                       \
    /* text */                                                                \
    X(fg_default,      "fg")                                                  \
    X(fg_dim,          "fg-dim")                                              \
    X(fg_faint,        "fg-faint")                                            \
    X(fg_accent,       "accent")                                              \
    X(fg_on_accent,    "on-accent")                                           \
    X(fg_link,         "link")                                                \
    X(fg_success,      "success")                                             \
    X(fg_warning,      "warning")                                             \
    X(fg_error,        "error")                                               \
    X(fg_info,         "info")                                                \
    /* text area */                                                           \
    X(region,          "region")                                              \
    X(region_dim,      "region-dim")     /* region in unselected windows   */ \
    X(hl_line,         "hl-line")                                             \
    X(cursor,          "cursor")                                              \
    X(match,           "match")          /* the current isearch match      */ \
    X(lazy_highlight,  "lazy-highlight") /* the other matches              */ \
    X(paren_match,     "paren-match")                                         \
    X(trailing_ws,     "trailing-ws")                                         \
    X(fill_column,     "fill-column")                                         \
    X(line_number,     "line-number")                                         \
    X(line_number_cur, "line-number-current")                                 \
    X(git_added,       "git-added")                                           \
    X(git_modified,    "git-modified")                                        \
    X(git_removed,     "git-removed")                                         \
    /* font-lock */                                                           \
    X(fl_keyword,      "font-lock-keyword")                                   \
    X(fl_type,         "font-lock-type")                                      \
    X(fl_function,     "font-lock-function")                                  \
    X(fl_string,       "font-lock-string")                                    \
    X(fl_number,       "font-lock-number")                                    \
    X(fl_comment,      "font-lock-comment")                                   \
    X(fl_constant,     "font-lock-constant")                                  \
    X(fl_operator,     "font-lock-operator")                                  \
    X(fl_punctuation,  "font-lock-punctuation")                               \
    X(fl_preprocessor, "font-lock-preprocessor")                              \
    X(fl_property,     "font-lock-property")                                  \
    X(fl_builtin,      "font-lock-builtin")                                   \
    X(fl_heading,      "font-lock-heading")

/// Every face of the frame. A plain value: copy it, derive from it, compare it.
struct EmacsTheme {
    std::string_view name;
    mayag::Theme     chrome;   // mayag's palette + metrics (radii, spacing, springs)
#define X(field, token) Rgb field;
    EEMACS_GUI_FACES(X)
#undef X
    /// The accents Settings › Appearance › Accent offers on this theme: blue,
    /// teal, green, yellow, orange, red, pink, purple, at the lightness that reads on it.
    std::array<Rgb, 8> hues{};
};

/// The tokens widgets name. `face::region` is a mayag Token, so it goes
/// anywhere a colour does: `bg(face::region)`, `fg(face::fl_keyword)`.
namespace face {
#define X(field, token) inline constexpr mayag::var::Token field = mayag::var::named(token);
EEMACS_GUI_FACES(X)
#undef X

/// Faces with an alpha multiplier (washes, glows): `fade(face::fg_accent, .2f)`.
[[nodiscard]] constexpr mayag::var::Token fade(mayag::var::Token t, float a) noexcept {
    return t.fade(a);
}

/// The second and third voice of anything that floats (a note beside a name, a
/// heading, a key): the text's own colour, part of the way. A theme's `fg_faint`
/// is chosen for its editor and is lost on a popup's lighter ground, or on the
/// chosen row; these read on whatever they are over.
inline constexpr mayag::var::Token soft = fade(fg_default, 0.78f);
inline constexpr mayag::var::Token hush = fade(fg_default, 0.64f);
} // namespace face

inline constexpr std::size_t kFaceCount = [] {
    std::size_t n = 0;
#define X(field, token) ++n;
    EEMACS_GUI_FACES(X)
#undef X
    return n;
}();

/// Bind every face of `t` for a subtree (the Frame does this at its root).
[[nodiscard]] constexpr auto bind(const EmacsTheme& t) {
    return mayag::dsl::vars(
#define X(field, token) face::field = t.field,
        EEMACS_GUI_FACES(X)
#undef X
        mayag::var::accent = t.fg_accent);
}

namespace themes {
// A few by name (tests, the default); every theme of core's catalogue
// (core/themes.hpp) is in all().
extern const EmacsTheme eemacs_mocha;     // house theme: Catppuccin Mocha, Mauve accent
extern const EmacsTheme modus_vivendi;    // Prot's high-contrast dark
extern const EmacsTheme modus_operandi;   // ... and light
extern const EmacsTheme tokyo_night;
extern const EmacsTheme gruvbox_dark;
extern const EmacsTheme nord;
extern const EmacsTheme rose_pine_dawn;
// mayag's stock themes
extern const EmacsTheme midnight, ember, forest, orchid, daylight, paper, square, soft, compact;

/// Where a theme comes from: drawn by hand for an editor, one of mayag's
/// looks (a shape as well as colours), or a terminal colour scheme.
enum class Kind : std::uint8_t { editor, look, scheme };

/// Every theme, by its place: its name, whether it is dark and its kind are
/// known at once; its colours are worked out the first time `at` is asked for
/// them (there are some seven hundred, and a window wears one).
[[nodiscard]] std::size_t count() noexcept;
[[nodiscard]] std::string_view name(std::size_t i) noexcept;
[[nodiscard]] bool dark(std::size_t i) noexcept;
[[nodiscard]] Kind kind(std::size_t i) noexcept;
[[nodiscard]] const EmacsTheme& at(std::size_t i);
/// The place of the theme called `name` (or once called it).
[[nodiscard]] std::optional<std::size_t> index_of(std::string_view name) noexcept;

/// All of them made (tests, writing their files): prefer the above.
[[nodiscard]] std::span<const EmacsTheme* const> all() noexcept;
[[nodiscard]] const EmacsTheme* find(std::string_view name) noexcept;
/// `t` with another accent: the cursor, the selection, focus rings and the
/// selected row follow it; the scheme's syntax colours stay its own.
[[nodiscard]] EmacsTheme accented(EmacsTheme t, Rgb accent);
/// `t` at high contrast: stronger lines between panels, brighter secondary text.
[[nodiscard]] EmacsTheme contrasted(EmacsTheme t);
/// `t` with the window's own surfaces let through at `opacity` (popups stay solid).
[[nodiscard]] EmacsTheme translucent(EmacsTheme t, float opacity);

/// `t` as a GNU Emacs theme file (NAME-theme.el): a deftheme setting the
/// faces packages and the frontends read. Loads in GNU Emacs too.
[[nodiscard]] std::string theme_lisp(const EmacsTheme& t);
/// Write every house theme's file into `dir` (only files whose text
/// changed). Returns false if the directory can't be written.
bool write_theme_files(const std::string& dir);

/// The house theme Lisp's faces are: named by the enabled theme, with
/// `default' still as that theme sets it (else null: derive from faces).
[[nodiscard]] const EmacsTheme* house_for(const eemacs::core::FaceSet& faces) noexcept;

/// The frame's faces from Lisp's realized faces: a house theme by name is
/// exactly its native palette; anything else (modus, a package theme,
/// set-face-attribute) is derived from the faces, text-area faces taken
/// as Lisp has them. `fallback` when Lisp's faces are Emacs's untouched
/// defaults.
[[nodiscard]] EmacsTheme from_faces(const eemacs::core::FaceSet& faces, const EmacsTheme& fallback);
} // namespace themes

/// WCAG contrast of the faces that carry reading text, checked in tests.
struct ContrastIssue { std::string_view face; float ratio; float needed; };
[[nodiscard]] std::vector<ContrastIssue> audit_contrast(const EmacsTheme& t);

} // namespace eemacs::gui
