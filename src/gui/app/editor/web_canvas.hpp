#pragma once
// eemacs::app — <canvas>: what a page's scripts draw, as pixels, in the tab's
// own process. web-canvas.el records the calls and hands them over in one go;
// here they are carried out on a bitmap kept by the canvas's number.

#include <string>
#include <vector>

#include <eemacs/elisp/engine.hpp>

namespace eemacs::app {

/// Carry out `ops` on canvas `id`, then answer `ask`: "" nothing, "file PATH"
/// write it there whole ("W H\n" and RGBA rows), "read X Y W H" its RGBA
/// bytes, "png" a PNG of it, "drop" forget it.
[[nodiscard]] std::string web_canvas(int id, const std::vector<eemacs::elisp::CanvasOp>& ops, const std::string& ask);

} // namespace eemacs::app
