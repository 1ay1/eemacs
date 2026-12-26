#pragma once
// Frame › WindowTree › Window › Page › Hero
//
// What a page is, at its top: the brand mark and a big title (the start
// page), or a compact badge beside the title (Settings, Extensions), and a
// line of purpose under it.

#include <optional>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct PageHero {
    Look                            look{};
    std::string                     title;
    std::string                     tagline;
    std::optional<mayag::dsl::Icon> badge;   ///< set: the compact header with this icon
    float                           width = 660;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
