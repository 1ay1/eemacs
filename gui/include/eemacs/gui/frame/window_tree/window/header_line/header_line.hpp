#pragma once
// Frame › WindowTree › Window › HeaderLine
//
// breadcrumb-mode in the header line:  eemacs › src › ui ›  text.cpp › ƒ render
// Crumbs are `target::HeaderCrumb{window, i}` (dirs → dired, leaf → imenu).

#include <optional>
#include <string>
#include <vector>

#include "../../../../core/look.hpp"
#include "../../../../core/widget.hpp"

namespace eemacs::gui {

struct HeaderLine {
    WindowId                   window{};
    Look                       look{};
    std::vector<std::string>   dirs;
    std::string                file;
    std::optional<std::string> symbol;
    bool                       active = true;
    float                      avail = 1e9f;   // window width: outer dirs collapse to fit

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
