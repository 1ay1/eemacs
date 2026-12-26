#pragma once
// Frame › Popup › CompletionPopup › PopupItem
//
// One completion at the cursor: what kind of thing it is on a tinted tile
// (f a function, T a type…), its name in the code's face with the letters
// typed lit, and its signature or source at the right. `PopupItem{index}`.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

enum class CompletionKind : std::uint8_t { function, variable, type, keyword, snippet, field, module, text };

struct CompletionItem {
    std::string                label;
    CompletionKind             kind = CompletionKind::text;
    std::string                annotation;   // signature / type / source
    std::vector<int>           matches;
    std::optional<std::string> doc;          // corfu-popupinfo
};

struct PopupItem {
    Look           look{};
    int            index = 0;
    CompletionItem item{};
    bool           selected = false;
    float          label_w = 120, note_w = 0;   ///< the popup's columns

    static constexpr float kHeight = 26;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
