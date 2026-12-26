#pragma once
// Frame › WindowTree › Window › AppBar
//
// The bar over one of Emacs's own apps (mail, the calculator, the calendar,
// a comparison...): what it does, as buttons. Lisp says which (eemacs-app-bar.el)
// and does it: `AppAct{window, i}`. What doesn't fit is in a menu at the end
// (`AppAct{window, kMenu}`).

#include <cstdint>
#include <string>
#include <vector>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct AppBar {
    using Item = eemacs::core::WindowView::AppButton;
    WindowId          window{};
    Look              look{};
    std::vector<Item> items;
    float             avail = 0;   ///< the pane's width

    static constexpr std::uint8_t kMenu = 0xFF;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
