#pragma once
// frame › window_tree › SplitView, TreeNodeView
//
// The window tree as widgets. TreeNodeView is one node of it: a window, or
// a split. SplitView is a split: its children side by side (or stacked) in
// their shares of the room, a Divider between each two to drag.

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Split;
struct WindowNode;

struct TreeNodeView {
    const WindowNode* node = nullptr;   ///< must outlive the call to view()
    Look              look{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct SplitView {
    const Split* split = nullptr;       ///< must outlive the call to view()
    Look         look{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
