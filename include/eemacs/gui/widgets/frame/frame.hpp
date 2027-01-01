#pragma once
// Frame — the root widget.
//
//     Frame
//     ├── MenuBar?
//     ├── TabBar?
//     ├── WindowTree ── Split* ── Window ── TabLine? · HeaderLine? · TextArea · ModeLine
//     │                                                            └ Gutter · text · ScrollBar
//     ├── EchoArea ── Minibuffer · Completions?
//     └── [Float]  ── Menu | CompletionPopup | WhichKey | Transient | Tooltip   (overlay layer)
//
// The Frame is where the theme enters the tree (faces bound at the root and
// on every overlay, which mayag lays out as a separate layer) and where the
// frame's metrics (Look) are measured once and handed to every child.

#include <optional>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/echo_area/echo_area.hpp>
#include <eemacs/gui/widgets/frame/menu_bar/menu_bar.hpp>
#include <eemacs/gui/widgets/frame/popup/popup.hpp>
#include <eemacs/gui/widgets/frame/sidebar/side_panel/side_panel.hpp>
#include <eemacs/gui/widgets/frame/sidebar/sidebar.hpp>
#include <eemacs/gui/widgets/frame/tab_bar/tab_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window_tree.hpp>

namespace eemacs::gui {

struct Frame {
    const EmacsTheme*      theme = &themes::eemacs_mocha;
    std::optional<MenuBar> menu_bar;
    std::optional<TabBar>  tab_bar;
    std::optional<SidePanel> panel;   // git or the outline, in the project panel's place
    std::optional<Sidebar> sidebar;   // project panel, left of the windows (hidden when narrow)
    WindowTree             windows{};
    std::shared_ptr<MediaState> stage;     // a film that has the whole window: only it is shown, and a question asked
    WindowId               stage_of{};
    std::optional<Picture> picture_stage;  // a picture that has it
    EchoArea               echo{};
    std::vector<Float>     floats;
    /// Lisp's child frames (posframe, corfu ...): a bare window placed at a
    /// cell offset from the windows' area, in stacking order.
    struct ChildFrame {
        Window window;
        int    left = 0, top = 0, width = 0, height = 0, border = 1;
        /// Where it goes, in pixels from window `over`'s text column (the
        /// frontend's own layout of Lisp's anchor window); unset: at (left,
        /// top) cells from the frame root.
        std::optional<WindowId>    over;
        mayag::Vec2                at{};
    };
    std::vector<ChildFrame> child_frames;
    bool                   plain = false;   // beginner wording (Look::plain) everywhere
    Look::Prefs            prefs{};         // the user's sizes, corners, caret (Settings › Appearance)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
