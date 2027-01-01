#pragma once
// eemacs::gui — the whole widget tree in one include.
//
// Everything drawn is a widget: an aggregate of props with a `view(Ctx)`
// (core/widget.hpp); cmake/widgets.cmake (the eemacs-widgets test) keeps it so. include/eemacs/gui/ is the widget tree, and src/gui/
// mirrors it file for file:
//
//   core/      the vocabulary: geometry · widget · target (typed node ids)
//              · look (metrics) · sheet (state-aware styles) · text
//   face/      face (Emacs faces → mayag named tokens) · themes (load-theme)
//   widgets/
//   ├── controls/                 leaves any widget may use (the design system)
//   │   ├── button/ · pill/       a worded button; a small one, a link, a section label
//   │   ├── icon_button/          a button that is only its icon
//   │   ├── chip/ · toggle_chip/  a clickable thing in a bar; a two-letter switch
//   │   ├── switch/ · choices/ · checkbox/     on or off; one of a few; a tick box
//   │   ├── input_caret/          the cursor of any field, as Settings draws it
//   │   ├── text_field/           InputLine (text, caret, selection) · TextField (framed)
//   │   ├── list_row/             the row every list is made of
//   │   ├── badge/                IconText · Dot · Badge (a letter, a tile, a pill)
//   │   ├── kbd/ · key_hint/      a key cap; a key cap and what it does
//   │   ├── key_chord/            a shortcut, a cap a key
//   │   ├── prose/                Markdown as a document: a file's preview, a hover card's body
//   │   ├── surface/              Surface (what floats) · Card · PanelHeader
//   │   ├── backdrop/             Backdrop (behind a palette) · Thumb (a list's place)
//   │   ├── brand_mark/           BrandMark · IconTile
//   │   ├── hairline/             the line between two things
//   │   ├── wash/                 a patch of colour at a place (a highlight, a guide, a band)
//   │   ├── matched_text/         a name with its matched letters set apart
//   │   └── resizer/              the edge two things share, dragged to size them
//   └── frame/                    Frame: the window
//       ├── menu_bar/ ── command_search/
//       ├── tab_bar/ ── workspace_tab/
//       ├── sidebar/              Sidebar ── tree_row/ · SidePanel ── panel_row/
//       ├── window_tree/          panes, split and resized
//       │   ├── split_view/       TreeNodeView (a window or a split) · SplitView (children in their shares)
//       │   ├── divider/          a Resizer between two panes
//       │   └── window/
//       │       ├── tab_line/ ── file_tab/
//       │       ├── header_line/
//       │       ├── text_area/ ── text_line/ · selection/ · caret/ · extra_caret/ · squiggle/ · inline_image/ ·
//       │       │                 sideline/ · sticky/ · sideways_bar/ · scroll_bar/ · gutter/ ── lisp_mark/ ·
//       │       │                 minimap/ ── minimap_bars/
//       │       ├── find_page/ ── match_line/
//       │       ├── mode_line/ ── format_line/
//       │       ├── markdown/     a Markdown file as a document
//       │       ├── picture/      a picture's file, zoomed and moved about
//       │       ├── terminal/     a program's terminal
//       │       └── page/         Welcome, Settings, Extensions
//       │           ├── hero/ · action_card/ · recent_row/ · search_box/
//       │           ├── section_tabs/ · extension_row/ · footer/
//       │           └── setting_row/ ── theme_grid/
//       ├── child_frame/          a posframe: a Window in a raised box
//       ├── echo_area/            the bottom bar
//       │   ├── dock/ · key_caps/ · status/ · lisp_lines/
//       │   └── minibuffer/ · completions/ ── candidate/
//       └── popup/                what floats: the overlay layer
//           ├── menu/ ── menu_item/ · completion_popup/ ── popup_item/
//           ├── chooser/ ── choice_card/ · palette/ · find_bar/
//           ├── which_key/ · transient/ · tooltip/
//           └── drop_zone/ · drag_ghost/     a drag in flight: where it would land, what is dragged
//
// How a widget looks in each state (rest, hover, pressed, selected, off) is
// stated once, in core/sheet.hpp; how big it is comes from the Look's tokens
// (row_h, control_h, pad, gap, sp()), which Settings › Density scales.

