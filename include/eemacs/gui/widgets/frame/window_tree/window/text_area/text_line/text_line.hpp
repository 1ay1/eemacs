#pragma once
// Frame › WindowTree › Window › TextArea › TextLine
//
// One line of a buffer as a row of coloured runs: by Lisp's face where a run
// names one (magit, org, dired, propertize ...), else by syntax class. Runs
// with a background, side by side in one colour, share one rect the row's
// height, so a program's panel has no seams. Lisp's display map is applied:
// display strings, overlay strings, the cells a tab covers.

#include <cstddef>
#include <string_view>

#include <eemacs/core/display.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct TextLine {
    Look                            look{};
    const Text*                     text = nullptr;   ///< outlives the frame
    int                             line = 0;
    mayag::var::Token               base = face::fg_default;
    const eemacs::core::DisplayMap* display = nullptr;
    /// The bytes to draw: of a very long line, what is on screen.
    std::size_t                     from = 0, to = std::string_view::npos;
    /// How deep in brackets the line begins: each bracket is drawn in its
    /// level's colour, the same as the one that closes it (-1: as punctuation).
    int                             depth = -1;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
