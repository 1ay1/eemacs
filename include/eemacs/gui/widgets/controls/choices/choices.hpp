#pragma once
// controls › Choices
//
// One of a few: a strip of segments, the chosen one raised. A choice may be
// a word or a dot of a colour (an accent). More than fit one line wrap onto
// the next, each line its own strip, so a long list is never squeezed.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Choices {
    struct Option {
        std::string        label;
        std::optional<Rgb> color;    ///< set: a dot of this colour, the label only for assistive tools
        Target             target;   ///< what choosing it is
    };

    Look                look{};
    std::vector<Option> options;
    int                 chosen = -1;     ///< an index into `options`
    bool                locked = false;  ///< shown, but nothing can be chosen
    float               max_w = 600;     ///< a line holds this much

    [[nodiscard]] Node view(const Ctx& c) const;
    /// How wide view() comes out (its widest line): the row lays its text out beside it.
    [[nodiscard]] float width(const Ctx& c) const;
};

} // namespace eemacs::gui
