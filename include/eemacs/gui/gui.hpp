#pragma once
// eemacs::gui — the whole widget tree in one include.
//
// Everything drawn is a widget: an aggregate of props with a `view(Ctx)`
// (core/widget.hpp). include/eemacs/gui/ is the widget tree, and src/gui/
// mirrors it file for file:
//
//   core/      the vocabulary: geometry · widget · target (typed node ids)
//              · look (metrics) · sheet (state-aware styles) · text · matched
//   face/      face (Emacs faces → mayag named tokens) · themes (load-theme)
//   widgets/
//   ├── controls/                 leaves any widget may use (the design system)
//   │   ├── button/ · pill/       a worded button; a small one, a link, a section label
//   │   ├── icon_button/          a button that is only its icon
//   │   ├── chip/ · toggle_chip/  a clickable thing in a bar; a two-letter switch
//   │   ├── switch/ · choices/ · checkbox/     on or off; one of a few; a tick box
//   │   ├── text_field/           InputLine (text, caret, selection) · TextField (framed)
//   │   ├── list_row/             the row every list is made of
//   │   ├── badge/                IconText · Dot · Badge (a letter, a tile, a pill)
//   │   ├── kbd/ · key_hint/      a key cap; a key cap and what it does
//   │   ├── prose/                Markdown as a document: a file's preview, a hover card's body
//   │   ├── surface/              Surface (what floats) · Card · PanelHeader
//   │   ├── backdrop/             Backdrop (behind a palette) · Thumb (a list's place)
//   │   ├── brand_mark/           BrandMark · IconTile
//   │   ├── hairline/             the line between two things
//   │   └── resizer/              the edge two things share, dragged to size them
//   └── frame/                    Frame: the window
//       ├── menu_bar/ ── command_search/
//       ├── tab_bar/ ── workspace_tab/
//       ├── sidebar/              Sidebar ── tree_row/ · SidePanel ── panel_row/
//       ├── window_tree/          panes, split and resized
//       │   ├── divider/          a Resizer between two panes
//       │   └── window/
//       │       ├── tab_line/ ── file_tab/
//       │       ├── header_line/
//       │       ├── text_area/ ── text_line/ · selection/ · caret/ · sideline/ · sticky/ · gutter/ · minimap/ · scroll_bar/
//       │       ├── mode_line/
//       │       ├── markdown/     a Markdown file as a document
//       │       ├── terminal/     a program's terminal
//       │       └── page/         Welcome, Settings, Extensions
//       │           ├── hero/ · action_card/ · recent_row/ · search_box/
//       │           ├── section_tabs/ · extension_row/ · footer/
//       │           └── setting_row/ ── theme_grid/
//       ├── echo_area/            the bottom bar
//       │   ├── dock/ · key_caps/ · status/
//       │   └── minibuffer/ · completions/ ── candidate/
//       └── popup/                what floats: the overlay layer
//           ├── menu/ ── menu_item/ · completion_popup/ ── popup_item/
//           ├── chooser/ ── choice_card/ · palette/ · find_bar/
//           └── which_key/ · transient/ · tooltip/
//
// How a widget looks in each state (rest, hover, pressed, selected, off) is
// stated once, in core/sheet.hpp; how big it is comes from the Look's tokens
// (row_h, control_h, pad, gap, sp()), which Settings › Density scales.

#include <eemacs/gui/core/geometry.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/matched.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/frame/frame.hpp>
