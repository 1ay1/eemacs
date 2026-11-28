#pragma once
// Frame › Popup › Tooltip
//
// help-echo / eldoc-box: a small rounded card. The first line may be a
// title (a signature, a key); the body wraps to `max_width`.

#include <optional>
#include <string>
#include <vector>

#include "../../../core/widget.hpp"
#include "../../../face/face.hpp"

namespace eemacs::tui {

struct Tooltip : widget {
    std::optional<std::string> title;
    std::vector<std::string>   body;
    Face                       title_face = Face::popup_title;
    int                        max_width = 60;

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

} // namespace eemacs::tui
