#pragma once
// controls › IconText, Dot, Badge
//
// The small marks a bar or a row is made of:
//
//   IconText   an icon and a word beside it ("⎇ main", "✓ No problems")
//   Dot        a filled dot: unsaved, recording
//   Badge      a letter or a word set apart: a git letter (M), a completion's
//              kind on a tinted tile (f), a tag in a quiet pill (melpa)

#include <optional>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct IconText {
    Look                             look{};
    mayag::dsl::Icon                 icon = mayag::dsl::Icon::check;
    std::string                      text;
    mayag::var::Token                ink = face::fg_dim;      ///< the word's
    std::optional<mayag::var::Token> icon_ink;                ///< the icon's (unset: the word's)
    float                            size = 0;                ///< 0: the look's small size
    float                            glyph = 13;
    float                            gap = 5;
    bool                             strong = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct Dot {
    mayag::var::Token ink = face::fg_warning;
    float             size = 7;

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct Badge {
    enum class Kind : unsigned char { letter, tile, pill };

    Look              look{};
    std::string       text;
    mayag::var::Token ink = face::fg_dim;
    Kind              kind = Kind::letter;
    std::string       tip;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// The tile for a kind of definition, by the word a language or its server has
/// for it ("class", "def", "method", "struct"): a letter in the colour the theme
/// gives that kind in code. The outline panel, Go to Symbol and the completion
/// list say a kind the same way. `known` (if given): whether the word was one.
[[nodiscard]] Badge symbol_badge(const Look& l, std::string_view kind, bool* known = nullptr);

} // namespace eemacs::gui
