#pragma once
// eemacs::gui — the whole widget tree in one include.
//
// include/eemacs/gui/ mirrors the widget tree; so does src/:
//
//   core/      geometry · widget · target (typed node ids) · look (metrics)
//              · sheet (state-aware styles) · text (fontified snapshot) · matched
//   face/      face (Emacs faces → mayag named tokens) · themes (load-theme)
//   frame/
//   ├── menu_bar/
//   ├── tab_bar/
//   ├── window_tree/
//   │   ├── divider/
//   │   └── window/
//   │       ├── tab_line/
//   │       ├── header_line/
//   │       ├── text_area/
//   │       │   ├── gutter/
//   │       │   └── scroll_bar/
//   │       └── mode_line/
//   ├── echo_area/
//   │   ├── minibuffer/
//   │   └── completions/
//   └── popup/
//       ├── menu/ · completion_popup/ · which_key/ · transient/ · tooltip/

#include "core/geometry.hpp"
#include "core/look.hpp"
#include "core/matched.hpp"
#include "core/sheet.hpp"
#include "core/target.hpp"
#include "core/text.hpp"
#include "core/widget.hpp"
#include "face/face.hpp"
#include "frame/frame.hpp"
