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
    │       └── mode_line/               │       └── ModeLine (responsive segments)
    ├── echo_area/                       ├── EchoArea ::= Idle | Message | Prompt
    │   ├── minibuffer/                  │   ├── Minibuffer
    │   └── completions/                 │   └── Completions (vertico + marginalia + orderless)
    └── popup/                           └── [Layer{Popup, Anchor}]  (floating)
        ├── menu/ completion_popup/          Menu | CompletionPopup (corfu) |
        └── which_key/ transient/ tooltip/   WhichKey | Transient | Tooltip
```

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
