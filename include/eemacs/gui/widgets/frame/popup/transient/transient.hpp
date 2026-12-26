#pragma once
// Frame › Popup › Transient
//
// A magit-style transient, docked above the echo area: a title, then groups
// side by side, each a heading over its suffixes. A suffix is a command
// (`c  Commit`) or an infix argument (`-a  Stage all  --all`) whose state is
// shown as on (accent) or off (faint). `target::TransientSuffix{i}`,
// numbered across groups in order.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Transient {
    struct Suffix {
        std::string         key;
        std::string         description;
        std::optional<bool> argument;   // infix on/off; nullopt ⇒ a command
        std::string         flag;       // "--all"
    };
    struct Group {
        std::string         heading;
        std::vector<Suffix> suffixes;
    };

    Look               look{};
    std::string        title;
    std::vector<Group> groups;
    float              dock_w = 0;   // the Frame sets it (docked full width)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
