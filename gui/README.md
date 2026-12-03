# eemacs — GUI

The GPU frontend, in type-driven C++26 on [mayag](https://github.com/1ay1/mayag).
Same widget tree as the TUI, drawn in pixels: SDF shapes, real font shaping, springs,
Vulkan/Wayland (software headless).

```
include/ src/   eemacs::gui   the widgets (one small TU each); no engine, no app state
app/editor/     eemacs::app   the editor window: model, view, input routing;
                              backend.{hpp,cpp} is its link to elispp (VISION.md)
app/main.cpp    eemacs        the app (app/launch.cpp: one command, -nw, detach); app/snap.cpp: headless frames
```

Built from the top-level project (`cmake -S . -B build -G Ninja && ninja -C build`):

```sh
build/bin/eemacs ~/code/project              # open a folder (or FILE...); -nw for this terminal
build/bin/eemacs --bench                     # the widget bench: every widget on sample buffers, no Lisp
cmake --install build --prefix ~/.local      # `eemacs` on PATH and in the app launcher
build/bin/eemacs-gui-snap out 1440 900 live  # the real engine, rendered headlessly (+ live-mx, live-find)
build/bin/eemacs-gui-snap out 1440 900 all   # every bench scene → out/*.png + layout audit + a11y
build/bin/eemacs-gui-tests                   # gestures, pixels, layout audit, contrast, the engine link
```

The editor never fakes editing: every buffer, window and key is Lisp's.
Without an Emacs `lisp/` tree for elispp, `eemacs-gui` says so and exits.

## The widget tree is the file tree

```
include/eemacs/gui/                      (src/ mirrors it, one small TU per widget)
├── core/    geometry · widget · target (typed node ids) · look (measured metrics)
│            · sheet (state-aware styles) · text (fontified snapshot) · matched
├── face/    face (Emacs faces → mayag named tokens) · themes (palettes → faces)
└── frame/                               Frame
    ├── menu_bar/                        ├── MenuBar (+ M-x command pill)
    ├── tab_bar/                         ├── TabBar
    ├── window_tree/                     ├── WindowTree ::= Window | Split[WindowNode]
    │   ├── divider/                     │   ├── Divider (drag to resize, dbl-click to balance)
    │   └── window/                      │   └── Window
    │       ├── tab_line/                │       ├── TabLine (overflow folds into +N)
    │       ├── header_line/             │       ├── HeaderLine (crumbs collapse to fit)
    │       ├── text_area/               │       ├── TextArea (pixel scroll, region, sideline)
    │       │   ├── gutter/              │       │   ├── Gutter (VCS bars, diag dots, numbers)
    │       │   └── scroll_bar/          │       │   └── ScrollBar (overview ruler)
    │       └── mode_line/               │       └── ModeLine (segments drop by priority)
    ├── echo_area/                       ├── EchoArea ::= Idle | Message | Prompt
    │   ├── minibuffer/                  │   ├── Minibuffer
    │   └── completions/                 │   └── Completions (vertico + marginalia + orderless)
    └── popup/                           └── [Float{Popup, Anchor}]  (mayag overlay layer)
        ├── menu/ completion_popup/          Menu | CompletionPopup (corfu + popupinfo) |
        └── which_key/ transient/ tooltip/   WhichKey | Transient | Tooltip
```

## Design rules

- **A widget is a value**: props + `Node view(const Ctx&) const`. No state, no globals, no
  literal colours. Hover/press looks are *declared* (`hovered(...)`, `pressed(...)`,
  `group_hovered(...)`) and the mayag cascade resolves and springs between them.
- **Faces are named tokens**, bound once at the root (and on each overlay). A theme is a
  palette; every face is derived from it and lifted to WCAG targets with `legible()`,
  then audited in tests. Switching theme restyles every token with no view rebuild.
- **Mouse targets are typed**: a node's mayag id *is* `encode(Target)`; gestures
  (`Clicked{count}`, `Pressed`, `Dragged{travel}`, `Scrolled`, `Left`) decode back to a
  `std::variant` and are handled by exhaustive visits.
- **Measured, never guessed**: the code cell width comes from the real monospace face;
  the chrome sizes itself from the window's measured width; scroll/split geometry lives
  in measurement cells (`ScrollState`, `Tracked`) that layout writes and update reads.
- **Verified headlessly**: every scene audits clean (`layout::audit`) at several sizes,
  and tests sample the framebuffer to prove faces reach the pixels.
