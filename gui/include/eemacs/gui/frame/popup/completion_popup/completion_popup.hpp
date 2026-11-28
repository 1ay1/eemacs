#pragma once
// Frame › Popup › CompletionPopup
//
// Corfu at point, with corfu-popupinfo: kind badges (tinted letter chips,
// one hue per kind), labels with the matched characters bold in the accent,
// a right-aligned annotation, a slim scroll thumb, and — when the selected
// candidate documents itself — a doc card beside the list.
// `target::PopupItem{i}`.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../core/look.hpp"
#include "../../../core/widget.hpp"

namespace eemacs::gui {

enum class CompletionKind : std::uint8_t { function, variable, type, keyword, snippet, field, module, text };

struct CompletionItem {
    std::string                label;
    CompletionKind             kind = CompletionKind::text;
    std::string                annotation;   // signature / type / source
    std::vector<int>           matches;
    std::optional<std::string> doc;          // corfu-popupinfo
};

struct CompletionPopup {
    Look                        look{};
    std::vector<CompletionItem> items;
    int                         selected = 0;
    int                         offset = 0;
    int                         rows = 8;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
