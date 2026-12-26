#pragma once
// Frame › Popup › Tooltip
//
// help-echo / eldoc-box: a small rounded card. The first lines may be a
// title (a signature, a key); title and body wrap at word boundaries to
// `max_width`; an optional footer closes it in a quiet face ("eldoc").

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/face/face.hpp>

namespace eemacs::tui {

struct Tooltip : widget {
    std::optional<std::string> title;
    std::vector<std::string>   body;
    std::string                footer;   // a quiet last line: "eldoc", a hint
    Face                       title_face = Face::popup_title;
    int                        max_width = 60;

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

/// `s` broken at spaces into lines of at most `cols` columns (a word longer
/// than that gets a line to itself, ellipsized when drawn).
[[nodiscard]] std::vector<std::string> wrap_words(std::string_view s, int cols);

} // namespace eemacs::tui
