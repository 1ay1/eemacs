#pragma once
// frame › ChildFrameView
//
// A small frame of Lisp's over the windows (a posframe: vertico's list, a
// documentation box): its window drawn as any other, in a bordered, shadowed
// box as many cells wide and tall as Lisp made it.

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/window.hpp>

namespace eemacs::gui {

struct ChildFrameView {
    Look          look{};
    const Window* window = nullptr;   ///< must outlive the call to view()
    int           width = 0, height = 0;   ///< in cells
    int           border = 1;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
