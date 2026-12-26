#pragma once
// Frame › WindowTree › Window › HeaderLine
//
// breadcrumb-mode / which-function in the header line:
//     src › ui › core ›  text.cpp › λ fontify_lisp
// Each crumb is `target::HeaderCrumb{window, i}` (click to dired that dir,
// or imenu on the leaf).

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct HeaderLine : widget {
    WindowId                   window{};
    std::vector<std::string>   dirs;
    std::string                file;
    std::optional<std::string> symbol;
    bool                       active = true;
    Interaction                ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
