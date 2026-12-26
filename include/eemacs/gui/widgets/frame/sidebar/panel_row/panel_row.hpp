#pragma once
// Frame › Sidebar › PanelRow
//
// One row of a side panel Lisp fills (git's changes, the outline, the
// debugger): a heading, a file with its tick box and git letter, a
// definition, a value that opens. `Act{panel_row, i}`; its tick box is
// `Act{panel_check, i}`.

#include <cstdint>

#include <eemacs/core/engine_view.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct PanelRow {
    using Row = eemacs::core::Snapshot::SidePanel::Row;

    Look          look{};
    std::uint16_t index = 0;
    Row           row{};
    float         width = 0;   ///< the panel's inner width

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
