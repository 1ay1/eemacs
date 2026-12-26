#pragma once
// Frame › Popup › Transient
//
// A magit-style transient: a title, then groups laid out side by side,
// each a heading and its suffixes. A suffix is a command (`c  Commit`) or
// an infix argument (`-a  --all`) whose on/off state is shown. Suffixes
// are `target::TransientSuffix{i}`, numbered across groups in order.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Transient : widget {
    struct Suffix {
        std::string         key;
        std::string         description;
        std::optional<bool> argument;   // infix: on/off; nullopt ⇒ a command
    };
    struct Group {
        std::string         heading;
        std::vector<Suffix> suffixes;
    };

    std::string        title;
    std::vector<Group> groups;
    int                width = 80;   // set by the Frame (bottom-anchored)
    Interaction        ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

} // namespace eemacs::tui
