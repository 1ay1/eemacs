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

    /// How wide it is: a step that holds its names, and room for notes where it has some. Who shows
    /// it keeps the widest it has needed for a word (`fit`), so it doesn't pulse as the word is typed.
    struct Columns {
        int  names;
        bool notes;
        friend constexpr bool operator==(Columns, Columns) = default;
    };
    static constexpr int kNames = 38;                       ///< columns of names, at most
    static constexpr float kNotes = 150, kDocMin = 180;     ///< px
    Columns                     columns{kNames, true};
    [[nodiscard]] Columns fit(Columns before = {0, false}) const noexcept;
    [[nodiscard]] float   width() const noexcept { return static_cast<float>(columns.names) * look.cell_w + (columns.notes ? kNotes + 8 : 0) + 52; }
    [[nodiscard]] static float height(int rows) noexcept { return static_cast<float>(rows) * PopupItem::kHeight + 12; }

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
