#pragma once
// Frame › WindowTree › Window › Page › ExtensionRow
//
// One extension in the Extensions page's list: its name, version and where
// it comes from, a line about it, and what can be done with it (Install,
// Remove, use its theme, switch its mode on). Targets:
// `Act{Do::ext_select | ext_act | ext_extra, index}`.

#include <cstddef>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ExtensionRow {
    struct Extension {
        std::string name, version, summary, source;
        int         state = 0;    // 0 to install, 1 installed, 2 installing, 4 part of the editor
        int         extra = 0;    // 0 none, 1 a theme to use, 2 a switch
        bool        on = false;
    };

    Look        look{};
    std::size_t index = 0;
    Extension   extension{};
    bool        selected = false;   ///< the one the keys act on
    float       width = 660;

    static constexpr float kHeight = 60;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
