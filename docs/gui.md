# eemacs — GUI

The GPU frontend, in type-driven C++26 on [mayag](https://github.com/1ay1/mayag).
Same widget tree as the TUI, drawn in pixels: SDF shapes, real font shaping, springs,
Vulkan/Wayland (software headless).

```
include/eemacs/gui/, src/gui/{core,face,frame}/
                    eemacs::gui   the widgets (one small TU each); no engine, no app state
src/gui/app/editor/ eemacs::app   the editor window: model, view, input routing;
                                  backend.{hpp,cpp} is its link to elispp (VISION.md)
src/gui/app/main.cpp  eemacs      the app (launch.cpp: one command, -nw, detach); snap.cpp: headless frames
tests/gui/                        unit tests, the acceptance run, benches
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

Everything drawn is a widget — props and a `view(Ctx)` — and a widget's folder
holds the widgets it is made of. `src/gui/` mirrors `include/eemacs/gui/` file
for file, one small translation unit a widget.

```
include/eemacs/gui/
├── core/    the vocabulary: geometry · widget · target (typed node ids) · look
│            (measured metrics) · sheet (state-aware styles) · text · matched
├── face/    face (Emacs faces → mayag named tokens) · themes (palettes → faces)
└── widgets/
    ├── controls/                        the design system: leaves any widget may use
    │   ├── button/ pill/                Button · Pill · Link · SectionLabel
    │   ├── icon_button/ chip/ toggle_chip/      IconButton · Chip · ToggleChip
    │   ├── switch/ choices/ checkbox/   Switch · Choices (words or colour dots) · Checkbox
    │   ├── text_field/                  InputLine (text, caret, selection) · TextField
    │   ├── list_row/                    ListRow: the row every list is made of
    │   ├── badge/ kbd/ key_hint/        IconText · Dot · Badge · Kbd · KeyHint
    │   ├── prose/                       Prose: Markdown as a document (a page, a hover card)
    │   ├── surface/ backdrop/           Surface · Card · PanelHeader · Backdrop · Thumb
    │   ├── brand_mark/ hairline/        BrandMark · IconTile · Hairline
    │   └── resizer/                     Resizer: the edge two things share, dragged to size them
    └── frame/                           Frame
        ├── menu_bar/                    ├── MenuBar ── CommandSearch
        ├── tab_bar/                     ├── TabBar ── WorkspaceTab*
        ├── sidebar/                     ├── Sidebar ── TreeRow* | SidePanel ── PanelRow* · Resizer
        ├── window_tree/                 ├── WindowTree ::= Window | Split[WindowNode]
        │   ├── divider/                 │   ├── Divider (a Resizer between panes; dbl-click balances)
        │   └── window/                  │   └── Window
        │       ├── tab_line/            │       ├── TabLine ── FileTab* (overflow folds into +N)
        │       │   └── file_tab/        │       │
        │       ├── header_line/         │       ├── HeaderLine (crumbs collapse to fit)
        │       ├── text_area/           │       ├── TextArea (pixel scroll, region, overlays)
        │       │   ├── text_line/ caret/ sideline/      TextLine · Caret · Sideline · LineNote
        │       │   ├── selection/       │       │   ├── Selection (one shape: outer corners round, inner ones eased)
        │       │   ├── sticky/          │       │   ├── StickyLines (the lines that open the blocks you are in, pinned)
        │       │   ├── minimap/         │       │   ├── Minimap (the file in miniature: one canvas, press or drag to go)
        │       │   ├── gutter/          │       │   ├── Gutter (VCS bars, diag dots, numbers)
        │       │   └── scroll_bar/      │       │   └── ScrollBar (overview ruler)
        │       ├── markdown/            │       ├── Markdown (a file as a document)
        │       ├── terminal/            │       ├── Terminal (a program's cells)
        │       ├── page/                │       ├── Page (Welcome, Settings, Extensions)
        │       │   ├── hero/ action_card/ recent_row/ search_box/ section_tabs/
        │       │   ├── extension_row/ footer/
        │       │   └── setting_row/ ── theme_grid/      SettingRow ── Switch | Choices | ThemeGrid
        │       └── mode_line/           │       └── ModeLine (segments drop by priority)
        ├── echo_area/                   ├── EchoArea ::= Idle | Message | Prompt
        │   ├── dock/ key_caps/ status/  │   ├── Dock · KeyCaps · Status   (the bottom bar)
        │   ├── minibuffer/              │   ├── Minibuffer
        │   └── completions/             │   └── Completions ── CandidateRow* (vertico + marginalia + orderless)
        └── popup/                       └── [Float{Popup, Anchor}]  (mayag overlay layer)
            ├── menu/ completion_popup/      Menu ── MenuItem* | CompletionPopup ── PopupItem* |
            ├── which_key/ transient/        WhichKey | Transient | Tooltip |
            └── tooltip/ palette/ chooser/ find_bar/     Palette | Chooser | FindBar
```

How a widget looks in each state — rest, hover, pressed, selected, switched
off — is stated once, in `core/sheet.hpp`, and resolved by mayag's cascade
(`hovered(...)`, `pressed(...)`, `when(state::selected, ...)`); a widget only
says what it is (`| sheet::row | selected(is_current)`). How big it is comes
from the Look's tokens (`row_h`, `control_h`, `pad`, `gap`, `sp()`), measured
once a frame from the settings, so nothing in a widget is a bare number that a
setting should have had a say in.

## Everything about the look is a setting

Settings › Appearance: theme (639: a dropdown with a search box and All / Dark / Light, and the
pointer on a theme tries it on the whole window before a click keeps it),
accent, contrast, code font, interface
font, both text sizes, line spacing, ligatures in code, text smoothing
(greyscale or subpixel), text weight, cursor and blink, corners, density,
shadows, animations, window opacity. Settings › Window: every bar (menu bar,
its command search, workspace tabs, status bar or mode lines, each status
segment, the panel buttons), tabs (icons, close buttons), the project panel
(side, width, icons, indent, git status), popups (where the palette appears,
the dimming behind it). Settings › Editor and › Terminal cover the text
itself: line numbers, guides, change marks, sticky scroll, the spaces shown
in a selection, fading of unused code. Each is an Emacs variable in
custom.el, so init.el can set any of them: `(setq eemacs-density 'compact)`.

Every panel is sized with the mouse: the project panel by its inner edge
(remembered), the bottom panel and every split by the Resizer between them.
A click outside a menu or a completion list closes it and still lands on what
it was aimed at; only a dialog and the dimmed palette keep the mouse.

The completion list (`lisp/code/eemacs-popup.el`) never holds up a letter: a
language server is asked without waiting and the list opens when it answers,
if the cursor is still where it was asked about. It opens from the first
letter of a name, after whatever the server says lists something (`.` `->`
`::`), and again as a word is erased; while it is open the letters typed
narrow what it has at once (the word itself first, then what starts with
them, bold where they match), and a list the server cut short is asked for
again behind that. It sits under the start of the word and stays there.
With no server it offers the names already in the file, outside comments
and strings. Enter and Tab take the selected one the way the server means
it: the call's brackets, its arguments as places to fill in (Tab and
Shift+Tab go between them, typing replaces the one selected, a place named
twice is typed once: `lisp/code/eemacs-snippet.el`, used unless yasnippet is
installed), and the `#include` it needs. When the selected one is exactly
what is typed, Enter is a new line. What the server knows about the
selected one is shown beside the list.

## Nothing moves under the typing

A language server has something to say at every letter of a half-typed line.
`lisp/code/eemacs-calm.el` decides what of it is shown, for both frontends:

- **Problems** hold still while typing: the ones there were stay with their
  text, those on the line being typed go, and what the server says now shows
  once typing pauses for `eemacs-problem-delay` (0.6 s) or the file is saved.
  Notes ("to match this '{'") are underlined, never labelled.
- **Hints between the words** never come or go on the line being typed; that
  line's appear when the cursor leaves it. Elsewhere only hints that differ
  are redrawn.
- **The parameters card** stays over the call's bracket as the arguments are
  typed. **The completion list** has one width, starts under the word, and
  picks its side of the line by the longest it can be.
- The bulb, the lit brackets, the uses of a name and the line's author belong
  to where the cursor is: they go with the key that made them out of date.

To check it, record the window while typing and list what changed between
frames; only the letters should.

## Tabs, pages, menus

Whatever fills a pane has a tab in it: a file, the start page, Settings,
Extensions, Find in Project, a web page, a help text. (The start page shown
only because nothing is open goes when something is; asked for, it stays.)

**The palette** (Ctrl+Shift+P, and every list that asks: Quick Open, Go to
Symbol, Switch Open File) says what each row is before its name: a file by its
icon and its place in the project, a definition by a tile for its kind (the
same tile the Outline panel and the completion list use, in the colour the
theme gives that kind in code; a language server's kinds when one runs) and
indented as it is nested. With nothing to list it says what was looked for;
Go to Line says how many lines there are and which one the cursor is on.

**What is read as one character is one**: a letter and its accents, an emoji
with its skin tone, a family joined by joiners, the two letters of a flag are
one cell-run to draw, one stop for the cursor and one step for a selection
(`core/display.cpp`, `eemacs-keys-typing.el`). **A big file stays quick to
type in**: nothing a key asks of the parser waits for it; a parse that would
take longer runs on another thread and the tree so far answers meanwhile
(elispp `treesit-defer-slow-parses`). `EEMACS_STALL=MS` prints what Lisp is
in, Lisp functions first, whenever it has kept the keys waiting MS
milliseconds. The palette also has Sort Lines (and Z to A), Remove Duplicate
Lines, Reverse Lines, Trim Trailing Spaces, Uppercase, Lowercase, Title Case
and Delete Line: on the selection, else the file (lines) or the word.

**Find in Project** (Ctrl+Shift+F, `lisp/panels/eemacs-find-page.el`, drawn by
`find_page/`) is one of them. Matches are listed a group a file while ripgrep
finds them; only the rows in sight are made, and rows are sent only when they
changed. It can be kept to a folder (the project panel's *Find in Folder*) or
to some files (`*.cpp, src/, !test`). What replaces a match is shown beside it
before anything is written, and ripgrep does the replacing with the options it
searched with, so what changes is what is listed. A terminal keeps the picker.

**A web page** (`lisp/editor/eemacs-web.el` over the engine in `lisp/web/`) is
drawn by eemacs's own browser: HTML, CSS (the cascade, flex, grid, web fonts)
and JavaScript, a process a tab so a heavy page never holds up typing, with a
browser's bar over it (`web_bar/`), its title on its tab, its pictures, and
the browser's keys (Ctrl+L, Alt+Left, F5; Ctrl+F finds in the page with the
find bar, Ctrl+= and Ctrl+- show it larger and smaller, and a link under the
pointer says where it leads in the corner). It is young: most pages read as
they should, some lay out differently from a big browser or have a script
that fails, and the system's browser is a button away. A terminal keeps eww,
which is also what the bar's reader view shows (only the page's text).

**Emacs's own apps** (mail, the calculator, the calendar, Info, a comparison)
have a bar of buttons over them (`app_bar/`, `lisp/editor/eemacs-app-bar.el`):
what one does there in words, the letter that does it in the tooltip. A
package adds its own to `eemacs-app-bars`. They work with nothing set up: mail
from an address (`eemacs-mail.el` knows or looks up its servers), sunrise from
the time zone, definitions from the project's text when no language server
runs (`lisp/code/eemacs-text-xref.el`). An overlay whose face has a background
is drawn as that colour, so a package's highlights show.

**The project panel** lists everything on disk but `.git`; what `.gitignore`
names is quieter and stays out of Quick Open. A click on a folder leaves the
keys with the panel: the arrows walk its rows (Right and Left open and close
a folder), Enter opens, Space opens and stays, F2 renames, Delete deletes, and
typing a name filters; any other key, or a click elsewhere, hands them back. It is read again when the window
gets the focus, when Lisp changed a file, and after a terminal's output.

**Right-click** anywhere has a menu for what is there (`core/tree_menu.hpp`
for the panel, `context_spec` for text, `eemacs--app-menu` for buffers that
aren't text to edit). On a selection it keeps the selection.

## Starting and leaving

Nothing waits that doesn't have to (`src/gui/app/main.cpp`, `launch.cpp`):

- **Starting.** Three things begin at once and the first frame needs all of
  them: Lisp (a thread of its own), the GPU device, and the window (its
  connection, surface and swapchain, opened while Lisp starts; the fonts load
  beside it). Nothing is on screen before that frame, so there is no empty
  window. Installed extensions are made loadable by reading their autoloads,
  without `package.el`; in Beginner mode git is asked about a file after it is
  shown. `MAYAG_STARTUP=1 eemacs --foreground FILE` prints where the time
  went: mayag's phases, `eemacs: engine` (Emacs's Lisp from its snapshot,
  then eemacs's own) and `eemacs: startup` (settings, the profile, the files).
- **Leaving.** Quit, the close button and Ctrl+C in the shell that started it
  all end the same way: Lisp saves what changed (the list of recent files
  only if it did), the window is taken off the screen, and the process ends
  without tearing anything down. A shell that waits in the foreground waits
  on a small parent process, the editor being its child: the prompt is back
  the moment the editor says it has quit, not when the kernel has finished
  releasing what a window on the GPU held (that alone is 100-300 ms, and no
  program can shorten it). Signals sent to the parent go on to the editor;
  with unsaved files Ctrl+C asks, as Quit does, and the shell goes on
  waiting. `EEMACS_NO_WAITER=1` runs the editor as the one process (for a
  debugger).

## How code is drawn

- **Colour by meaning.** The grammar (tree-sitter) colours a file at once;
  when a language server answers, what it says a name *is* (a type, a
  parameter, a macro) decides its class, and the theme colours the class.
  Lisp is never asked for a colour the theme already has.
- **Unused code fades.** Code the compiler skips (an `#if` branch not taken)
  keeps its colours at half strength; what the server tags as unused (an
  include, a variable) fades under a veil; what it tags deprecated is struck
  through.
- **Matches are layered.** Other uses of the name under the cursor, then every
  search match, then the match the search is at — outlined, always on top.
  A whole name selected (a double click, Ctrl+D) marks its other uses only,
  never the same letters inside a longer name; what is marked is what Ctrl+D
  goes to next.
- **A search is seen everywhere.** Every match in the file — not only those on
  screen — is a tick on the scroll bar and a mark on the minimap (from what
  the search already counted: no second search), and a match that lands out
  of view lands in the middle of it.
- **Find and replace are one bar** (Ctrl+F, Ctrl+H), over the corner of the
  text: what is searched for is found as it is typed; the arrow at its left
  (or Ctrl+H) adds the field that replaces. Tab goes between the fields,
  Enter in the second replaces the match the search is at and goes to the
  next, Ctrl+Alt+Enter replaces them all (one undo). With lines selected the
  search is kept to them, and they stay marked. Its fields are text fields
  (the arrows, Home and End move in them, Shift selects, Ctrl+A is all of
  it). It is Lisp's isearch all the
  way: case, whole words and patterns apply to replacing too, and a pattern's
  groups (`\1`) go into what replaces it.
- **A selection is one shape**, its edges on the device grid (a cell is not a
  whole number of pixels: unsnapped, inside corners showed seams). The status
  bar says how much is selected, or how many cursors there are.
- **The view follows the cursor by as much as it moved**: a step off the edge
  scrolls by that step; a jump elsewhere (go to line, a definition) lands in
  the middle, with its context around it.
- **Sticky scroll.** The lines that open the function and blocks at the top of
  the view stay pinned there (read from indentation, so it works in every
  language and costs nothing while typing); a click goes to the line. The rows
  let go of the line the cursor is on.
- **A selection shows its whitespace**: a dot a space, an arrow a tab.
- **A box of cursors.** Alt+Shift+drag puts a cursor on each line of the box,
  each selecting its columns (Alt+click adds one cursor).
- **Quick fixes** are a bulb in the gutter you can click.
- **Indent guides** are one stroke a level (never a piece a row, which left
  seams while scrolling); only the block the cursor is in is lit, and
  arguments aligned under a bracket are not mistaken for nesting.
- **A fold** shows as a chip (⋯) at the end of its line.
- **Bracket pairs by colour** (Settings › Editor, off until asked for): each
  level of nesting has its own colour, so a bracket and the one that closes
  it match. Lisp's syntax tables say how deep the window's first line begins
  (`core/brackets.hpp` counts the lines on screen from there); brackets in
  strings and comments are text.
- **The minimap** (Settings › Editor, off until asked for) is the file in
  miniature beside the text, in its syntax colours, with problems, changed
  lines, the selection and a search's matches marked: one canvas node however
  long the file.
- **Documentation is a document.** A hover card draws what the language
  server wrote (Markdown) with the `Prose` control — headings, inline code,
  lists, code blocks coloured by their language — the same control that
  draws a Markdown file's preview, and the card is as wide as what it says.
  A long signature wraps inside the card; a card with no room under its word
  opens over it instead of covering it.
- **While a word is being completed** its line's problem is underlined but not
  spelled out beside it: the list is what to read.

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
