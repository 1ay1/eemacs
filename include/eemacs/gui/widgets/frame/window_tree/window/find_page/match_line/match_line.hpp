#pragma once
// frame › window_tree › window › find_page › MatchLine
//
// One found line on the Find in Project page: its text with each match
// marked; and, when a replacement is being tried, the match struck out with
// what would take its place beside it.

#include <string>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct MatchLine {
    Look                                         look{};
    const eemacs::core::Snapshot::FindPage::Row* row = nullptr;   ///< must outlive the call to view()
    const std::string*                           with = nullptr;  ///< the replacement being tried (null: none)
    bool                                         selected = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
