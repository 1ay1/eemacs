#pragma once
// Frame › WindowTree › Window › WebBar
//
// The bar over a web page: back, forward, reload, the address (a click asks
// for another, or for words to search), the reader, the system's browser and
// the rest in a menu. `PaneAct{window, web_…}`; Lisp does it (eemacs-web.el).

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct WebBar {
    WindowId    window{};
    Look        look{};
    std::string url;
    bool        back = false, forward = false;   ///< there is a page that way
    bool        loading = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
