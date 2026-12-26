#pragma once
// Frame › EchoArea › Completions
//
// Vertico + marginalia + orderless, as one widget: a vertical candidate
// list under the prompt with group titles, matched characters in the
// match face, right-column annotations aligned like marginalia, and a
// scroll indicator. Every candidate is `target::Candidate{i}`: hover
// lights it, click selects, double-click accepts, wheel scrolls.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Candidate {
    std::string                text;
    std::string                annotation;   // marginalia column
    std::optional<std::string> group;        // group title (shown when it changes)
    std::vector<int>           matches;      // matched code-point indices (orderless)
    std::string                keys;         // a binding, right-aligned ("Ctrl+S"), or ""
};

struct Completions : widget {
    std::vector<Candidate> candidates;
    int                    selected = 0;
    int                    offset = 0;   // first candidate shown
    int                    rows = 10;    // vertico-count
    Interaction            ix{};

    [[nodiscard]] Element view() const;
    /// Rows the widget occupies (candidates + group titles shown).
    [[nodiscard]] int height() const noexcept;

private:
    [[nodiscard]] Element render(int w) const;
};

} // namespace eemacs::tui
