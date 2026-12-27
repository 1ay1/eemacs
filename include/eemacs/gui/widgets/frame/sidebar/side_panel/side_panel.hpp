#pragma once
// Frame › SidePanel
//
// The dock's other panels, filled by Lisp (Snapshot::SidePanel): what changed
// in git, with a tick box a file and the commit / push buttons under them; a
// file's outline. It takes the project panel's place and width.
//
// Targets: `Act{panel_row, i}`, `Act{panel_check, i}` (a row's tick box),
// `Act{panel_button, i}`.

#include <memory>

#include <mayag/mayag.hpp>

#include <eemacs/core/engine_view.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct SidePanel {
    Look                                look{};
    eemacs::core::Snapshot::SidePanel   panel;
    std::shared_ptr<mayag::ScrollState> scroll;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
