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

**Everything is a widget**, and a test keeps it so (`cmake/widgets.cmake`,
run by ctest as `eemacs-widgets`): no function returns a `Node` but a
widget's `view`; the program (`src/gui/app/`) builds no node, it fills
widgets in and asks the Frame for the view; every header under `widgets/`
declares one, has its code beside it under `src/`, is named for its folder
and is in `gui.hpp`. So what was once drawn in passing has a name and a
place: the band on the current line and a match's highlight are a `Wash`,
the wavy line under a problem a `Squiggle`, a second cursor an `ExtraCaret`,
a split of the window tree a `SplitView`, a posframe a `ChildFrameView`.

```
include/eemacs/gui/
├── core/    the vocabulary: geometry · widget · target (typed node ids) · look
│            (measured metrics) · sheet (state-aware styles) · text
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
    │   ├── wash/ matched_text/          Wash (a patch of colour at a place) · MatchedText (a name, its matched letters lit)
    │   └── resizer/                     Resizer: the edge two things share, dragged to size them
    └── frame/                           Frame
        ├── menu_bar/                    ├── MenuBar ── CommandSearch
        ├── tab_bar/                     ├── TabBar ── WorkspaceTab*
        ├── sidebar/                     ├── Sidebar ── TreeRow* | SidePanel ── PanelRow* · Resizer
        ├── window_tree/                 ├── WindowTree ::= Window | Split[WindowNode]
        │   ├── split_view/              │   ├── TreeNodeView ::= Window | SplitView (its children in their shares)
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
        │       │   │   └── minimap_bars/        MinimapBars (its picture: thousands of bars, one node)
        │       │   ├── gutter/          │       │   ├── Gutter (VCS bars, diag dots, numbers) ── LispMark (a mark of Lisp's)
        │       │   ├── extra_caret/ squiggle/ inline_image/ sideways_bar/
        │       │   │                    │       │   ├── ExtraCaret · Squiggle · InlineImage · SidewaysBar
        │       │   └── scroll_bar/      │       │   └── ScrollBar (overview ruler)
        │       ├── markdown/            │       ├── Markdown (a file as a document)
        │       ├── table/               │       ├── Table (a CSV file)
        │       ├── pages/               │       ├── Pages (a PDF)
        │       ├── terminal/            │       ├── Terminal (a program's cells)
        │       ├── page/                │       ├── Page (Welcome, Settings, Extensions)
        │       │   ├── hero/ action_card/ recent_row/ search_box/ section_tabs/
        │       │   ├── extension_row/ footer/
        │       │   └── setting_row/ ── theme_grid/      SettingRow ── Switch | Choices | ThemeGrid
        │       ├── find_page/           │       ├── FindPage ── MatchLine (a found line, its matches marked)
        │       └── mode_line/           │       └── ModeLine (segments drop by priority) · FormatLineBar
        ├── child_frame/                 ├── ChildFrameView (a posframe: a Window in a raised box)
        ├── echo_area/                   ├── EchoArea ::= Idle | Message | Prompt
        │   ├── dock/ key_caps/ status/  │   ├── Dock · KeyCaps · Status   (the bottom bar)
        │   ├── minibuffer/ lisp_lines/  │   ├── Minibuffer · LispLinesView (vertico's lines, faces kept)
        │   └── completions/             │   └── Completions ── CandidateRow* (vertico + marginalia + orderless)
        └── popup/                       └── [Float{Popup, Anchor}]  (mayag overlay layer)
            ├── menu/ completion_popup/      Menu ── MenuItem* | CompletionPopup ── PopupItem* |
            ├── which_key/ transient/        WhichKey | Transient | Tooltip |
            ├── tooltip/ palette/ chooser/ find_bar/     Palette | Chooser | FindBar |
            └── drop_zone/ drag_ghost/       DropZone | DragGhost (a drag in flight)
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
(greyscale or subpixel), text weight, cursor and blink (off, on and off, or
fading out and in), corners, density,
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
A divider let go tells Lisp (`eemacs-pane-sizes`): its windows take the
panes' lines and columns, so a page down, a search's matches on screen and
a program asking `window-width` count what is there. It stays where it was
let go: Lisp answering in whole cells, a frame resized, a minimap coming
and taking columns give each window its share again (`choose_split_weights`,
elispp `scale_window`), and a new split halves the pane it is made in unless
all panes were even (then they stay even).

**Panes are arranged by dragging**, as in Zed and VS Code. A file's tab, or
a file in the project panel, is picked up with the mouse; while it is held a
`DragGhost` beside the pointer names it and says what letting go would do,
and a `DropZone` lights the place: the half of a pane a new pane would take
(any of its four sides), the whole pane (the tab joins its tabs), or a mark
between two tabs (it goes there: tabs are put in order this way). The tab
left behind is faint. Escape calls the drag off. The geometry is the
widget's (`DropZone::where_at`, `area`), used by the frame that draws the
zone and by the release that acts on it (`tab_drop`, backend.cpp), so the
two cannot disagree; Lisp does the move (`eemacs-drop-tab`,
`eemacs-drop-file`). The same from the keyboard: Ctrl+K Alt+arrow sends the
tab to the pane that way, or to a new one when there is none (also in a
tab's menu). A pane narrower than the text and the minimap need together
has no minimap, decided by what the two have between them: judged by the
text's width alone they took turns every frame in a pane of just that width
(54% of a core, idle; now 10%).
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
  typed. **The completion list** is as wide as its names need and never
  narrows under the word it is for, starts under the word, and picks its side
  of the line by the longest it can be.
- **The colours** of the line being typed (`src/gui/app/editor/ahead.cpp`): a
  half-written line is read another way with each key, so a word behind the
  cursor changes colour once and then only when the typing pauses (0.4 s).
  `build/bin/eemacs-gui-latency PROJECT FILE --live` counts the letters whose
  colour went and came back; `LIVE_BLINKS=1` names them.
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
(`core/display.cpp`, `eemacs-keys-typing.el`). **Right-to-left text is where
it reads**: a line with Hebrew or Arabic in it is laid out by UAX #9 with
the line's direction left to right, as code is (`DisplayMap::levels`,
mayag's `bidi.hpp`). The line is cut where its level changes and the pieces
drawn in the order they are read (`text_line.cpp`), each right-to-left piece
word by word in the cells its letters are counted in (these scripts' fonts
are not a cell a letter: a word stands in the middle of its cells, so the
caret is never more than a part of a cell off a letter, and what follows
keeps its columns), each run of it shaped as right-to-left text, so a
bracket coloured on its own is still the mirrored one; `cell_of` and
`col_at` answer in those cells, so a click lands on
the letter under it, the caret stands where the next letter typed will
join, and a selection across the two directions is drawn as the stretches
of cells it is. At a meeting of directions the caret stands at the
left-to-right neighbour's edge: before a right-to-left stretch's first
letter and after its last are two places. **The cursor is on what it is
on**: a block or an underline covers every cell of its character (two on
語 or an emoji, the whole of a flag or a letter with its accents, which the
block shows whole) and, in right-to-left text, the letter's own cell, not
the one beside the place typing joins at (`caret/`, `text_area.cpp`). It
glides to where it goes, shows at once where it has gone, and then blinks
as Settings › Cursor blinks says; with several cursors each has the
caret's shape and they blink together. **Every file has colours**, from the
first frame: before Emacs's mode for it is up, and where Emacs has none,
it is coloured by the frame's own lexer (`core/document.cpp`) from its
language's table (`core/languages.cpp`): its own keywords, types and
constants, and its own way of writing things, for some seventy languages
(Kotlin's nested comments, Haskell's `x'`, Lua's `--[[ ]]` and `[[ ]]`,
Nix's `'' ''`, Ruby's `:atoms` and `save!`, SQL in either case, CSS's
properties, a tag's attributes). A language with no table has the words
most languages share and its way of writing a comment. The code in a
Markdown page or a hover card is coloured the same way, by the name after
its fence. The language is the buffer's mode's, not only its file name's:
Change Language on an untitled buffer colours it, and Save As under a new
ending does. **And every language is
edited as one**: Kotlin, Swift, Zig, Haskell and some hundred more that Emacs
has no mode for get a small one (`lisp/code/eemacs-languages.el`): Ctrl+/
writes their comment, a new line is indented by the brackets around it or by
the words that open and close a block (`do … end`, `If … End If`, a colon),
which move as they are typed, the outline lists their functions and types, and
their language server starts. C, C++, Java, C#, JavaScript, SQL, Pascal, Verilog
and VHDL, and the tree-sitter modes, are laid out the same way
(`eemacs--laid-out-as`): Emacs's own put a `{` half a level in, and a tree is
mostly errors while a function is being written. **A page** (HTML, Vue, Svelte,
Astro, and Jinja, ERB, Blade, Handlebars, Go and the other templates) goes by its
tags and its template's blocks, and in a script or a style sheet by that one's
(`lisp/code/eemacs-pages.el`); `<div>` gets its `</div>`, `</` finishes itself,
and Ctrl+/ writes the comment of the language the line is in: `//` in the script,
`/* */` in the style, `{/* */}` among React's tags. A package for the language takes over when it is
installed. The rest of the languages GitHub knows, some 420, are a row each in
`core/more_languages.inc`: COBOL, Gherkin, Vim script, Motoko, with their own
words in more than 350 of them (from pygments and other editors' grammars). They cost
nothing until a file would else be plain text; where several languages share an
ending (`.m`, `.v`, `.pl`, `.cls`, `.h`), what is in the file decides.
A new file is indented as the project's formatter is told to (`.clang-format`,
`.prettierrc`), else as the files beside it.
**Format Document and saving use the project's own formatter**
(`lisp/code/eemacs-tools.el`): prettier, biome, ruff, black and the others, from
its `node_modules` or `.venv` first, before the language server where the project
has a configuration for it. A save uses one only where the project asks for it or
the language has one style (gofmt). eslint, ruff, hadolint and the like report
beside the server. Nothing here has rules for a file: it stays as it is.
**A language's server comes by itself**, as in Zed: the first file of
any of some ninety languages (`eemacs--server-recipes` lists them)
whose server is not on this computer fetches it in the background (by npm,
pip, go or the language's own package manager, or as the download its makers
publish for Linux; npm runs none of a package's install scripts) into
eemacs's own folder, and
the open files of the language are taken up by it when it is there
(`lisp/code/eemacs-servers.el`; Settings › Editor › Get language servers
turns it off; a server you installed yourself is the one used, and before
it the one in the project's `node_modules`; a project's `.venv` or `venv` is
the Python its types come from). What can't be fetched is said once, in a
sentence that names it: Java's server needs Java, Dart's comes with the Dart
SDK. zls is the one made for the `zig` that is here. JSON and
YAML files of well-known names (package.json, tsconfig.json, a GitHub
workflow) are completed and checked against their schemas. Where
there is no server, the popup offers the names in the file, then those in
the other open files of the language, then the language's keywords. **A
file is known by its mark** in the tree, on its tab and wherever it is
listed: two letters in the language's colour for some hundred and twenty
kinds of file (mayag's `file_icon`), or the Nerd Font's glyph where the
theme asks for those.
**A letter is on screen before Lisp has run it** (`app/editor/ahead.cpp`):
a key typed into a file goes to Lisp, which runs the command, its hooks and
what the language's mode and its server hang on them, and sends a frame; a
few milliseconds, tens when a server's answer is being read. The letter
does not wait for that. Lisp's frames say which characters, typed now, only
go into the text at the cursor (`eemacs--plain-keys`: not a bracket whose
pair closes, not a character the mode indents the line for, nothing while a
prompt, a chord, a selection, several cursors or a snippet's place is up),
and the window puts such a letter there itself in the frame its key arrives
in, with Backspace after one: the line's text, the colour of the token it
is typed into (and, once Lisp has coloured the same word or operator after
the same thing, that colour), the hints and the problems' underlines after
it moved along, the list of completions kept where it is. Lisp gets the key
all the same and its frame is the truth: whatever was drawn ahead is drawn
again over a frame that does not have the key yet, and dropped for one that
does. `eemacs-gui-latency PROJECT FILE --live` types code at a person's
pace with the language server up and says how many keys were drawn ahead,
how often Lisp's frame then had other text (never, on C++ with clangd) or
other colours, and what Lisp's own frame took; `EEMACS_KEYLAT=1` prints the
same for each key of the running editor (queued, Lisp, woken, folded in),
on the clock of mayag's `MAYAG_PHOTON=3`.
**Keys typed ahead go where they were meant**: after a command that asks
the frame for something of its own (Choose Theme's list), what is typed
next waits for the frame to open it instead of landing in the file
(`engine.cpp` `awaiting_frame`). **A big file stays quick to
type in**: nothing a key asks of the parser waits for it; a parse that would
take longer runs on another thread and the tree so far answers meanwhile
(elispp `treesit-defer-slow-parses`). A buffer's text has a gap where the
typing is (elispp `editor/gap_text.hpp`), so a letter in the middle of a
23 MB file moves nothing; a file is read, searched and saved without a copy
made of it whole; and a language server is not asked for the colours of a
file past 2 000 000 characters (its answer is every token at once, longer
than the file: the grammar's colours stay), is told a saved file's text only
if it asked, and is sent a long text as its pipe takes it. On that 23 MB
file `eemacs-gui-latency` says: a key 0.3 ms of Lisp (it was 21), a save
0.15 s (1.2), opening it 0.42 s (0.88). A file that is one line (2 MB of
minified JSON) is coloured for its first 20 000 bytes and plain after: the
frame's lexer read the whole line again at every key (a key 25 ms of Lisp,
now 4), and a bracket whose pair is further than Emacs looks for one is not
painted as a wrong one. `EEMACS_STALL=MS` prints what Lisp
is in, Lisp functions first, whenever it has kept the keys waiting MS
milliseconds; with `EEMACS_STALL_EVERY=MS` it says so again every MS while
the wait lasts, which counted is a profile (`EEMACS_STALL_NATIVE=1` adds the
machine's frames, and can hang: the unwinder is not for signal handlers).
The palette also has Sort Lines (and Z to A), Remove Duplicate
Lines, Reverse Lines, Trim Trailing Spaces, Uppercase, Lowercase, Title Case
and Delete Line: on the selection, else the file (lines) or the word.

**Merge conflicts** (`lisp/code/eemacs-conflicts.el`) are settled where they
stand: a file that has them opens at the first, your side and theirs tinted and
named, with Keep Yours, Keep Theirs and Keep Both to click over each. F7 and
Shift+F7 go from one to the next, and one undo takes a choice back. Until the
last is gone the language server's problems wait, saving doesn't format, and the
Git panel doesn't tick the file. The marker lines are still the file's text.

**Diffs** (Show All Changes, Show Changes, File History, a `.patch`) have their
lines in the colours of the file they are of, each side read by itself, over the
red and the green, with the words that differ marked (`core::word_diff`, not a
`diff` process for each). `lisp/code/eemacs-diff-colours.el` does it with the
lexer that colours code in Markdown: a screen costs about a millisecond. **File History** asks
git in the background and lists the file's commits, through its renames.

**A tag's two names** are one in HTML, XML and JSX: change either and the other
follows, as one change to undo (`lisp/code/eemacs-tag-pairs.el`;
`eemacs-rename-tags` turns it off).

**Find in Project** (Ctrl+Shift+F, its lines coloured as code; `lisp/panels/eemacs-find-page.el`, drawn by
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
  went: mayag's phases, `eemacs: engine` (Emacs's Lisp and eemacs's own, from
  the snapshot the first start leaves in `~/.cache/elispp`) and `eemacs: startup` (settings, the profile, the files).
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
- **A table is one canvas.** `core::Sheet` notes where each row of a CSV file
  begins and nothing else; `Table` cuts and draws the rows in sight, so a
  million of them scroll as ten do. Large files are read, sorted and added up
  on a thread (`core::SheetView`). A cell edited changes the file's own text.
- **A PDF is another process.** `eemacs --pdf-pages FILE` (`app/editor/pdf*.cpp`)
  holds the document open with Poppler's library, looked for as it runs and
  never linked, or asks Poppler's programs. A broken file can only end that
  process. Pages in sight are drawn at the size they are shown, two at a time;
  those a fling went past never are.
- **One card for a word.** What is wrong with it is over what it is, and
  `Ctrl+.` while the card is up fixes the word under the pointer.
- **Documentation is a document.** A hover card draws what the language
  server wrote (Markdown) with the `Prose` control — headings, inline code,
  lists, code blocks coloured by their language — the same control that
  draws a Markdown file's preview, and the card is as wide as what it says.
  The preview (Ctrl+Shift+V, or Ctrl+K V beside the text; it follows what is
  typed, and where the text is scrolled) reads all of CommonMark (its own 652
  examples are a test), what GitHub adds (tables, task lists, alerts in their
  colours, footnotes, `:emoji:`, bare addresses, `$maths$` and `$$` blocks,
  ` ```mermaid ` diagrams) and the HTML of a README: centred headers,
  `<details>` that fold, `<picture>`, sized pictures, tables and lists as tags.
  A picture on the web stays a link: reading a document asks nobody for
  anything. Its words can be selected and copied, a link to a heading goes
  there, a task's box ticks it in the text, a double click goes to the text,
  and a right click opens the page in the browser or writes it as one file of
  HTML.
  What is where on a page is one value, `DocPage` (core/doc_page.hpp): the
  drawing, the pointer, the selection and the scrolling all read it, only the
  part in sight is built, and it is set again only when something changed.
  Formulas (core/math*.cpp) and diagrams (core/diagram*.cpp) are laid out in
  the core as SVG (`core/figure.hpp`), drawn as pictures at the screen's
  sharpness, and stand in an exported page as they are.
  A long signature wraps inside the card; a card with no room under its word
  opens over it instead of covering it.
- **While a word is being completed** its line's problem is underlined but not
  spelled out beside it: the list is what to read.

## Nothing typed is lost, nothing needs looking up

- **A crash costs a second.** Unsaved text, a new file's too, is kept in
  `unsaved/` beside the settings whenever the keys rest (readable by you only;
  encrypted files never), and the next start puts it back, still unsaved. A file
  that changed on disk meanwhile is left alone and the text opens beside it. In
  Emacs Mode Emacs's own auto-save does this.
- **Git's rarer half.** The Git panel's More…: set changes aside and bring them
  back, undo the last commit or change it. Both sides having new commits is one
  button, Combine. A commit that was pushed is undone by another commit.
- **Shortcuts of one's own.** Keyboard Shortcuts (Ctrl+K Ctrl+S): click a
  command, press the keys. It says what they ran before; the menus follow.
- **Renaming a file renames its imports**, where the language server can
  (`workspace/willRenameFiles`), and says so when it didn't answer. C's servers
  can't: its `#include`s are rewritten by eemacs, but for one that could mean
  either of two files. What is left, a CMake list or a link, is looked for by
  name: "3 files still say shape.h".
- **Breakpoints that wait**: Conditional Breakpoint… stops only when `i == 10`.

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
