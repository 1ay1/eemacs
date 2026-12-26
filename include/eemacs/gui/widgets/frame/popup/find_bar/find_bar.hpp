#pragma once
// Frame › Popup › FindBar
//
// Find and replace in the file, the way Zed and VS Code show it: a small bar
// over the top-right corner of the editor, with the search field, the match
// count ("3 of 12"), the options, and under it the field that replaces with
// Replace / Replace All. The arrow at its left shows and hides that row; a
// click in a field puts the typing there. It draws Lisp's isearch state
// (lisp/keys/eemacs-keys-maps.el); the keys are Lisp's.

#include <optional>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct FindBar {
    Look                       look{};
    std::string                query;
    int                        cursor = 0;            // code points into the active field
    int                        mark = -1;             // the other end of what is selected there (-1: nothing)
    int                        current = 0, total = 0;   // the match count (0 of 0: none)
    bool                       failing = false;        // typed, and nothing matches
    bool                       match_case = false, whole_word = false, regexp = false;
    std::optional<std::string> replace;               // set: replacing, this is the replacement
    bool                       replace_active = false; // the caret is in the replace field
    bool                       asking = false;         // query-replace asks at each match: Replace / Skip / All answer it
    bool                       in_selection = false;   // kept to the lines that were selected
    std::string                note;                   // said where the count is, when nothing is left to find: "12 replaced"
    bool                       plain_text = false;     // what is searched is no buffer (a terminal's output): case is its one option

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
