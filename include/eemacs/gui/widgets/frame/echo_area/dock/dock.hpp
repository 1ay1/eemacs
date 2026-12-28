#pragma once
// Frame › EchoArea › Dock
//
// The panel switches at the left of the bottom bar (Zed's dock buttons):
// the project panel, git, the outline, the debugger, search, the terminal.
// The one whose panel is open is lit. Each is `Act{Do::…, 0}`.

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Dock {
    Look look{};
    int  open = 0;   ///< 0 none, 1 files, 2 git, 3 outline, 4 the debugger; +16 while the terminal panel is shown, +32 when a program in one that isn't wants the person

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
