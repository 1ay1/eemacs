#pragma once
// frame › window_tree › window › text_area › InlineImage
//
// A picture in the text (insert-image, put-image, svg.el), where its text
// was and as large as it needs. Until it is decoded (off the UI thread), an
// empty frame of its size holds its place.

#include <cstdint>

#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct InlineImage {
    std::uint32_t handle = 0;   ///< its texture (0: not decoded yet)
    mayag::Vec2   at{};         ///< its corner, in the text area
    mayag::Vec2   size{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
