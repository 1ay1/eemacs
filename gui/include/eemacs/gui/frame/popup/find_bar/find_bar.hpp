#pragma once
// Frame › Popup › FindBar
//
// Find (and replace) in the file, the way Zed and VS Code show it: a small
// bar over the top-right corner of the editor, with the search field, the
// match count ("3 of 12"), and a replace field under it while replacing.
// It draws Lisp's isearch / query-replace state; the keys are Lisp's.

#include <optional>
#include <string>

#include "../../../core/look.hpp"
#include "../../../core/widget.hpp"

namespace eemacs::gui {

struct FindBar {
    Look                       look{};
    std::string                query;
    int                        cursor = 0;            // code points into the active field
    int                        current = 0, total = 0;   // the match count (0 of 0: none)
    bool                       failing = false;        // typed, and nothing matches
    std::optional<std::string> replace;               // set: replacing, this is the replacement
    bool                       replace_active = false; // the caret is in the replace field

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
