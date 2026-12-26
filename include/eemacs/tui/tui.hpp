#pragma once
// eemacs::tui — the whole widget tree in one include.
//
// include/eemacs/tui/ mirrors the widget tree; so does src/:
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

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/geometry.hpp>
#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/icons.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/face/face.hpp>
#include <eemacs/tui/face/themes.hpp>
#include <eemacs/tui/widgets/frame/frame.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/pointer.hpp>
#include <eemacs/tui/input/target.hpp>
