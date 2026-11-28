#pragma once
// eemacs::ui — the whole widget tree in one include.
//
// include/eemacs/ui/ mirrors the widget tree; so does src/ui/:
//
//   core/      geometry · widget · chip · runs · text · glyphs · icons
//   face/      face (Emacs faces → theme slots) · themes (load-theme)
//   input/     target (typed hit targets) · pointer (gestures) · interaction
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

#include "core/chip.hpp"
#include "core/geometry.hpp"
#include "core/glyphs.hpp"
#include "core/icons.hpp"
#include "core/runs.hpp"
#include "core/text.hpp"
#include "core/widget.hpp"
#include "face/face.hpp"
#include "face/themes.hpp"
#include "frame/frame.hpp"
#include "input/interaction.hpp"
#include "input/pointer.hpp"
#include "input/target.hpp"