#include <eemacs/gui/core/command_icon.hpp>
#include <eemacs/gui/core/geometry.hpp>
#include <eemacs/gui/core/doc_page.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>
#include <eemacs/gui/widgets/controls/button/button.hpp>
#include <eemacs/gui/widgets/controls/checkbox/checkbox.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/choices/choices.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/input_caret/input_caret.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>
#include <eemacs/gui/widgets/controls/key_chord/key_chord.hpp>
#include <eemacs/gui/widgets/controls/key_hint/key_hint.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>
#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>
#include <eemacs/gui/widgets/controls/pill/pill.hpp>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>
#include <eemacs/gui/widgets/controls/resizer/resizer.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/switch/switch.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>
#include <eemacs/gui/widgets/controls/toggle_chip/toggle_chip.hpp>
#include <eemacs/gui/widgets/controls/wash/wash.hpp>
#include <eemacs/gui/widgets/frame/child_frame/child_frame.hpp>
#include <eemacs/gui/widgets/frame/echo_area/completions/candidate/candidate.hpp>
#include <eemacs/gui/widgets/frame/echo_area/completions/completions.hpp>
#include <eemacs/gui/widgets/frame/echo_area/dock/dock.hpp>
#include <eemacs/gui/widgets/frame/echo_area/echo_area.hpp>
#include <eemacs/gui/widgets/frame/echo_area/host_chip/host_chip.hpp>
#include <eemacs/gui/widgets/frame/echo_area/key_caps/key_caps.hpp>
#include <eemacs/gui/widgets/frame/echo_area/lisp_lines/lisp_lines.hpp>
#include <eemacs/gui/widgets/frame/echo_area/minibuffer/minibuffer.hpp>
#include <eemacs/gui/widgets/frame/echo_area/status/status.hpp>
#include <eemacs/gui/widgets/frame/frame.hpp>
#include <eemacs/gui/widgets/frame/menu_bar/command_search/command_search.hpp>
#include <eemacs/gui/widgets/frame/menu_bar/menu_bar.hpp>
#include <eemacs/gui/widgets/frame/popup/chooser/choice_card/choice_card.hpp>
#include <eemacs/gui/widgets/frame/popup/chooser/chooser.hpp>
#include <eemacs/gui/widgets/frame/popup/completion_popup/completion_popup.hpp>
#include <eemacs/gui/widgets/frame/popup/completion_popup/popup_item/popup_item.hpp>
#include <eemacs/gui/widgets/frame/popup/drag_ghost/drag_ghost.hpp>
#include <eemacs/gui/widgets/frame/popup/drop_zone/drop_zone.hpp>
#include <eemacs/gui/widgets/frame/popup/find_bar/find_bar.hpp>
#include <eemacs/gui/widgets/frame/popup/menu/menu.hpp>
#include <eemacs/gui/widgets/frame/popup/menu/menu_item/menu_item.hpp>
#include <eemacs/gui/widgets/frame/popup/palette/palette.hpp>
#include <eemacs/gui/widgets/frame/popup/popup.hpp>
#include <eemacs/gui/widgets/frame/popup/tooltip/tooltip.hpp>
#include <eemacs/gui/widgets/frame/popup/transient/transient.hpp>
#include <eemacs/gui/widgets/frame/popup/which_key/which_key.hpp>
#include <eemacs/gui/widgets/frame/sidebar/panel_row/panel_row.hpp>
#include <eemacs/gui/widgets/frame/sidebar/side_panel/side_panel.hpp>
#include <eemacs/gui/widgets/frame/sidebar/sidebar.hpp>
#include <eemacs/gui/widgets/frame/sidebar/tree_row/tree_row.hpp>
#include <eemacs/gui/widgets/frame/tab_bar/tab_bar.hpp>
#include <eemacs/gui/widgets/frame/tab_bar/workspace_tab/workspace_tab.hpp>
#include <eemacs/gui/widgets/frame/window_tree/divider/divider.hpp>
#include <eemacs/gui/widgets/frame/window_tree/split_view/split_view.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/app_bar/app_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/find_page/find_page.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/find_page/match_line/match_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/header_line/header_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/markdown/markdown.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/format_line/format_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/action_card/action_card.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/extension_row/extension_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/footer/footer.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/hero/hero.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/page.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/recent_row/recent_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/search_box/search_box.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/section_tabs/section_tabs.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/setting_row/setting_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/file_tab/file_tab.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/tab_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/terminal/terminal.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/caret/caret.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/extra_caret/extra_caret.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/gutter.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/lisp_mark/lisp_mark.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/inline_image/inline_image.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap_bars/minimap_bars.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/selection/selection.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideline/sideline.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideways_bar/sideways_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/squiggle/squiggle.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sticky/sticky.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_area.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_line/text_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/web_bar/web_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media_panel/media_panel.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/time_line/time_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages_panel/pages_panel.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/table/table.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/window.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window_tree.hpp>
