#pragma once
// eemacs::app — a web page's gradients that are more than a straight ramp
// (conic, radial, repeating, see-through ones), made as pictures. The text is
// web-paint.el's: "gradient KIND AGAIN W H ANGLE CX CY RX RY (COLOUR AT)...".

#include <string_view>

#include <mayag/render/draw_list.hpp>

namespace eemacs::app {

/// `spec` at `w` x `h` pixels. Pure: any thread.
[[nodiscard]] mayag::ImageData decode_gradient(std::string_view spec, int w, int h);

} // namespace eemacs::app
