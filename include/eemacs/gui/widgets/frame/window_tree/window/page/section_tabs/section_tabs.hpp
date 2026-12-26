#pragma once
// Frame › WindowTree › Window › Page › SectionTabs
//
// The sections of a page as a segmented strip: Appearance · Editor · Window…
// The open one is raised; on a narrow column the padding gives way first.
// A segment is `PageTab{window, i}`.

#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct SectionTabs {
    Look                     look{};
    WindowId                 window{};
    std::vector<std::string> tabs;
    int                      current = 0;
    std::string              summary;   ///< one line under the strip, about the open section
    float                    width = 660;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
