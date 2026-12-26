#pragma once
// Frame › Popup › CompletionPopup
//
// Corfu at point: kind icon · label (matched chars highlighted) ·
// annotation, on a raised surface, with a slim scroll thumb when the
// candidate list is longer than the popup. `target::PopupItem{i}`.

#include <cstdint>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

enum class CompletionKind : std::uint8_t { function, variable, type, keyword, snippet, field, module, text };

struct CompletionItem {
    std::string      label;
    CompletionKind   kind = CompletionKind::text;
    std::string      annotation;   // signature / type / source
    std::vector<int> matches;      // matched code-point indices
};

struct CompletionPopup : widget {
    std::vector<CompletionItem> items;
    int                         selected = 0;
    int                         offset = 0;
    int                         rows = 8;
    Interaction                 ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

} // namespace eemacs::tui
