# eemacs — TUI

The terminal frontend, in type-driven C++26 on [maya](https://github.com/agentty-org/maya)
(`namespace eemacs::tui`, target `eemacs::tui`). This stage is **the UI only**: every widget
an Emacs frame needs, driven by a demo model.

Built from the top-level project (maya is `third_party/maya`):

```sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja && ninja -C build
build/bin/eemacs-tui                        # interactive
build/bin/eemacs-tui-snap 120 34 all        # headless render of every scene
build/bin/eemacs-tui-tests                  # gesture machine, codecs, tree algebra, paint/hit agreement
python3 tools/pty_smoke.py                  # drives the real binary in a private pty
```

## The widget tree is the file tree

```
include/eemacs/tui/                      (src/tui/ mirrors it, one small TU per widget; src/tui/app/ is the program)
├── core/    geometry · widget · chip · runs · text · glyphs · icons
├── face/    face (Emacs faces → maya theme slots) · themes (load-theme)
├── input/   target (typed hit targets) · pointer (gestures) · interaction
└── widgets/frame/                       Frame
    ├── menu_bar/                        ├── MenuBar
    ├── tab_bar/                         ├── TabBar
    ├── window_tree/                     ├── WindowTree ::= Window | Split[WindowNode]
    │   ├── divider/                     │   ├── Divider (draggable)
    │   └── window/                      │   └── Window
    │       ├── tab_line/                │       ├── TabLine
    │       ├── header_line/             │       ├── HeaderLine (breadcrumbs)
    │       ├── text_area/               │       ├── TextArea
    │       │   ├── gutter/              │       │   ├── Gutter (fringe + line numbers)
    │       │   └── scroll_bar/          │       │   └── ScrollBar (overview marks)
    │       ├── document/                │       ├── Document (a Markdown preview, instead of the text)
    │       └── mode_line/               │       └── ModeLine (responsive segments)
    ├── echo_area/                       ├── EchoArea ::= Idle | Message | Prompt
    │   ├── minibuffer/                  │   ├── Minibuffer
    │   └── completions/                 │   └── Completions (vertico + marginalia + orderless)
    └── popup/                           └── [Layer{Popup, Anchor}]  (floating)
        ├── menu/ completion_popup/          Menu | CompletionPopup (corfu) |
        └── which_key/ transient/ tooltip/   WhichKey | Transient | Tooltip
```

## Markdown preview

Ctrl+K V shows a Markdown file as a document beside its text, "Preview" in the command palette
in its place (Ctrl+Shift+V too, in a terminal with the kitty keyboard protocol). `core::markdown::parse` gives the
blocks, `document/layout` turns them into rows of cells (a pure function of blocks, width and folds),
and `DocState` keeps both until the text or the width changes; only the visible rows are drawn.

A Mermaid diagram is drawn in letters by `core::diagram_letters` (`src/core/diagram_letters*.cpp`): the
kinds hand over what they read (`Sketch`, `Talk`, `Bars`), the layout of the GUI's drawing places the boxes,
and each line is led round them on whole cells, with as few turns and crossings as it can have. Where a
diagram is too wide its texts are wrapped, then it goes down instead of across. What still doesn't fit, or is
of another kind (timelines, git graphs, quadrants ...), is shown as its text.
Arrows, Page Up/Down, Space, Home and End scroll; Tab goes through links, task boxes and folds, and
Enter follows, ticks or opens the one it is on. A click does the same; a double click goes to the text.

A CSV or TSV file is a table (`table/`, over `core::SheetView`): arrows, Page Up/Down, Home and End move, Shift
selects, Enter edits a cell, Ctrl+C copies; a click on a name sorts, the wheel with Shift goes sideways.

## Design rules

- **A widget is a value.** An aggregate of props + `Element view() const`; it holds no mutable
  state and reads no globals. Hover/press state is a prop (`Interaction`) like any other.
- **Sum types for sums.** Echo area state, popups, anchors, menu entries, check marks, mouse
  targets and gestures are `std::variant`s, so every consumer is an exhaustive visit.
- **No literal colours.** Widgets name a `Face`; faces are maya `ThemeSlot`s, late-bound at
  paint time. `maya::app_set_theme` repaints everything (a `static_assert` enforces it).
- **Mouse is first class.** Each clickable cell is tagged with a typed `Target`; maya records
  the painted rect, so hit-testing is correct by construction. `Target ↔ HitId` is a generic,
  compile-time-verified isomorphism (C++26 structured-binding packs). `Pointer` turns raw SGR
  reports into `Press/Click/Drag/Wheel/Hover` with multi-click, drag capture, local
  coordinates, and OSC 22 pointer shapes.
