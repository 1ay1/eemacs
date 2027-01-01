#pragma once
// Frame › Popup › Tooltip
//
// help-echo / eldoc-box: a small card with an optional title line (a
// signature, a key) over wrapped body text; or documentation as the language
// server wrote it (Markdown: headings, code coloured by its language), drawn
// by Prose and as wide as what it says.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Tooltip {
    /// What is wrong with what the card is about, over its documentation.
    enum class Kind : std::uint8_t { error, warning, note };
    struct Problem { Kind kind = Kind::error; std::string text; };

    Look                       look{};
    std::optional<std::string> title;
    bool                       code_title = true;   // the title is a signature (code font); false: words
    std::vector<std::string>   body;
    std::string                markdown;            // documentation in Markdown, instead of title and body
    float                      max_width = 380;
    std::vector<Problem>       problems;            // the worst first: the card's edge is its colour
    std::string                footer;   // a quiet last line: "From flymake", a hint
    /// Signature help instead: one code line, [active_beg, active_end) (code
    /// points) the parameter being typed, drawn bold in the accent colour.
    std::optional<std::string> signature;
    int                        active_beg = -1, active_end = -1;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
