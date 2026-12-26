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

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/popup/completion_popup/popup_item/popup_item.hpp>

namespace eemacs::gui {

struct CompletionPopup {
    Look                        look{};
    std::vector<CompletionItem> items;
    int                         selected = 0;
    int                         offset = 0;
    int                         rows = 8;
    int                         total = 0;   // of the whole list, when `items` is only what shows (0: items is all)
    int                         first = 0;   // where in it `items` starts
    bool                        above = false;   // over its line: its last row stays put, not its first
    float                       doc_room = 320;  // how wide the panel beside it may be (under kDocMin: none)

    /// One width whatever is in it, so it doesn't pulse as the word is typed.
    static constexpr float kNames = 38, kNotes = 150, kDocMin = 180;   ///< columns of names; px of notes
    [[nodiscard]] static float width(const Look& l) noexcept { return kNames * l.cell_w + kNotes + 60; }
    [[nodiscard]] static float height(int rows) noexcept { return static_cast<float>(rows) * PopupItem::kHeight + 12; }

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
